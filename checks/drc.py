"""Run with KiCad 9's Python and matching kicad-cli on PATH."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import pcbnew

ROOT = Path(__file__).resolve().parents[1]


def drc(path, label):
    report = path.with_suffix(".json")
    subprocess.run(["kicad-cli", "pcb", "drc", "--schematic-parity", "--severity-error",
                    "--format", "json", "-o", report, path], check=True, stdout=subprocess.DEVNULL)
    data = json.loads(report.read_text())
    errors = data["violations"] + data["unconnected_items"] + data["schematic_parity"]
    unexpected = 0
    for error in errors:
        items = [i["description"] for i in error["items"]]
        known = (path.name == "nano-board.kicad_pcb" and error["type"] == "courtyards_overlap"
                 and sorted(items) == ["Footprint D2", "Footprint SW2"])
        print(f"  {label} {'documented' if known else 'ERROR'} {error['description']}", *items)
        unexpected += not known
    return unexpected


def check(source):
    print(source.relative_to(ROOT))
    with tempfile.TemporaryDirectory() as tmp:
        for file in source.parent.glob("*.kicad_*"):
            shutil.copy2(file, tmp)
        path = Path(tmp) / source.name
        errors = drc(path, "saved")
        board = pcbnew.LoadBoard(str(path))
        if not pcbnew.ZONE_FILLER(board).Fill(board.Zones()):
            raise RuntimeError(f"Could not refill {source}")
        if not pcbnew.SaveBoard(str(path), board, True):
            raise RuntimeError(f"Could not save {source}")
        return errors + drc(path, "refilled")


def main():
    if len(sys.argv) > 1:
        if sys.platform == "darwin":
            import wx
            app = wx.App(False)
        return int(check(Path(sys.argv[1]).resolve()) != 0)

    version = subprocess.check_output(["kicad-cli", "version"], text=True).strip()
    if not pcbnew.GetBuildVersion().startswith(version):
        raise SystemExit(f"Different KiCad versions: {version} and {pcbnew.GetBuildVersion()}")
    print(f"KiCad {version}", flush=True)
    boards = sorted(p for folder in [ROOT / "electronics", *ROOT.glob("*/electronics")]
                    for p in folder.rglob("*.kicad_pcb"))
    if not boards:
        raise SystemExit("No boards found")
    # KiCad 9 keeps native state between loads. Isolate each board in its own process.
    for board in boards:
        subprocess.run([sys.executable, __file__, board], check=True)
    print(f"{len(boards)} boards passed both checks")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
