"""The black glass in the beam trap: how much light it lets through, and how warm it and the plastic get.

Calculated, not measured. The light uses the glass maker's table. The heat is solved in 3D on a grid,
for the trap and the part of the optics block around it, once everything has reached a steady temperature.
The rest of the block is left out, so it carries no heat away and the result is a little too warm.
Needs numpy and scipy. Takes about 30 seconds.
"""
import numpy as np
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import cg

POWER = 0.120       # W, pessimistic for an ML101J25 (100 mW absolute maximum)
FAULT = 0.160       # W, estimate for the worst single fault on main board r6
BOX_AIR = 7, 14     # K above the room, usual and with the pump at full load, from housing_checks.py
PASSED_PER_MM = 0.0546   # Schott NG9 at 658 nm, from the maker's table
INDEX = 1.51
AIR, PLASTIC, GLASS, METAL, OUTSIDE = range(5)
CONDUCTIVITY = np.array([0.027, 0.2, 1.1, 200.0, 0.0])   # W/(m K)
AIR_COOLING = 8e-6  # W/(mm2 K), still air and radiation


def passed(thickness):
    """Share of the light that gets through the glass, which stands at 45 degrees to the beam."""
    path = thickness / np.sqrt(1 - (np.sin(np.pi / 4) / INDEX)**2)
    return PASSED_PER_MM**path * 0.92


def shapes(x, y, z, glass, glue):
    """Material at each point, in the instrument's axes. The sizes are those in beam_trap.part.txt."""
    r = np.hypot(y, z)
    m = np.full(x.shape, OUTSIDE, np.int8)
    m[(x < 50) & (abs(y) < 21) & (z < 20) & (z > -38)] = PLASTIC          # optics block
    m[((r < 9.1) & (x > 28) & (x < 50)) | ((r < 6) & (x <= 28))] = AIR    # its bore
    m[((r < 8.9) & (x > 28.2) & (x < 50)) | ((r < 12) & (x >= 50) & (x < 53))] = PLASTIC
    m[(r < 7.6) & (x > 22) & (x < 42)] = AIR
    m[(r < 7.9) & (abs(y) > 3.5) & (x > 28.2) & (x < 42.2)] = PLASTIC     # cheeks beside the glass
    m[(x > 41) & (x < 42) & (abs(y) < 3.4) & (abs(z) < 6.5)] = METAL
    across, along = ((x - 34) - z) / 2**0.5, ((x - 34) + z) / 2**0.5      # the glass leans at 45 degrees
    slot = (abs(across) < 1.925) & (abs(y) < 6.55) & (along < 6.55) & (r < 8.9)
    m[slot] = AIR
    if glass:
        disc = (abs(across) < 1.45) & (np.hypot(along, y) < 6.25)
        m[disc] = GLASS
        if glue:
            m[slot & ~disc & (abs(y) > 4.2) & (abs(along) < 3)] = PLASTIC
    return m


def warming(power, glass=True, glue=True, step=0.5):
    """Hottest point of each material, in K above the air in the box."""
    x, y, z = np.arange(14 + step / 2, 54, step), np.arange(-22 + step / 2, 22, step), np.arange(-39 + step / 2, 21, step)
    m = shapes(*np.meshgrid(x, y, z, indexing="ij"), glass, glue)
    inside, k = m != OUTSIDE, CONDUCTIVITY[m]
    number = np.full(m.shape, -1)
    number[inside] = np.arange(inside.sum())
    loss, rows, columns, links = np.zeros(inside.sum()), [], [], []
    for axis in range(3):
        a = tuple(slice(0, -1) if i == axis else slice(None) for i in range(3))
        b = tuple(slice(1, None) if i == axis else slice(None) for i in range(3))
        both = inside[a] & inside[b]
        link = (step * 1e-3 * 2 / (1 / np.maximum(k[a], 1e-9) + 1 / np.maximum(k[b], 1e-9)))[both]
        i, j = number[a][both], number[b][both]
        rows += [i, j]
        columns += [j, i]
        links += [-link, -link]
        np.add.at(loss, i, link)
        np.add.at(loss, j, link)
        np.add.at(loss, number[a][inside[a] & ~inside[b]], AIR_COOLING * step**2)
        np.add.at(loss, number[b][inside[b] & ~inside[a]], AIR_COOLING * step**2)
    # The beam, about 2.1 x 1 mm, is absorbed by the first solid thing it meets.
    solid = inside & (m != AIR) & (x[:, None, None] > 28.2)
    heat = np.zeros(len(loss))
    spot = [number[solid[:, i, j].argmax(), i, j] for i in np.where(abs(y) < 1.05)[0] for j in np.where(abs(z) < 0.5)[0]]
    heat[spot] = power / len(spot)
    matrix = coo_matrix((np.concatenate(links), (np.concatenate(rows), np.concatenate(columns)))).tocsr() + diags(loss)
    answer, failed = cg(matrix, heat, rtol=1e-7, maxiter=20000, M=diags(1 / loss))
    assert not failed, "the heat calculation did not settle"
    field = np.zeros(m.shape)
    field[inside] = answer
    return {kind: field[m == kind].max() for kind in (GLASS, METAL, PLASTIC) if (m == kind).any()}


if __name__ == "__main__":
    print("Light that gets through the glass, of a 120 mW beam")
    for name, thickness in (("usual, 2.90 mm", 2.90), ("thinnest the maker allows, 2.52 mm", 2.52)):
        print(f"  {name}: {passed(thickness) * 100:.4f}%, {passed(thickness) * POWER * 1e3:.3f} mW")
    print("Warmest point, K above the air in the box")
    usual = warming(POWER)
    for name, t in (("glued glass, 120 mW", usual), ("loose glass, 120 mW", warming(POWER, glue=False)),
                    ("glass missing, 120 mW", warming(POWER, glass=False))):
        glass = f"glass {t[GLASS]:.0f}, " if GLASS in t else ""
        print(f"  {name}: {glass}metal strip {t[METAL]:.0f}, plastic {t[PLASTIC]:.0f}")
    plastic = usual[PLASTIC]
    print("Warmest plastic in a 25 C room. PETG starts to soften near 70 C")
    for name, rise in (("usual", BOX_AIR[0] + plastic),
                       ("pump at full load and the worst board fault together", BOX_AIR[1] + plastic * FAULT / POWER)):
        print(f"  {name}: {25 + rise:.0f} C. It would reach 70 C in a room of {70 - rise:.0f} C")
