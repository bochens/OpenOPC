"""Read a picture of one light sheet from the camera holder and say which aim screw to turn, and by how much.

    python aim_camera.py red              takes the picture itself from the USB camera (needs opencv-python)
    python aim_camera.py green
    python aim_camera.py green green2.png  or reads a picture you saved
    python aim_camera.py red --port COM5   also switches that laser on for the picture and off again (needs pyserial).
                                           On Linux and macOS the port looks like /dev/ttyACM0. Press button 1 on Trio first.

The picture is the ruler: nobody has to know how far a screw really turned. Turns are given the way a hand can do
them, with the long arm of the hex key as the hand of a clock: "1 hour" is from one hour mark to the next
(30 degrees), and "a nudge" is the smallest move you can make (about 5 degrees). The program looks at what the
sheet really did after every turn and corrects itself, so a rough turn is good enough.
Each laser has a FRONT screw (towards the screen) and a BACK screw (towards the main board).
For each laser the program first asks for one trial turn of each screw and looks at what the sheet did. From then on
it knows what the two screws do on this laser and in this picture, whichever way round the camera sits.

Red is the reference. Green belongs 200 um above it and violet 200 um below, on one upright line.
The gauge pins set the final height and sideways place under the nozzle. This program only brings the sheets close,
checks their distance, and shows how thin each one is while you focus.

The program keeps its notes in aim_notes.json beside the pictures. Delete that file to start again.
"""
import argparse
import json
import pathlib
import time

import numpy as np
from PIL import Image

PIXEL = 3.0                                              # um, OV9281
ABOVE_RED = {"red": 0.0, "green": 200.0, "violet": -200.0}
THIN = {"red": 39.0, "green": 31.0, "violet": 24.0}      # focus goal, um
TRIAL = 5.0                                              # minutes of the trial turn
CLOSE = 22.0                                             # um
MOST = 30.0                                              # minutes in one go
FOCUS_MA = {"red": 80, "green": 60, "violet": 85}        # current for the picture, with the FULL jumper off


def measure(path):
    """place of the sheet in pixels, its two axes, and its thickness and width in um (between the 13.5 % points)"""
    picture = np.asarray(Image.open(path).convert("L"), float)
    full = float((picture >= 254).mean())
    picture = picture - np.median(picture)
    peak = picture.max()
    if peak < 20:
        raise SystemExit("No light sheet in this picture. Raise the exposure, or check that this laser is the one that is on.")
    rows, columns = np.nonzero(picture > 0.135 * peak)
    weight = picture[rows, columns]
    centre = np.array([np.average(columns, weights=weight), np.average(rows, weights=weight)])
    spread = np.cov(np.c_[columns, rows].T, aweights=weight)
    size, axes = np.linalg.eigh(spread)
    thin, wide = axes[:, 0], axes[:, 1]
    if thin[1] > 0:
        thin = -thin                                     # up in the picture
    if wide[0] < 0:
        wide = -wide                                     # to the right in the picture
    def across(axis):
        along = (np.c_[columns, rows] - centre) @ axis
        steps = np.round(along).astype(int)
        line = np.bincount(steps - steps.min(), weights=weight)
        over = np.nonzero(line > 0.135 * line.max())[0]
        return float(over[-1] - over[0] + 1) * PIXEL
    return dict(centre=centre.tolist(), thin=thin.tolist(), wide=wide.tolist(), thickness=across(thin), width=across(wide), too_bright=full > 0.001)


def place(sheet, reference, up):
    """sideways and up, in um, from the red sheet"""
    step = (np.array(sheet["centre"]) - np.array(reference["centre"])) * PIXEL
    return np.array([step @ np.array(reference["wide"]), up * (step @ np.array(reference["thin"]))])


def learn(response, turned, moved):
    """correct the table of what one minute on each screw does, from a turn of at least 2 minutes"""
    turned = np.array(turned, float)
    if turned @ turned < 4:
        return response
    return response + 0.5 * np.outer(moved - response @ turned, turned) / (turned @ turned)


def advice(response, wanted):
    turns = np.linalg.solve(response, wanted)
    biggest = np.abs(turns).max()
    if biggest > MOST:
        turns *= MOST / biggest
    return np.round(turns * 2) / 2


NAME = ("front screw", "back screw")


def words(minutes):
    """a turn in hours and nudges: 5 minutes on the clock face are 1 hour, 1 minute is a nudge"""
    whole = int(round(abs(minutes)))
    if whole == 0:
        return "leave it"
    hours, nudges = divmod(whole, 5)
    parts = ([f"{hours} hour{'s' if hours != 1 else ''}"] if hours else []) + ([f"{nudges} nudge{'s' if nudges != 1 else ''}"] if nudges else [])
    return " and ".join(parts) + (" clockwise" if minutes > 0 else " anticlockwise")


def grab(camera=0):
    """one picture from the USB camera, as a grey image"""
    try:
        import cv2
    except ImportError:
        raise SystemExit("To let the program take the picture itself, install opencv-python. Or save a picture and give its name.")
    source = cv2.VideoCapture(camera)
    for _ in range(5):                                   # the first frames are often dark
        good, frame = source.read()
    source.release()
    if not good:
        raise SystemExit("No picture from the camera. Is its USB plug in?")
    name = pathlib.Path("aim_last.png").resolve()
    cv2.imwrite(str(name), cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY))
    return str(name)


def shine(port, laser, ma, camera):
    """switch one laser on with Trio's command for focusing, take the picture, switch it off"""
    try:
        import serial
    except ImportError:
        raise SystemExit("--port needs pyserial: pip install pyserial")
    with serial.Serial(port, 115200, timeout=3) as link:
        link.write(f"laser focus {laser} {ma}\n".encode())
        answer = link.readline().decode(errors="replace").strip()
        if "error" in answer or "why" in answer:
            link.write(b"laser off\n")
            raise SystemExit(f"Trio did not switch the {laser} laser on: {answer}\nIs the cover down, the FULL jumper off, and was button 1 pressed in the last 10 seconds?")
        time.sleep(1.5)
        try:
            return grab(camera)
        finally:
            link.write(b"laser off\n")
            link.readline()


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("laser", choices=list(ABOVE_RED))
    parser.add_argument("picture", nargs="?", help="a saved picture; left out, the program takes one from the USB camera")
    parser.add_argument("--camera", type=int, default=0, help="which camera of the computer, if it has more than one")
    parser.add_argument("--port", help="Trio's USB port. The program then switches the laser on for the picture and off again")
    parser.add_argument("--ma", type=float, help="laser current for the picture, if the sheet is too dark or too bright at the usual one")
    parser.add_argument("--turned", nargs=2, type=float, metavar=("FRONT", "BACK"), help="only if you did not turn as told: what you turned each screw, in minutes on the clock face (5 are 1 hour), plus is clockwise")
    parser.add_argument("--up", choices=["top", "bottom"], help="which edge of the picture is towards the nozzle (the program finds out by itself from the trial turns)")
    given = parser.parse_args(arguments)
    if not given.picture:
        given.picture = shine(given.port, given.laser, given.ma or FOCUS_MA[given.laser], given.camera) if given.port else grab(given.camera)
    file = pathlib.Path(given.picture).resolve().parent / "aim_notes.json"
    notes = json.loads(file.read_text()) if file.exists() else {}
    if given.up:
        notes["up"] = 1 if given.up == "top" else -1
    up = notes.get("up", 1)
    sheet = measure(given.picture)
    said = [f"{given.laser}: {sheet['thickness']:.0f} um thick (goal {THIN[given.laser]:.0f}), {sheet['width']:.0f} um wide"]
    if sheet["too_bright"]:
        said.append("Parts of the picture are fully white. Lower the exposure and take it again, the numbers are not good.")
    mine = notes.setdefault(given.laser, {})
    if given.laser == "red":
        mine["sheet"] = sheet
        said.append("Red is the reference. Take green and violet next.")
        if any(c in notes and "at" in notes[c] for c in ("green", "violet")):
            said.append("Red was measured again: take new pictures of green and violet before you turn them.")
        file.write_text(json.dumps(notes, indent=1))
        print("\n".join(said))
        return said
    if "sheet" not in notes.get("red", {}):
        raise SystemExit("Take a picture of the red sheet first: python aim_camera.py red red.png")
    at = place(sheet, notes["red"]["sheet"], up)
    known = mine.get("known", [None, None])                 # what one minute on each screw does: sideways and up, in um
    if not given.turned and "at" in mine and any(mine.get("advised", [0, 0])):
        given.turned = mine["advised"]                    # the hand did as told, as well as a hand can
    if given.turned and "at" in mine:
        moved = at - np.array(mine["at"])
        alone = [k for k in (0, 1) if given.turned[k] and not given.turned[1 - k]]
        if None in known and alone and abs(given.turned[alone[0]]) >= 3:
            known[alone[0]] = (moved / given.turned[alone[0]]).tolist()
            if None not in known and "up" not in notes and known[0][1] + known[1][1] < 0:
                notes["up"] = up = -up                   # both screws clockwise must raise the sheet
                at[1] = -at[1]
                known = [[k[0], -k[1]] for k in known]
                said.append("The picture is upside down for this program. It has turned it over and will remember.")
            elif None not in known:
                notes.setdefault("up", up)
        elif None not in known:
            known = learn(np.array(known).T, given.turned, moved).T.tolist()
    mine["known"] = known
    if None in known:
        which = known.index(None)
        turns = np.zeros(2); turns[which] = TRIAL
        said.append(f"Trial turn, so the program learns what the {NAME[which]} does: turn the {NAME[which]} {words(TRIAL)} and leave the other.")
        said.append(f"Then close the cover and run the same line again:  python aim_camera.py {given.laser}")
        mine.update(sheet=sheet, at=at.tolist(), advised=turns.tolist())
        file.write_text(json.dumps(notes, indent=1))
        print("\n".join(said))
        return said
    response = np.array(known, float).T
    wanted = np.array([0.0, ABOVE_RED[given.laser]]) - at
    said.append(f"It is {abs(at[1]):.0f} um {'above' if at[1] > 0 else 'below'} red (goal {abs(ABOVE_RED[given.laser]):.0f} {'above' if ABOVE_RED[given.laser] > 0 else 'below'}) and {abs(at[0]):.0f} um to the {'right' if at[0] > 0 else 'left'} of it (goal 0).")
    if np.hypot(*wanted) < CLOSE:
        said.append("Close enough. Leave the screws, the gauge pins set the final place.")
        turns = np.zeros(2)
    elif abs(np.linalg.det(response)) < 1:
        said.append(f"The two screws seem to do the same thing. Turn the front screw alone {words(3)}, then run the same line again.")
        turns = np.array([3.0, 0.0])
    else:
        turns = advice(response, wanted)
        turns = np.round(turns)
        said.append(f"Front screw: {words(turns[0])}. Back screw: {words(turns[1])}.")
        said.append(f"Then close the cover and run the same line again:  python aim_camera.py {given.laser}")
    mine.update(sheet=sheet, at=at.tolist(), advised=turns.tolist())
    file.write_text(json.dumps(notes, indent=1))
    print("\n".join(said))
    return said


if __name__ == "__main__":
    main()
