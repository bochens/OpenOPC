"""Steady temperature of a 4 or 6-layer board in still air, from its real copper.

Usage: board_heat.py copper.json powers.json out_prefix
copper.json comes from board_copper.py. powers.json: {"air": 47, "cases": {"name": {"U2": [watts, K_per_W, limit_C, "pad"]}}}
K_per_W is chip to board, or chip to the metal pad under the part when the pad's number is given.
Every 0.5 mm cell of each copper layer is one node. Heat leaves both faces through a fixed film coefficient.
"""
import json, sys
import numpy as np, scipy.sparse as sp
from scipy.sparse.linalg import splu

K_CU, K_FR4, K_FR4_Z = 385.0, 0.8, 0.3               # W/m/K
STACK = {4: ([35e-6, 15e-6, 15e-6, 35e-6], [0.21e-3, 1.065e-3, 0.21e-3]),       # copper and gaps in m, common 1.6 mm stacks
         6: ([35e-6, 15e-6, 15e-6, 15e-6, 15e-6, 35e-6], [0.1e-3, 0.55e-3, 0.11e-3, 0.55e-3, 0.1e-3])}
PLATE = 18e-6                                         # m of copper in a via wall

def solve(c, sources, air, film, strip=None):
    """sources: list of (layer, cells, watts). Returns temperature [layer, y, x]."""
    nx, ny, d = c['nx'], c['ny'], c['cell'] * 1e-3
    nl = len(c['layers']); T_CU, T_GAP = STACK[nl]; cu = np.array(c['layers']).reshape(nl, ny, nx)
    ends = [0] + T_GAP + [0]; share = [(ends[l] + ends[l + 1]) / 2 for l in range(nl)]
    n = nl * nx * ny; idx = np.arange(n).reshape(nl, ny, nx); r, q, g = [], [], []
    def link(a, b, v): r.append(a.ravel()); q.append(b.ravel()); g.append(np.broadcast_to(v, a.shape).ravel())
    for l in range(nl):
        s = K_CU * T_CU[l] * cu[l] + K_FR4 * share[l]
        link(idx[l, :, :-1], idx[l, :, 1:], 2 / (1 / s[:, :-1] + 1 / s[:, 1:]))
        link(idx[l, :-1], idx[l, 1:], 2 / (1 / s[:-1] + 1 / s[1:]))
    via = np.zeros((ny, nx))
    for x, y, dr in c['vias'] + c['holes']:
        via[min(ny - 1, int(y / c['cell'])), min(nx - 1, int(x / c['cell']))] += np.pi * dr * 1e-3 * PLATE * K_CU
    for l in range(nl - 1): link(idx[l], idx[l + 1], K_FR4_Z * d * d / T_GAP[l] + via / T_GAP[l])
    r, q, g = map(np.concatenate, (r, q, g)); G = sp.coo_matrix((-np.r_[g, g], (np.r_[r, q], np.r_[q, r])), (n, n)).tocsr()
    face = np.zeros(n); face[idx[0]] = film * d * d; face[idx[-1]] = film * d * d
    if strip:                                         # bare copper strip on the back, pressed on metal through a heat pad
        x0, y0, x1, y1, h = strip; q0 = lambda v: int(v / c['cell'])
        face[idx[-1][q0(y0):q0(y1), q0(x0):q0(x1)]] += h * d * d
    G = G + sp.diags(-np.asarray(G.sum(1)).ravel() + face); P = np.zeros(n)
    for l, cells, w in sources:
        for j, i in cells: P[idx[l, j, i]] += w / len(cells)
    T = splu(G.tocsc()).solve(P); assert abs((T * face).sum() - P.sum()) < 1e-6 * max(P.sum(), 1e-9)
    return T.reshape(nl, ny, nx) + air

def pad_cells(c, pads):
    out = set()
    for _, x, y, w, h, _, a in pads:
        if round(a / 90) % 2: w, h = h, w
        for j in range(int((y - h / 2) / c['cell']), int((y + h / 2) / c['cell']) + 1):
            for i in range(int((x - w / 2) / c['cell']), int((x + w / 2) / c['cell']) + 1):
                if 0 <= j < c['ny'] and 0 <= i < c['nx']: out.add((j, i))
    return sorted(out)

def main():
    c, p = json.load(open(sys.argv[1])), json.load(open(sys.argv[2])); res = {}
    for film in p.get('film', [8]):
        for name, parts in p['cases'].items():
            src = [(len(c['layers']) - 1 if c['pads'][r][0][5] else 0, pad_cells(c, [q for q in c['pads'][r] if len(v) < 4 or q[0] == v[3]]), v[0]) for r, v in parts.items()]
            T = solve(c, src, p['air'], film, p.get('strip')); total = sum(v[0] for v in parts.values()); rows = []
            for (l, cells, w), (r, v) in zip(src, parts.items()):
                tb = np.mean([T[l][j, i] for j, i in cells]); rows.append([r, w, round(tb, 1), round(tb + w * v[1], 1), v[2]])
            print(f'{name}, film {film} W/m2/K, {total:.2f} W, air {p["air"]} C: board average {T.mean():.1f}, hottest {T.max():.1f} C')
            for r, w, tb, tj, lim in rows: print(f'  {r:4s} {w:.2f} W  board {tb:5.1f}  chip {tj:5.1f}  limit {lim}  {"ok" if tj < lim else "TOO HOT"}')
            res[f'{name}|{film}'] = {'rows': rows, 'mean': float(T.mean()), 'max': float(T.max())}
            np.save(f'{sys.argv[3]}_{len(res)}.npy', T[0])
    json.dump(res, open(sys.argv[3] + '.json', 'w'), indent=1)
if __name__ == '__main__': main()
