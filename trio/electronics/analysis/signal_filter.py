"""Filter and converter driver of one sensor channel, in ngspice, with 1 % and 5 % part spreads.

Circuit: sensor board output (49.9 ohm) and reference (49.9 ohm), 1k in, 2.74k feedback, 1k to the amplifier,
130 pF across, 33 pF feedback each side, THS4551 (150 MHz gain bandwidth, second pole at 300 MHz, 3.3 nV and 0.5 pA per
root Hz from the data sheet), 22 ohm each side into 1 nF and the converter's 16 pF.
Run: python3 signal_filter.py     (needs ngspice and numpy)
"""
import subprocess, tempfile, sys, os
import numpy as np
rng = np.random.default_rng(3)
def deck(k, control, loop=False, gbw=135e6):
    r = lambda n, v: v * k.get(n, 1)
    amp = f"""Ga 0 x INP INN 1
Ra x 0 1e6
Ca x 0 {1/(2*np.pi*gbw):.5e}
Gb 0 y x 0 1e-3
Rb y 0 1k
Cb y 0 {1/(2*np.pi*300e6*1e3):.5e}
Eop dp 0 y 0 0.5
Eon dn 0 y 0 -0.5
"""
    if loop: amp = amp.replace('Ga 0 x INP INN 1', 'Vt lt 0 dc 0 ac 1\nGa 0 x lt 0 1')
    src = 'Vs sg 0 dc 0 ac 0' if loop else 'Vs sg 0 dc 0 ac -1 pulse(0 -1 1u 5n 5n 10u 100u)'
    return f"""* channel
{src}
Rs1 sg o1 49.9
Rs2 0 o2 49.9
R1 o1 an {r('R1',1e3)}
R2 o2 ap {r('R2',1e3)}
R3 an OP {r('R3',2.74e3)}
R4 ap ON {r('R4',2.74e3)}
R5 an INN {r('R5',1e3)}
R6 ap INP {r('R6',1e3)}
C1 an ap {r('C1',130e-12)}
C2 INN OP {r('C2',33e-12)}
C3 INP ON {r('C3',33e-12)}
Ci1 INP 0 1.2p
Ci2 INN 0 1.2p
{amp}Rp dp OP 5
Rn dn ON 5
R7 OP a {r('R7',22)}
R8 ON b {r('R8',22)}
C4 a b {r('C4',1e-9)}
C5 a 0 16p
C6 b 0 16p
.control
set filetype=ascii
{control}
.endc
.end
"""
def run(d, n):
    t = tempfile.mkdtemp(); f = t + '/o.txt'
    open(t + '/a.cir', 'w').write(d.replace('OUT', f)); p = subprocess.run(['ngspice', '-b', t + '/a.cir'], capture_output=True, text=True)
    if not os.path.exists(f): sys.exit(p.stdout[-1500:] + p.stderr[-1500:])
    return np.loadtxt(f)
AC = 'ac dec 60 1k 200meg\nwrdata OUT vdb(a,b)'
def one(k={}, **kw):
    a = run(deck(k, AC, **kw), 1); f, g = a[:, 0], a[:, 1]; i = np.argmax(g < g[0] - 3)
    return g[0], f[i], max(g) - g[0], np.interp(np.log10(3e6 - 1e6), np.log10(f), g) - g[0]
g, f3, pk, al = one()
print(f'Typical: gain {10**(g/20):.3f}, 3 dB at {f3/1e6:.2f} MHz, peaking {pk:.2f} dB')
l = run(deck({}, 'ac dec 100 1 1000meg\nwrdata OUT vdb(INP,INN) vp(INP,INN)', loop=True), 2)
f, m, ph = l[:, 0], l[:, 1], np.unwrap(l[:, 3]); i = np.argmax(m < 0)
print(f'Loop: crosses 1 at {f[i]/1e6:.0f} MHz, phase margin {180 + np.degrees(ph[i] - ph[0]):.0f} degrees')
R = []
for _ in range(200):
    k = {n: 1 + rng.uniform(-.005, .005) for n in ('R1','R2','R3','R4','R5','R6')} | {n: 1 + rng.uniform(-.05, .05) for n in ('C1','C2','C3','C4')} | {n: 1 + rng.uniform(-.01, .01) for n in ('R7','R8')}
    R.append(one(k, gbw=135e6 * rng.uniform(.75, 1.25)))
R = np.array(R)
print(f'200 random boards: gain {10**(R[:,0].min()/20):.3f} to {10**(R[:,0].max()/20):.3f}, 3 dB at {R[:,1].min()/1e6:.2f} to {R[:,1].max()/1e6:.2f} MHz, peaking up to {R[:,2].max():.2f} dB')
t = run(deck({}, 'tran 5n 12u 0 5n\nwrdata OUT v(a,b)'), 1); x, y = t[:, 0], t[:, 1]; e = np.mean(y[(x > 9e-6) & (x < 1e-5)])
ov = y.max() / e - 1; last = x[np.where(abs(y[x < 1e-5] / e - 1) > .001)[0].max()] - 1e-6
print(f'Step: overshoot {ov*100:.1f} %, within 0.1 % after {last*1e6:.2f} us')
