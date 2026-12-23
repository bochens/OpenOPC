"""Two pumps on one step-down converter: currents, losses and USB load.

Circuit: 5 V - U9 (TLV62568A) - L1 - FB3 - J7, then for each pump its own 3.3 ohm resistor and the motor.
A pump that stands still is only its winding resistance. That value is not in the data sheet, so it is swept.
Converter: 100 and 60 mohm switches, L1 48 mohm, 1.5 MHz, current limit 2 A (typical).
"""
R_SER, FB3, VIN, F = 3.3, 0.15, 5.0, 1.5e6
OLD_K, NEW_K = 20.8, 28.9            # K/W, chip to pad (old regulator) and chip to board (converter)

def load(v, pumps):
    """v at J7. pumps: ('run', amps), ('still', ohms), ('short',), ('open',)"""
    return [p[1] if p[0] == 'run' else v / (R_SER + p[1]) if p[0] == 'still' else v / R_SER if p[0] == 'short' else 0.0 for p in pumps]

def converter(v, i):
    vo = v + i * FB3; d = min(1, (vo + i * .108) / VIN)
    ripple = vo * (1 - d) / (1e-6 * F); i2 = i * i + ripple ** 2 / 12
    loss = i2 * (d * .1 + (1 - d) * .06) + .5 * VIN * i * 20e-9 * F + VIN * .006
    coil = i2 * .048
    return loss, coil, (vo * i + loss + coil) / VIN, i + ripple / 2

def show(name, v, pumps):
    a = load(v, pumps); i = sum(a); loss, coil, usb, peak = converter(v, i); old = (VIN - v - i * FB3) * i
    print(f"{name:46s} {v:4.1f} V  {' + '.join(f'{x:.2f}' for x in a):12s} A  coil peak {peak:4.2f} A  U9 {loss:4.2f} W  from 5 V {usb:4.2f} A"
          f"  resistors {' '.join(f'{x * x * R_SER:.2f}' for x in a)} W | one linear regulator: {old:4.2f} W, {i:4.2f} A")
    return loss, usb, i, old

print('Both pumps at the same setting, J7 pins 1 and 2')
show('Normal, 2.2 V at each pump', 2.2 + .20 * R_SER, [('run', .20)] * 2)
show('High, 3.5 V at each pump', 3.5 + .23 * R_SER, [('run', .23)] * 2)
show('Highest setting', 4.7, [('run', .23)] * 2)
for r in (4, 6, 10):
    show(f'Both start at the 2.0 V setting, {r} ohm windings', 2.0, [('still', r)] * 2)
for r in (4, 6, 10):
    show(f'Both stuck at the highest setting, {r} ohm', 4.7, [('still', r)] * 2)
show('One stuck, 4 ohm, the other runs', 3.5, [('still', 4), ('run', .20)])
show('One wire shorted, normal setting', 2.9, [('short',), ('run', .20)])
show('One wire shorted, highest setting', 4.7, [('short',), ('run', .23)])
show('One pump unplugged', 2.9, [('open',), ('run', .20)])
print()
fb, a, b, c = .6, 56e3, 9.76e3, 39.2e3 + 10e3
print('Setting range at J7:', ', '.join(f'PUMP_SET {s:.1f} V gives {fb * (1 + a / b + a / c) - s * a / c:.2f} V' for s in (0, 1.65, 3.1, 3.3)))
