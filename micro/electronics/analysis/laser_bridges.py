"""List pairs of nets whose copper lies closer than a limit, for nets that matter to the laser.

Looks at all copper layers: pads, tracks, via walls and filled planes. Run with KiCad's own Python:
python3 laser_bridges.py main-board.kicad_pcb 0.35 laser_bridges.json
"""
import json
import sys

import pcbnew

board = pcbnew.LoadBoard(sys.argv[1])
limit = pcbnew.FromMM(float(sys.argv[2]))
SUPPLIES = {'GND', '+3V3', '+3.3VA', '+5V'}
SIGNALS = {'LASER_EN', 'LASER_SET', 'COVER_OK', 'COVER_MID', 'JP1_SENSE', 'LASER_IMON', 'LASER_TEMP',
           'LOOP_OUT', 'LOOP_MID', 'LOOP_OK'}
LASER = {p.GetNetname() for f in board.GetFootprints() if 'aser' in f.GetSheetname() for p in f.Pads()} - SUPPLIES
LASER |= SIGNALS | {str(n) for n in board.GetNetsByName() if str(n).startswith('/Laser driver/')}
LASER |= {str(n) for n in board.GetNetsByName() if 'LOOP' in str(n)}
layers = [l for l in board.GetEnabledLayers().CuStack()]

items = {l: [] for l in layers}                      # (net, shape, box, name)
for f in board.GetFootprints():
    for p in f.Pads():
        for l in layers:
            if p.IsOnLayer(l) and p.GetNetname():
                items[l].append((p.GetNetname(), p.GetEffectiveShape(l), p.GetBoundingBox(), f'{f.GetReference()}.{p.GetNumber()}'))
for t in board.GetTracks():
    if t.GetClass() == 'PCB_VIA':
        # the plated hole runs through every layer, with or without a ring there
        wall = pcbnew.SHAPE_CIRCLE(t.GetPosition(), t.GetDrillValue() // 2 + pcbnew.FromMM(0.02))
        for l in layers:
            items[l].append((t.GetNetname(), t.GetEffectiveShape(l) if t.FlashLayer(l) else wall, t.GetBoundingBox(), 'via'))
    else:
        items[t.GetLayer()].append((t.GetNetname(), t.GetEffectiveShape(t.GetLayer()), t.GetBoundingBox(), 'track'))

found = {}


def note(a, b, layer, names):
    found.setdefault(' + '.join(sorted((a, b))), set()).add(f'{board.GetLayerName(layer)}: {names}')


for l in layers:
    for i, a in enumerate(items[l]):
        for c in items[l][i + 1:]:
            if a[0] == c[0] or not {a[0], c[0]} & LASER:
                continue
            x, y = a[2], c[2]
            if (x.GetLeft() - limit > y.GetRight() or y.GetLeft() - limit > x.GetRight()
                    or x.GetTop() - limit > y.GetBottom() or y.GetTop() - limit > x.GetBottom()):
                continue
            if a[1].Collide(c[1], limit):
                note(a[0], c[0], l, f'{a[3]}-{c[3]}')
    for z in board.Zones():
        if z.GetIsRuleArea() or not z.IsOnLayer(l):
            continue
        fill = z.GetFilledPolysList(l)
        for a in items[l]:
            if a[0] != z.GetNetname() and {a[0], z.GetNetname()} & LASER and fill.Collide(a[1], limit):
                note(a[0], z.GetNetname(), l, f'{a[3]}-plane')

json.dump({k: sorted(v)[:6] for k, v in sorted(found.items())}, open(sys.argv[3], 'w'), indent=0)
print(sum(map(len, items.values())), 'pieces of copper,', len(found), 'close pairs')
