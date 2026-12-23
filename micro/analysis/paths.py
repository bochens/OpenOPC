"""Finds the shared checks, so that the scripts in this folder can use them. Import it first."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "checks" / p) for p in ("", "sizing", "sizing/instruments")]
STEP = str(ROOT / "micro" / "cad" / "openopc_micro.step")
