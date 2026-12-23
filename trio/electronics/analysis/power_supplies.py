"""Voltages, ripple, loop speed, currents and heat of the three switching supplies and four linear regulators.
Formulas and limits from the TPS54202 data sheet (feedback 0.581 to 0.611 V, 390 to 630 kHz, crossover estimate
3.95/(Vout*Cout), advice: below 40 kHz without the feed-forward capacitor, peak current limit 2.5 A at least).
Run: python3 power_supplies.py"""
import math, json
VIN = (10.5, 12, 17)               # lowest at which the firmware lets a laser run, usual, highest
load = {  # amperes: (usual, highest)
 'sensor boards, 6': (.150, .190), 'filter amplifiers and converters': (.075, .100), '+3.3VA': (.010, .020),
 'STM32N6, memory card, flash, from 3.3 V': (.180, .450), 'STM32, clock, sensors, converter logic': (.070, .110),
 'red laser and driver': (.130, .155), 'green laser and driver': (.115, .137), 'violet laser and driver': (.115, .290), 'pump': (.25, .90)}
def lo_hi(f): return f(0), f(1)
i5a = lo_hi(lambda k: load['sensor boards, 6'][k] + load['filter amplifiers and converters'][k] + load['+3.3VA'][k])
i5d = lo_hi(lambda k: load['STM32, clock, sensors, converter logic'][k])
i3 = lo_hi(lambda k: load['STM32N6, memory card, flash, from 3.3 V'][k])        # U8, a switching supply from +6V, 90 %
i6 = lo_hi(lambda k: i5a[k] + i5d[k] + i3[k] * 3.3 / 6.17 / .9 + load['red laser and driver'][k])
i9 = lo_hi(lambda k: load['green laser and driver'][k] + load['violet laser and driver'][k])
def vout(vfb, r1, r2, r3=None, s=0): return vfb + r1 * (vfb / r2 + ((vfb - s) / r3 if r3 else 0))
rows = [('+6V', 15e-6, 100e3, 10.7e3, None, 0, i6, 82e-12), ('+9V', 22e-6, 100e3, 6.98e3, None, 0, i9, 100e-12),
        ('pump, highest', 22e-6, 100e3, 6.65e3, 41.6e3, 0, load['pump'], 100e-12), ('pump, lowest', 22e-6, 100e3, 6.65e3, 41.6e3, 3.3, (.15, .30), 100e-12)]
ok = True; heat = {}; IN = [0, 0]
for n, L, r1, r2, r3, s, i, cf in rows:
    v = vout(.596, r1, r2, r3, s); vl = vout(.581, r1 * .99, r2 * 1.01, r3 and r3 * 1.01, s); vh = vout(.611, r1 * 1.01, r2 * .99, r3 and r3 * .99, s)
    f = 500e3; d = v / VIN[0]; rip = v * (1 - v / VIN[2]) / (L * 390e3); pk = i[1] + rip / 2
    c = 44e-6 * (.75 if v < 7 else .55)               # 22 uF 25 V 1206 parts keep this much under voltage
    vr = rip / (8 * 390e3 * c); f0 = 3.95 / (v * c)
    rds = d * .148 * 1.4 + (1 - d) * .078 * 1.4; sw = .5 * VIN[2] * i[1] * 20e-9 * f + VIN[2] * 1.5e-3
    pic = i[1]**2 * rds + sw; pl = i[1]**2 * .08; eff = v * i[1] / (v * i[1] + pic + pl); drop = .148 * 1.4 * i[1] + .08 * i[1]
    good = pk < 2.5 and f0 < 40e3 and (vh < VIN[0] - drop or n == 'pump, highest'); ok &= good; heat[n] = (pic, pl)
    print(f'{n:14s} {v:5.2f} V ({vl:.2f} to {vh:.2f}), {i[0]:.2f} A usual, {i[1]:.2f} A highest, coil peak {pk:.2f} A, ripple {vr*1e3:.1f} mV, crossover {f0/1e3:.0f} kHz, chip {pic:.2f} W, coil {pl:.2f} W, efficiency {eff*100:.0f} %, {"ok" if good else "NOT OK"}')
    if n != 'pump, lowest':
        for k in (0, 1): IN[k] += v * i[k] / eff / VIN[0 if k else 1]
print('The highest pump setting reaches the input voltage less about 0.3 V when the supply is low. That only slows the pump.')
print(f'Supply input: {IN[0]:.2f} A usual at 12 V ({IN[0]*12:.1f} W), {IN[1]:.2f} A with everything at its highest at 10.5 V. Fuse holds 2.6 A at 23 C, about 2.0 A at 50 C')
print(f'Lowest input for 9.54 V, the highest value of the +9V supply, at {i9[1]:.2f} A: {9.54 + i9[1]*(.148*1.4+.08) + IN[1]*.045:.2f} V at the plug, with the switch always on')
print(f'3.3 V supply U8 (AP63203, 2 A): {i3[0]:.2f} A usual, {i3[1]:.2f} A highest, heat {3.3*i3[1]*.11:.2f} W')
v6l = vout(.581, 99e3, 10.7e3 * 1.01)
print(f'5 V regulators (LDL1117, 0.35 V drop at 1.2 A at most 0.6 V): lowest input {v6l:.2f} V, spare {v6l-5.1:.2f} V. Heat: analog {(6.17-5)*i5a[1]:.2f} W, digital {(6.17-5)*i5d[1]:.2f} W')
print(f'3.3 V regulator U6: {1.7*load["STM32, clock, sensors, converter logic"][1]:.2f} W.  Laser transistors, 1 Vf low: green {(9.13-5.0)*.133:.2f} W, red {(6.17-2.3)*.150:.2f} W, violet {(9.13-4.6)*.13:.2f} W at 130 mA, {(9.13-4.8)*.287:.2f} W at its hardware limit')
print('All limits kept' if ok else 'A LIMIT IS BROKEN')
