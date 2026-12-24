"""Calculate tables.c from the drawn optics. On a real instrument, calibration with test spheres replaces these numbers."""
import numpy as np
import design as D
from common import GRID, PARTICLES

TAPS, SPAN, WIDTHS, PHASES = 7, 29, 11, 16
WIDE = np.array([.8, 1., 1.25, 1.6, 2.1, 2.8, 3.8, 5.2, 7.2, 9.6, 12.8])*105e-9        # s, signal widths (sigma) that are stored
fs = D.FS; ch = [D.chain(s) for s in range(6)]; cov = [D.alike(c[1], 40) for c in ch]
toep = lambda r, n: np.array([[r[abs(i - j)] for j in range(n)] for i in range(n)])
usual = [int(np.argmin(abs(WIDE - s))) for s in (np.mean(D.SIGMA[:2]), D.SIGMA[2], np.mean(D.SIGMA[:2]))]
fine = np.arange(-20, 26, 1/PHASES/2)/fs; ph = (np.arange(PHASES) + .5)/PHASES - .5
each = [D.pulses(c[0], WIDE, fine) for c in ch]; shapes = [each[1], each[5], each[2]]; late = fine[np.argmax(shapes[0][usual[0]])]
# time zero is the crossing itself, plus the same delay for all, so that slow and fast signals can be compared
long = np.array([[[np.interp((np.arange(SPAN) - SPAN//2 - p)/fs + late, fine, s) for p in ph] for s in k] for k in shapes])
# parts vary, so the ring may be a little faster or slower than the 45 degree sensor. A short filter evens them out
EVEN = 5; k = np.arange(-6, 8)
see = lambda s, off: np.concatenate([np.interp((k + off - p)/fs + late, fine, each[s][w]) for w in range(5) for p in ph])
A = np.array([see(0, o) for o in range(-(EVEN//2), EVEN//2 + 1)]).T; middle = np.eye(EVEN)[EVEN//2]; hold = .08*np.eye(EVEN)
even = np.linalg.solve(A.T@A + hold, A.T@see(1, 0) + hold@middle)
print("ring filter", even.round(3), "left over", float(abs(A@even - see(1, 0)).max()/see(1, 0).max()).__round__(4))
cut = (SPAN - TAPS)//2; short = long[..., cut:-cut]
Ri = np.linalg.inv(toep(cov[5]/cov[5][0], TAPS) + 1e-2*np.eye(TAPS))
weight = np.einsum("awpi,ij,awpj->awp", short, Ri, short); project = np.einsum("awpi,ij->awpj", short, Ri)/weight[..., None]
g = short[1, usual[1]].mean(0); find = Ri@g; find /= find@g        # height 1 in, about 1 out

out = lambda nm: 1.50 + 0j
um = np.geomspace(.06, 45, 316); m = D.steps(out, um)[0].mean(-1)            # size, colour, sensor
noise = np.array([np.sqrt(c[0]) for c in cov])
typical = np.exp(np.log(np.maximum(m[(um > .3) & (um < .6)][:, :2], 1e-6)).mean((0, 1)))[:5]
mix = np.zeros((4, 6))
for k, use in enumerate(([0, 1], [1], [2, 3, 4], [3])): mix[k, use] = typical[use]/noise[use]**2; mix[k] /= mix[k].max()
size, t = D.arrival(); first, second = t[:, 1], t[:, 2] - t[:, 1]
bright = np.array([[np.interp(np.log(d/1.2) + np.linspace(-.25, .25, 9), np.log(um), np.log(m[:, c, :]@mix[0])).mean() for c in (0, 1)] for d in size])      # density near 1.5
small = np.maximum.accumulate(np.log(m[:, 2, 5])) + 1e-4*np.arange(len(um)); keep = um < 3

# polystyrene test spheres of the sizes that are sold: what each sensor should see, for calibration
ball = np.array([.5, .6, .7, .8, .9, 1., 1.3, 1.6, 2.]); H = lambda d: np.log(np.maximum(D.steps(PARTICLES["calibration spheres"], d)[0].mean(-1), 1e-3))
heights = H(ball); heights[:, :2, 5] = 0; step = 1.2; total = lambda d: np.log(np.exp(H(d))[:, :, :5].sum(-1))
slope = np.maximum((total(ball*step) - total(ball/step))/(2*np.log(step)), 1.5); fly = lambda a: np.interp(ball*np.sqrt(1.05), size, a)

# weak absorption, as in mineral dust, changes the brightness of a large particle a lot, so it gets two values
n, k = np.meshgrid(np.arange(1.38, 1.63, .04), (0, .0015, .005, .05)); idx = (n + 1j*k).ravel(); fit_um = np.geomspace(.12, 34, 100)
sig = [(2, 5), (0, 0), (2, 0), (1, 0), (0, 1), (2, 1), (1, 1)] + [(c, s) for s in (2, 3, 4) for c in (0, 2, 1)]       # those that rule out most sizes come first
blur = np.linspace(-.03, .03, 7)                                # each entry stands for sizes within 3 %
F = np.mean([np.log(np.maximum(D.steps(lambda nm: idx, fit_um*np.exp(b)).mean(-1), 1e-9)) for b in blur], 0); fit = np.round(1000*np.maximum([F[:, :, c, s] for c, s in sig], -3) + 3000).transpose(2, 1, 0)      # size, material, signal
fit_range = np.stack([fit.min(1), fit.max(1)], 1)
LIMIT = int(.98*D.FULL)


def c(name, a, kind="float", dims=None):
    a = np.asarray(a); f = (lambda v: str(int(v))) if kind != "float" else (lambda v: (lambda s: s if any(q in s for q in ".e") else s + ".")(f"{v:.6g}") + "f")
    rec = lambda x: "{" + ",".join(f(v) if np.ndim(v) == 0 else "\n " + rec(v) for v in x) + "}"
    return f"static const {kind} {name}{''.join(f'[{q}]' for q in a.shape)} = {rec(a)};\n"


body = lambda a: c("x", a).split(" = ", 1)[1].rstrip(";\n")
with open(D.HERE/"tables.c", "w") as o:
    o.write("/* Made by make_tables.py from the drawn optics. Calculated, not calibrated. */\n#include \"scatter.h\"\n\n")
    o.write(c("um", size) + c("first", first) + c("second", second) + c("bright", bright) + c("small_um", um[keep]) + c("small_log", small[keep]))
    o.write(c("fit_log_um", np.log(fit_um)) + c("fit_signal", sig, "uint8_t") + c("fit", fit, "int16_t") + c("fit_range", fit_range, "int16_t"))
    o.write("\nconst instrument trio_design = {\n .find = " + body(find) + ",\n .unlike = " + body(np.c_[Ri, np.zeros(TAPS)]) + ",\n .even = " + body(even) + ",\n .pulse = {" + ",".join("{\n .shape = " + body(a) + ",\n .project = " + body(b.swapaxes(1, 2)) + ",\n .weight = " + body(d) + "}" for a, b, d in zip(long, project, weight)) + "},\n .mix = " + body(mix))
    o.write(f",\n .usual = {{{', '.join(map(str, usual))}}}, .limit = {LIMIT},\n .sizes = {len(size)}, .um = um, .first = first, .second = second, .bright = bright,\n .steps = {keep.sum()}, .small_um = small_um, .small_log = small_log,\n")
    o.write(f" .fit_sizes = {len(fit_um)}, .materials = {len(idx)}, .signals = {len(sig)}, .fit_log_um = fit_log_um, .fit_signal = fit_signal, .fit = fit[0][0], .fit_range = fit_range}};\n")
    o.write("\n" + c("ball_um", ball) + c("ball_first", fly(first)) + c("ball_second", fly(second)) + c("ball_log", heights) + c("ball_slope", slope))
    o.write(f"\nconst spheres trio_spheres = {{.sizes = {len(ball)}, .um = ball_um, .first = ball_first, .second = ball_second, .log_height = ball_log, .slope = ball_slope}};\n")
print("noise per sensor, steps:", noise.round(2)); print("mix", mix.round(3)); print("usual width", usual, "kept height", [round(float(s.max()), 3) for s in shapes[0]])
print("flight, samples: 0.2 um", first[0].round(2), second[0].round(2), " 14 um", first[-1].round(2), second[-1].round(2)); print("limit", LIMIT, "table", fit.shape)
print("steady light, steps:", [round(x[2], 1) for x in ch])
