#!/usr/bin/env python3
"""Talk to the particle counter from a computer. Needs: pip install pyserial
(but not for "table").

  openopc.py send status              send one command and print the answer
  openopc.py log DIR                  measure until Ctrl+C, save the results
  openopc.py log DIR --pulses raw     also save every pulse with its samples
  openopc.py zero [MINUTES]           zero test, with a particle filter on the inlet (10 minutes)
  openopc.py burst FILE.csv           save 8192 samples in a row
  openopc.py clock                    set the counter's clock to this computer's time
  openopc.py table OPC00001.TXT ...   turn files from the memory card into tables:
                                      OPC00001.csv, one row for each result

"log" sets the clock too. It starts the pump and the laser, and switches both off at the end.
"""
import argparse
import base64
import csv
import json
import os
import struct
import sys
import time

BURST_LEN = 8192


def open_port(name):
    import serial
    from serial.tools import list_ports
    if not name:
        found = [p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x1209, 0x0001)]
        if len(found) != 1:
            sys.exit("Found %d counters. Name the port with --port." % len(found))
        name = found[0]
    return serial.Serial(name, 115200, timeout=0.2)


def lines(port):
    """Whole lines as text, or None whenever nothing came for a moment."""
    rest = b""
    while True:
        new = port.read(max(1, port.in_waiting))
        if not new:
            yield None
        rest += new
        *done, rest = rest.split(b"\n")
        for line in done:
            yield line.decode("ascii", "replace").strip()


def words(text):
    data = base64.b64decode(text, validate=True)
    return struct.unpack("<%dH" % (len(data) // 2), data)


def pulse_row(line):
    """P,start us,nA,um,width us,flags,samples -> list of cells"""
    cells = line.split(",")[1:]
    samples = words(cells[5]) if cells[5] else ()
    return cells[:5] + list(samples)


def flat(report):
    row = {}
    for key, value in report.items():
        if key == "warnings":
            row[key] = "; ".join(value)
        elif isinstance(value, list):
            row.update(("%s_%d" % (key, i), v) for i, v in enumerate(value))
        else:
            row[key] = value
    return row


def table(names):
    for name in names:
        rows, broken = [], 0
        with open(name, encoding="ascii", errors="replace") as f:
            for line in f:
                try:
                    report = json.loads(line)
                    if report["type"] == "result":
                        rows.append(flat(report))
                except (ValueError, KeyError, TypeError):
                    broken += 1 # the last line can be cut off by a power cut
        out = os.path.splitext(name)[0] + ".csv"
        with open(out, "w", newline="") as f:
            if rows:
                t = csv.DictWriter(f, list(rows[0]), extrasaction="ignore")
                t.writeheader()
                t.writerows(rows)
        print("%s: %d results%s" % (out, len(rows), ", %d damaged lines skipped" % broken if broken else ""))


def set_clock(port):
    # just after a new second starts, because the counter takes whole seconds
    time.sleep(1.01 - time.time() % 1)
    port.write(b"time %d\n" % time.time())


def send(port, command, seconds):
    if command:
        port.write(command.encode() + b"\n")
    end = time.monotonic() + seconds
    for line in lines(port):
        if line:
            print(line)
        if time.monotonic() > end:
            return


def log(port, folder, pulses):
    os.makedirs(folder, exist_ok=True)
    stamp = time.strftime("%Y%m%d-%H%M%S")
    path = os.path.join(folder, stamp)
    results = open(path + "-results.csv", "w", newline="")
    everything = open(path + "-log.jsonl", "w")
    pulse_file = pulse_csv = table = None
    if pulses != "off":
        pulse_file = open(path + "-pulses.csv", "w", newline="")
        pulse_csv = csv.writer(pulse_file)
        head = ["start_us", "height_na", "size_um", "width_us", "flags"]
        if pulses == "raw":
            head += ["%s_%d" % (c, i) for c in ("hi", "lo") for i in range(64)]
        pulse_csv.writerow(head)
    broken = 0
    try:
        set_clock(port)
        port.write(b"get\nstatus\npulses %s\nstart\n" % pulses.encode())
        for line in lines(port):
            if not line:
                continue
            try:
                if line.startswith("P,"):
                    if pulse_csv:
                        pulse_csv.writerow(pulse_row(line))
                    continue
                if not line.startswith("{"):
                    continue
                report = json.loads(line)
            except (ValueError, IndexError):
                broken += 1
                continue
            now = time.strftime("%Y-%m-%dT%H:%M:%S%z")
            everything.write(json.dumps({"computer_time": now, **report}) + "\n")
            everything.flush()
            if report["type"] == "result":
                row = {"computer_time": now, **flat(report)}
                if table is None:
                    table = csv.DictWriter(results, list(row), extrasaction="ignore")
                    table.writeheader()
                table.writerow(row)
                results.flush()
                print("%s  %s per cm3  %s" % (now, report["per_cm3"], row["warnings"]))
            elif report["type"] in ("event", "error"):
                print(line)
                if report.get("what") == "measurement stopped":
                    break
    except KeyboardInterrupt:
        pass
    finally:
        port.write(b"stop\npulses off\n")
        port.flush()
        for f in (results, everything, pulse_file):
            if f:
                f.close()
    print("Saved as %s-*%s" % (path, ", %d damaged lines skipped" % broken if broken else ""))


def zero(port, minutes):
    set_clock(port)
    port.write(b"zero %g\n" % minutes)
    try:
        for line in lines(port):
            try:
                report = json.loads(line or "")
            except ValueError:
                continue
            if report.get("type") == "zero":
                print(line)
                print("%s: %d false counts in %.0f s, %d allowed. Flow %.2f cm3/s" % (
                    "PASS" if report["pass"] else "FAIL", report["false_counts"], report["seconds"],
                    report["allowed_counts"], report["flow_cm3_s"] or 0))
                return
            if report.get("type") in ("event", "error"):
                print(line)
                if report["type"] == "error" or report.get("what") == "measurement stopped":
                    return
    finally:
        port.write(b"stop\n")
        port.flush()


def burst(port, name):
    samples = {}
    port.write(b"burst\n")
    end = time.monotonic() + 15
    for line in lines(port):
        if line and line.startswith("B,"):
            _, first, text = line.split(",")
            v = words(text)
            samples.update((int(first) + i, v[2 * i:2 * i + 2]) for i in range(len(v) // 2))
        elif line and "burst done" in line:
            break
        if time.monotonic() > end:
            break
    if len(samples) != BURST_LEN:
        sys.exit("Only %d of %d samples arrived. Nothing saved." % (len(samples), BURST_LEN))
    with open(name, "w", newline="") as f:
        out = csv.writer(f)
        out.writerow(["us", "hi", "lo"])
        out.writerows([i, *samples[i]] for i in range(BURST_LEN))
    print("Saved %d samples as %s" % (BURST_LEN, name))


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--port", help="serial port, found by itself if left out")
    sub = p.add_subparsers(dest="do", required=True)
    a = sub.add_parser("send")
    a.add_argument("command", nargs="+")
    a.add_argument("--seconds", type=float, default=1, help="how long to listen")
    a = sub.add_parser("log")
    a.add_argument("folder")
    a.add_argument("--pulses", choices=("off", "list", "raw"), default="off")
    a = sub.add_parser("burst")
    a.add_argument("file")
    a = sub.add_parser("zero")
    a.add_argument("minutes", nargs="?", type=float, default=10)
    sub.add_parser("clock")
    a = sub.add_parser("table")
    a.add_argument("files", nargs="+")
    args = p.parse_args()
    if args.do == "table":
        table(args.files)
        return
    port = open_port(args.port)
    if args.do == "send":
        send(port, " ".join(args.command), args.seconds)
    elif args.do == "clock":
        set_clock(port)
        send(port, "", 1)
    elif args.do == "zero":
        zero(port, args.minutes)
    elif args.do == "log":
        log(port, args.folder, args.pulses)
    else:
        burst(port, args.file)


if __name__ == "__main__":
    main()
