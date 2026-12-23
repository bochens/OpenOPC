"""Rough laser hazard numbers for OpenOPC version 1. Standard library only.

Calculated, not measured. They support a safety review, they don't replace one.
The exposure limits are the commonly published ones for a visible, continuous
beam. A qualified person must confirm them against the current standard.
"""
import math

POWER = 0.12              # W, pessimistic for an ML101J25 (100 mW absolute maximum)
WAVELENGTH = 658e-9       # m
PUPIL = 3.5e-3            # m, radius of a 7 mm pupil
LIMITS = {"0.25 s": 25.4, "long exposure": 10.0}  # W/m2
WIDTH, HEIGHT = 1.05e-3, 0.55e-3  # m, beam half-widths at 1/e2
LENS = 0.05               # m, cylindrical lens focal length

pupil_area = math.pi * PUPIL**2
print("Eye limits through a 7 mm pupil")
for name, limit in LIMITS.items():
    power = limit * pupil_area
    print(f"  {name}: {power * 1e3:.2f} mW, eyewear OD {math.log10(POWER / power):.1f}")


def share_into_pupil(half_y, half_z):
    """Share of a Gaussian beam entering a square of the pupil's area, on axis."""
    side = PUPIL * math.sqrt(math.pi) / 2
    return math.erf(math.sqrt(2) * side / half_y) * math.erf(math.sqrt(2) * side / half_z)


def hazard_distance(half_y, half_z):
    """Distance where the pupil receives the 0.25 s limit."""
    limit = LIMITS["0.25 s"] * pupil_area
    low, high = 0.01, 1e5
    for _ in range(100):
        middle = math.sqrt(low * high)
        if POWER * share_into_pupil(half_y(middle), half_z(middle)) > limit:
            low = middle
        else:
            high = middle
    return low


spread_y = WAVELENGTH / (math.pi * WIDTH)
spread_z = WAVELENGTH / (math.pi * HEIGHT)
bare = hazard_distance(lambda r: math.hypot(WIDTH, spread_y * r), lambda r: math.hypot(HEIGHT, spread_z * r))
sheet = hazard_distance(lambda r: math.hypot(WIDTH, spread_y * r), lambda r: HEIGHT / LENS * r)
print(f"Hazard distance: {bare:.0f} m before the lens, {sheet:.0f} m after it")

waist = WAVELENGTH * LENS / (math.pi * HEIGHT)
print(f"Sheet half thickness {waist * 1e6:.0f} um, focus slack {math.pi * waist**2 / WAVELENGTH * 1e3:.1f} mm")

print("Steady temperature rise where the beam lands (large block, uniform spot)")
for name, area_mm2, conductivity in (
    ("beam on PETG", 2.1 * 1.1, 0.2),
    ("trap spot on PETG, glass missing", 2.1 * 0.7, 0.2),
    ("trap spot on black glass", 2.1 * 0.7, 1.1),
    ("trap spot on aluminium", 2.1 * 0.7, 150),
):
    radius = math.sqrt(area_mm2 * 1e-6 / math.pi)
    print(f"  {name}: {POWER / (math.pi * radius * conductivity):.1f} K")

solid_angle = math.pi * 1.08e-3**2 / 0.064**2
print(f"White object in the beam, light up the inlet: {POWER / math.pi * solid_angle * 1e6:.0f} uW")

print("Cover-switch line if the sense pin drives 3.3 V with the cover open (R18 = 1k)")
for sense in (1e3, 100e3):
    print(f"  R19 = {sense / 1e3:.0f}k: {3.3 * 1e3 / (1e3 + sense):.2f} V (supply switch is on above 1.0 V, off below 0.35 V)")
