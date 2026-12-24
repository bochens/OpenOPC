"""How many looks does the gauge pin step need, and where does the sheet end up? A made-up builder with a rough hand.

Reading = share of the sheet that passes under the pin's tip, for a Gaussian sheet (1/e2 half thickness W).
Policy "table": the stateless table (under 5 %: 1 hour, 5 to 35 %: a nudge, 35 to 65 %: done).
Policy "halving": done from 10 to 90 %; otherwise turn by a step that starts at 1 hour and halves when the direction turns
(1 hour, half an hour, a nudge on both screws, a nudge on the front screw alone); a turn of direction at the last is also done."""
import json
import numpy as np
from scipy.special import erfc

W = {"green": 15.5, "red": 19.5, "violet": 12.0}          # um
PER_DEGREE = {"green": 4.0, "red": 5.3, "violet": 4.0}    # um of height for one degree on both screws
HOUR, HALF, NUDGE, ONE = 30.0, 15.0, 5.0, 2.5      # ONE: a nudge on the front screw alone, half the height of a nudge on both
rng = np.random.default_rng(4)


def reading(x, w):
    """x: sheet above the tip, um"""
    return float(np.clip(0.5 * erfc(np.sqrt(2) * x / w) + rng.normal(0, 0.02), 0, 1))


def hand(angle):
    """what a hand does when told an angle: 15 % off and 2 degrees of scatter, never less than 2 degrees"""
    if abs(angle) == ONE:                                 # one screw, a nudge of 2 to 8 degrees: half of that in height
        return np.sign(angle) * max(5 * (1 + 0.15 * rng.normal()) + 2.0 * rng.normal(), 2.0) / 2
    done = abs(angle) * (1 + 0.15 * rng.normal()) + 2.0 * rng.normal()
    return np.sign(angle) * max(done, 2.0)


def table(r, state):
    if 0.35 <= r <= 0.65:
        return None
    way = -1 if r < 0.35 else 1                           # low reading: sheet too high, turn anticlockwise (down)
    return way * (HOUR if r < 0.05 or r > 0.95 else NUDGE)


def halving(r, state):
    if 0.10 <= r <= 0.90:
        return None
    way = -1 if r < 0.10 else 1
    step = state.get("step", HOUR)
    if state.get("way") not in (None, way):
        if step == ONE:
            return None                                   # one screw by one nudge takes it from one end to the other: as close as a hand gets
        step = HALF if step == HOUR else NUDGE if step == HALF else ONE
    state.update(way=way, step=step)
    return way * step


def run(policy, colour, start):
    x, state = start, {}
    for look in range(1, 41):
        turn = policy(reading(x, W[colour]), state)
        if turn is None:
            return look, x
        x += hand(turn) * PER_DEGREE[colour]              # clockwise raises the sheet
    return None, x


out = {}
for name, policy in (("table", table), ("halving", halving)):
    for colour in W:
        looks, ends = [], []
        for _ in range(4000):
            n, x = run(policy, colour, rng.uniform(-300, 300))
            looks.append(n)
            ends.append(x)
        finished = np.array([n is not None for n in looks])
        n = np.array([n for n in looks if n is not None], float)
        e = np.abs(np.array(ends)[finished])
        out[f"{name} {colour}"] = dict(finished_percent=round(100 * finished.mean(), 1), looks_median=float(np.median(n)), looks_95=float(np.percentile(n, 95)),
                                       looks_most=float(n.max()), error_95_um=round(float(np.percentile(e, 95)), 1), error_most_um=round(float(e.max()), 1))
        print(name, colour, out[f"{name} {colour}"])
json.dump(out, open("pin_loop.json", "w"), indent=1)
