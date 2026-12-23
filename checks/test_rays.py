"""Checks of the ray tracer against answers known on paper."""
import pathlib

import numpy as np

import light_signal
from light_signal import Optics, jet
from light_stray import CASES, STRAY_PARTS, follow
from rays import lambert, sphere_points

STEP = pathlib.Path(__file__).parent.parent / "light/cad/openopc_light.step"


def test_lambert_is_cosine():
    d = lambert(np.tile([0.0, 0, 1], (200_000, 1)), np.random.default_rng(1))
    assert (d[:, 2] >= -1e-9).all()
    assert abs(d[:, 2].mean() - 2 / 3) < 0.005          # mean cosine of a dull surface


def test_direct_view_of_chip():
    """From the jet the chip covers a known solid angle, and nothing stands in between."""
    opt = Optics(STEP)
    way = opt.to_chip(np.zeros(3), sphere_points(400_000))
    a, h = 1.325, 17.0
    exact = np.arcsin(a * a / (a * a + h * h)) / np.pi      # share of the sphere, square on axis
    assert abs((way == 1).mean() / exact - 1) < 0.02


def test_followed_light_agrees_with_direct_view(monkeypatch):
    """Light sent evenly from the jet must reach the chip as often as the signal code says."""
    monkeypatch.setattr(light_signal, "CLEAR", 12.5)        # followed light also uses the mirror's rim
    opt = Optics(STEP, STRAY_PARTS)
    d = sphere_points(300_000)
    way = opt.to_chip(np.zeros(3), d)
    expect = (way == 1).mean() + 0.85 * (way == 2).mean()
    case = dict(CASES["typical"], plastic=1e-9, mirror=0.0, glass=0.0)
    opt_sum = follow(opt, np.zeros((len(d), 3)), d, np.ones(len(d)), case, np.random.default_rng(2))[0] / len(d)
    assert opt_sum >= expect * 0.98
    assert opt_sum < expect * 1.03
    assert len(jet()) == 24
