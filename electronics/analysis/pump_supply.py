"""Two pumps on one step-down converter: currents, losses, fuses and USB load.

Circuit: 5 V - U9 (TLV62568A) - L1 - then a resettable fuse for each pump (F2, F3: 0805L050) and the motor.
A pump that stands still is only its winding resistance. That value is not in the data sheet, so it is swept.
Converter: 100 and 60 mohm switches, L1 48 mohm, 1.5 MHz. It holds its current to about 2 A, so the voltage drops instead.
Fuse: 0.15 to 0.85 ohm. Holds 0.50 A at 20 C, 0.37 A at 50 C, 0.29 A at 70 C and 0.23 A at 85 C. Opens for certain at twice that.
"""
VIN, F, LIMIT = 5.0, 1.5e6, 2.0
HOLD = ((20, .50), (50, .37), (70, .29))

def conduct(p, r_fuse):
    return 1 / (r_fuse + p[1]) if p[0] == 'still' else 1 / r_fuse if p[0] == 'short' else 0.0

def load(v, pumps, r_fuse):
    """Current of each pump, and the voltage left once the converter limits its current"""
    run = sum(p[1] for p in pumps if p[0] == 'run'); g = sum(conduct(p, r_fuse) for p in pumps)
    if run + g * v > LIMIT: v = (LIMIT - run) / g
    return v, [p[1] if p[0] == 'run' else v * conduct(p, r_fuse) for p in pumps]

def converter(vo, i):
    d = min(1, (vo + i * .108) / VIN); ripple = vo * (1 - d) / (1e-6 * F); i2 = i * i + ripple ** 2 / 12
    loss = i2 * (d * .1 + (1 - d) * .06) + .5 * VIN * i * 20e-9 * F + VIN * .006
    return loss, (vo * i + loss + i2 * .048) / VIN

def show(name, v, pumps, r_fuse=.5):
    vo, a = load(v, pumps, r_fuse); i = sum(a); loss, usb = converter(vo, i); out = []
    for x in a:
        t = [('opens' if x >= 2 * h else 'holds' if x <= h else 'may open') + f' at {c} C' for c, h in HOLD]
        out.append(f'{x:.2f} A ' + (', '.join(t) if x else 'unplugged'))
    print(f'{name}\n   set {v:.1f} V, output {vo:.1f} V, {i:.2f} A, U9 loses {loss:.2f} W, {usb:.2f} A from 5 V')
    for k, t in enumerate(out): print(f'   fuse {"F2" if k == 0 else "F3"}: {t}')

print('Both pumps run at the same setting, J7 pins 1 and 2\n')
show('Normal, 2.2 V at each pump', 2.3, [('run', .20)] * 2)
show('High, 3.5 V at each pump', 3.6, [('run', .23)] * 2)
show('Highest setting', 4.7, [('run', .23)] * 2)
for r in (4, 6, 10): show(f'Both start at the 2.0 V setting, {r} ohm windings', 2.0, [('still', r)] * 2)
for r in (4, 6, 10): show(f'Both stuck at the highest setting, {r} ohm windings', 4.7, [('still', r)] * 2)
show('One stuck at the normal setting, 4 ohm', 2.3, [('still', 4), ('run', .20)])
for r in (.15, .85): show(f'One wire shorted at the normal setting, fuse at {r} ohm', 2.3, [('short',), ('run', .20)], r)
show('One wire shorted at the highest setting, fuse at 0.85 ohm', 4.7, [('short',), ('run', .23)], .85)
show('One pump unplugged', 2.3, [('open',), ('run', .20)])
fb, a, b, c = .6, 56e3, 9.76e3, 39.2e3 + 10e3
print('\nSetting range:', ', '.join(f'PUMP_SET {s:.1f} V gives {fb * (1 + a / b + a / c) - s * a / c:.2f} V' for s in (0, 1.65, 3.1, 3.3)))
