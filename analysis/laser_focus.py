"""Focus the OpenOPC laser from two photos of the light sheet.

    python laser_focus.py model                 how sheet size depends on lens turn
    python laser_focus.py measure PHOTO [PIXEL] sheet thickness, width, tilt, position
    python laser_focus.py turn T1 T2 DEGREES    how far to turn next, from two
                                                thicknesses (um) and the turn between them

PHOTO is a raw .dng file, straight from the camera. Ordinary JPEG and PNG photos
are brightened in a curved way that makes the sheet look about 1.5 times too
thick, so they are refused unless the name ends in _linear.png. PIXEL is the
camera pixel size in um (1.4 for an OV5647, the default). "measure" needs numpy
and rawpy (Pillow for PNG). All model numbers are calculated, not measured.
"""
import math
import sys

WAVELENGTH = 658e-9   # m
COLLIMATOR = 4.02e-3  # m, focal length of the same lens type (G-2), from a listing
PITCH = 0.5e-3        # m per turn, M9 x 0.5 thread
CYLINDER = 0.05024    # m, focal length of Edmund 46-195 at 658 nm (50 mm at 588 nm)
LASER_TO_LENS = 11.8e-3
LENS_TO_JET = 50.45e-3  # m, from the curved face's principal plane; flat face is 49.2 mm away
FWHM_SLOW, FWHM_FAST = 9.5, 17.0  # degrees, ML101J25 datasheet, typical


def half_width(fwhm):
    """1/e2 half width just after the collimating lens."""
    return COLLIMATOR * math.tan(math.radians(fwhm * 0.8493))


def full_width_at_jet(turn, fwhm, through_cylinder):
    """Full 1/e2 width at the jet, after turning the lens from exact collimation."""
    source = WAVELENGTH * COLLIMATOR / (math.pi * half_width(fwhm))
    q = complex(COLLIMATOR + turn / 360 * PITCH, math.pi * source**2 / WAVELENGTH)
    q = 1 / (1 / q - 1 / COLLIMATOR) + LASER_TO_LENS
    if through_cylinder:
        q = 1 / (1 / q - 1 / CYLINDER)
    q += LENS_TO_JET
    return 2 * math.sqrt(-WAVELENGTH / (math.pi * (1 / q).imag))


def model():
    print("turn (deg)  thickness (um)  width (mm)")
    for turn in (-90, -45, -20, -10, -5, 0, 5, 10, 15, 20, 45, 90):
        print(f"{turn:9d}  {full_width_at_jet(turn, FWHM_SLOW, True) * 1e6:14.0f}"
              f"  {full_width_at_jet(turn, FWHM_FAST, False) * 1e3:10.2f}")
    good = [t / 10 for t in range(-300, 300) if full_width_at_jet(t / 10, FWHM_SLOW, True) <= 50e-6]
    print(f"50 um or thinner over {good[-1] - good[0]:.0f} degrees of turn")


def load(path, pixel):
    """Red pixels as a plain array, the level where they saturate, and their spacing in um."""
    import numpy as np

    if path.lower().endswith(".dng"):
        import rawpy

        with rawpy.imread(path) as raw:
            colour = raw.raw_colors_visible
            red = raw.color_desc.decode().index("R")
            row, col = np.argwhere(colour[:2, :2] == red)[0]
            image = raw.raw_image_visible[row::2, col::2].astype(float)
            black = raw.black_level_per_channel[red]
            return image - black, raw.white_level - black, 2 * pixel
    if path.lower().endswith("_linear.png"):
        from PIL import Image

        return np.asarray(Image.open(path).convert("RGB"), dtype=float)[:, :, 0], 255, pixel
    sys.exit("Use the raw .dng file from the camera.")


def measure(path, pixel):
    import numpy as np

    image, full, pixel = load(path, pixel)
    if (image >= 0.97 * full).sum() > 20:
        sys.exit("Too bright: some pixels are saturated. Shorten the exposure and try again.")
    edge = np.concatenate([image[:20].ravel(), image[-20:].ravel()])
    image = image - np.median(edge)
    peak = np.percentile(image, 99.99)
    if peak < max(0.08 * full, 8 * edge.std()):
        sys.exit("Too dark: no clear line in the photo.")
    y, x = np.nonzero(image > 0.3 * peak)
    weight = image[y, x]
    x0, y0 = np.average(x, weights=weight), np.average(y, weights=weight)
    cov = np.cov(np.vstack([x, y]), aweights=weight)
    values, vectors = np.linalg.eigh(cov)
    along, across = vectors[:, 1], vectors[:, 0]
    tilt = (math.degrees(math.atan2(along[1], along[0])) + 90) % 180 - 90
    rows, cols = np.indices(image.shape)
    u = (cols - x0) * along[0] + (rows - y0) * along[1]
    v = (cols - x0) * across[0] + (rows - y0) * across[1]

    def width(position, keep):
        """Full 1/e2 width from a line profile, by fitting a parabola to its logarithm."""
        step = 0.5 if keep is u else 4.0
        index = np.round(position / step).astype(int)
        index -= index.min()
        count = np.bincount(index.ravel(), minlength=index.max() + 1)
        total = np.bincount(index.ravel(), weights=(image * mask).ravel(), minlength=index.max() + 1)
        used = np.bincount(index.ravel(), weights=mask.ravel().astype(float), minlength=index.max() + 1)
        profile = np.where(used > 0, total / np.maximum(used, 1), 0)
        centre = np.arange(len(count)) * step
        good = profile > 0.2 * profile.max()
        a, _, _ = np.polyfit(centre[good], np.log(profile[good]), 2, w=profile[good])
        return 4 * math.sqrt(-1 / (2 * a)) if a < 0 else float("nan")

    # Middle of the line, where the 0.8 mm air jet crosses it.
    mask = np.abs(u) * pixel < 400
    thickness = width(v, u) * pixel
    mask = np.abs(v) < max(3.0, thickness / pixel / 2)
    length = width(u, v) * pixel / 1000
    height, breadth = image.shape
    print(f"thickness {thickness:.0f} um   (goal: 50 or less, best about 37)")
    print(f"width     {length:.2f} mm  (expected about 2.1)")
    print(f"tilt      {tilt:+.1f} deg (goal: within 1.5)")
    print(f"centre    {(x0 - breadth / 2) * pixel / 1000:+.2f} mm sideways, "
          f"{(height / 2 - y0) * pixel / 1000:+.2f} mm up, from the middle of the photo")


def next_turn(first, second, turned):
    """Far from focus, thickness changes evenly with turn. Aim for the zero of that line."""
    if turned == 0 or first == second:
        sys.exit("The two photos must have different thicknesses and a turn between them.")
    slope = (second - first) / turned
    expected = 4.7
    print(f"thickness changes by {abs(slope):.1f} um per degree (expected about {expected})")
    if not 0.5 * expected < abs(slope) < 1.5 * expected:
        print("That is far from expected. The two photos may lie on opposite sides of focus, or one is")
        print("already near it. Take another photo after a smaller turn before you trust this number.")
    print(f"turn next: {-second / slope:+.0f} degrees (+ means the same direction as the turn you just gave)")


if __name__ == "__main__":
    command = sys.argv[1:2]
    if command == ["model"]:
        model()
    elif command == ["measure"] and len(sys.argv) in (3, 4):
        measure(sys.argv[2], float(sys.argv[3]) if len(sys.argv) == 4 else 1.4)
    elif command == ["turn"] and len(sys.argv) == 5:
        next_turn(*map(float, sys.argv[2:5]))
    else:
        sys.exit(__doc__)
