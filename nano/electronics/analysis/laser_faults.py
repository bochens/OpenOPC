"""Break one part at a time in the laser circuit and see whether the laser can stay on.

Reads the KiCad netlist, builds a circuit from every part on the laser page, then opens and shorts each part,
sticks each output high and low, and joins every pair of nets that laser_bridges.py found close together on the
finished board. Adapted from ../../../electronics/analysis/laser_faults.py. Needs ngspice.
  kicad-cli sch export netlist -o nano-board.net ../nano-board.kicad_sch
  python3 laser_faults.py nano-board.net laser_bridges.json
  python3 laser_faults.py nano-board.net laser_bridges.json pairs      (every two faults together, about 10 minutes)
  python3 laser_faults.py nano-board.net laser_bridges.json R36=3.0k   (with R36 fitted: the highest current limit allowed, 33 mA)
Generic part models: this shows logic and currents, not fine detail or damage to parts.
"""
import itertools
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

LIMIT_MA = 5.0      # far below the current at which the diode starts to emit laser light, about 20 mA
MODELS = """
.model NFET NMOS(LEVEL=1 VTO=1.2 KP=0.25)
.model PFET PMOS(LEVEL=1 VTO=-0.9 KP=12 LAMBDA=0.02)
.model LD D(IS=1e-17 N=2.35 RS=5)
* The monitor photodiode in the laser can, used forwards. Low losses, so that the current comes out high rather than low.
.model MON D(IS=1e-11 N=1.05 RS=1)
.model SCH D(IS=1e-6 N=1.05 RS=0.05)
.model BODY D(IS=1e-12 N=1 RS=0.1)
.subckt OP p n o vp gn
B1 gn x I=1e-3*tanh((V(p)-V(n))*31.4)
R1 x gn 1e6
C1 x gn 500p
Bo o1 gn V=min(max(V(x,gn),0),max(V(vp,gn),0))
Ro o1 o 100
Rin p gn 1e10
Rin2 n gn 1e10
.ends
"""
SUPPLY = {'n_5V': 5.0, 'n_3V3': 3.3, 'n_3_3VA': 3.3}
SENSE = ['LASER_IMON', 'COVER_OK', 'COVER_MID', 'COVER_MID2', 'LASV_MON']
# loop: the wire in the host between pins 7 and 8. lid: both switches, which open together when the board lifts.
STATES = {'all closed': (1, 1), 'lid open': (1, 0), 'host loop open': (0, 1), 'laser off by program': (1, 1)}
# A start-up test for the firmware: lid open, enable pin let go, and the processor's own pull-up on the second switch's sense wire.
SELF_TEST = 'switch test, lid open'
ALL = {**STATES, SELF_TEST: (1, 0)}


def parse(s):
    st = [[]]
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|([()])|([^\s()"]+)', s):
        if m[2] == '(':
            st.append([])
        elif m[2] == ')':
            x = st.pop()
            st[-1].append(x)
        else:
            st[-1].append(m[1] if m[1] is not None else m[3])
    return st[0][0]


def every(x, k):
    return [i for i in x if isinstance(i, list) and i and i[0] == k]


def one(x, k):
    return next(iter(every(x, k)), None)


def node(name):
    return '0' if name == 'GND' else 'n_' + re.sub(r'\W', '_', name).strip('_')


def load(path, fitted):
    """Parts and nets of the laser page. fitted: values of parts that the schematic leaves out, such as R36."""
    n = parse(open(path).read())
    parts, empty = {}, set()
    for c in every(one(n, 'components'), 'comp'):
        if 'aser' in one(one(c, 'sheetpath'), 'names')[1]:
            r = one(c, 'ref')[1]
            parts[r] = [fitted.get(r, one(c, 'value')[1]), {}]
            if r not in fitted and any(one(p, 'name')[1] == 'dnp' for p in every(c, 'property')):
                empty.add(r)
    for t in every(one(n, 'nets'), 'net'):
        for q in every(t, 'node'):
            if one(q, 'ref')[1] in parts:
                parts[one(q, 'ref')[1]][1][one(q, 'pin')[1]] = node(one(t, 'name')[1])
    return {r: v for r, v in parts.items() if r not in empty and not r.startswith('TP')}


def number(v):
    m = re.match(r'([\d.]+)\s*([pnumkM]?)', v)
    return float(m[1]) * {'': 1, 'p': 1e-12, 'n': 1e-9, 'u': 1e-6, 'm': 1e-3, 'k': 1e3, 'M': 1e6}[m[2]]


def level(name):
    """Highest voltage that a net outside the laser page can hold."""
    return 5.0 if re.search(r'5V|VIN|FAN_P|FAN_V|V5', name) else 3.3


def deck(parts, faults, state):
    loop, lid = ALL[state]
    P = {r: [v, dict(p)] for r, (v, p) in parts.items()}
    extra, pins = [], {'LASER_EN': 3.3, 'LASER_SET': 3.3}
    for i, (kind, what) in enumerate(faults):
        if kind == 'bridge':
            a, b = (node(z) for z in what.split(' + '))
            extra.append(f'Rflt{i} {a} {b} 0.01')
            have = {n for _, p in P.values() for n in p.values()} | set(SUPPLY) | {'0', 'n_LOOP_IN', 'n_LOOP_OUT'}
            for z in {a, b} - have:      # a net from another page: let it hold the worst voltage it can
                hi = level(z)
                ohms = 10e3 if z == 'n_V5_MON' else 1 if hi == 5 else 30      # V5_MON hangs on 5 V through R3, 10k
                extra.append(f'Vx{i}{z} x{i}{z} 0 {hi}\nRx{i}{z} x{i}{z} {z} {ohms}')
        elif kind == 'pins':
            pins = {n: 3.3 for n in ('LASER_EN', 'LASER_SET', 'LASER_IMON', 'COVER_OK', 'COVER_MID', 'COVER_MID2', 'PWR_MON')}
        elif kind == 'pin':
            pins[what] = 3.3
        elif kind != 'none':
            p = P[kind][1]
            if what == 'open':
                p[list(p)[0]] = f'flt{i}'
                extra.append(f'Rflt{i} flt{i} 0 1e9')
            elif what.startswith('open'):
                p[what[4:]] = f'flt{i}'
                extra.append(f'Rflt{i} flt{i} 0 1e9')
            elif what.startswith('short'):
                a, b = what[5:].split('-')
                extra.append(f'Rflt{i} {p[a]} {p[b]} 0.01')
            elif what.startswith('stuck'):
                pin, lv = what[5:].split('=')
                extra.append(f'Vflt{i} fs{i} 0 {5 if lv == "hi" else 0}\nRflt{i} fs{i} {p[pin]} 20')
    if state == 'laser off by program':
        pins['LASER_EN'] = 0
    if state == SELF_TEST:
        pins.pop('LASER_EN', 0)
        pins['COVER_MID2'] = 3.3
    o = ['* ' + ' '.join(map(' '.join, faults)), MODELS, 'V5 n_5V 0 PWL(0 0 1m 0 1.5m 5.25)', 'V33 n_3V3 0 3.3', 'V33A n_3_3VA 0 3.3',
         f'Rloop n_LOOP_OUT n_LOOP_IN {.1 if loop else 1e10}']
    ohm = {'LASER_SET': 1, **({'COVER_MID2': 40e3} if state == SELF_TEST else {})}
    for net in ('LASER_EN', 'LASER_SET', 'PWR_MON', *SENSE):
        o.append(f'Vp{net} p{net} 0 PWL(0 0 3m 0 3.1m {pins[net]})\nRp{net} p{net} n_{net} {ohm.get(net, 30)}'
                 if net in pins else f'Rp{net} n_{net} 0 1e8')
    for r, (v, p) in P.items():
        g = p.get
        if r.startswith('SW'):
            # pins 1 and 2 are joined inside the switch, and so are 3 and 4
            o.append(f"Ra{r} {g('1')} {g('2')} .1\nRb{r} {g('3')} {g('4')} .1\nR{r} {g('2')} {g('3')} {.1 if lid else 1e10}")
        elif r.startswith('J'):
            # pad 1 monitor anode, pad 2 case (laser anode and monitor cathode), pad 3 laser cathode
            o.append(f"D{r} {g('2')} k_ld LD\nVLD k_ld {g('3')} 0\nDm{r} {g('1')} {g('2')} MON")
        elif r[0] == 'R':
            o.append(f"R{r} {g('1')} {g('2')} {max(number(v), .001)}")
        elif r[0] == 'C':
            o.append(f"C{r} {g('1')} {g('2')} {number(v)}")
        elif r[0] == 'D':
            o.append(f"D{r} {g('2')} {g('1')} SCH")
        elif v == 'BSS138':
            o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} NFET\nDb{r} {g('2')} {g('3')} BODY\nCg{r} {g('1')} {g('2')} 50p")
        elif v == 'AO3401A':
            o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} PFET\nDb{r} {g('3')} {g('2')} BODY\n"
                     f"Cg{r} {g('1')} {g('2')} 630p\nCd{r} {g('1')} {g('3')} 80p")
        elif v.startswith('TPS22917'):
            o.append(f"Ron{r} {g('3')} 0 1e9\nBs{r} g{r} 0 V=1/(1+exp(-(V({g('3')})-0.7)*60))\nRs{r} g{r} h{r} 1k\n"
                     f"Cs{r} h{r} 0 0.5u\nBr{r} {g('1')} {g('6')} I=V({g('1')},{g('6')})*(1e-9+V(h{r})*V(h{r})*12)\n"
                     f"Bq{r} {g('5')} 0 I=V({g('5')})*(1-V(h{r}))/150\nRct{r} {g('4')} 0 1e9")
        elif v.startswith('TLV9062'):
            o.append(f"XA{r} {g('3')} {g('2')} {g('1')} {g('8')} {g('4')} OP\nXB{r} {g('5')} {g('6')} {g('7')} {g('8')} {g('4')} OP")
        elif v.startswith('INA180'):
            o.append(f"B{r} i{r} 0 V=min(max(20*(V({g('3')})-V({g('4')})),0),max(V({g('5')}),0))\nRo{r} i{r} {g('1')} 10")
        else:
            raise SystemExit(f'no model for {r} {v}')
    names = {n for _, p in P.values() for n in p.values()} | {'n_LOOP_IN', 'n_LOOP_OUT'}
    o += [f'Rleak{i} {nm} 0 1e11' for i, nm in enumerate(sorted(names - {'0'}))]
    o += extra + ['.options reltol=1e-3 abstol=1e-9 vntol=1e-5 gmin=1e-11 itl4=200 method=gear', '.save i(VLD) v(n_COVER_OK) v(n_COVER_MID) v(n_COVER_MID2) v(n_LASER_IMON) v(n_LASV_MON)', '.tran 50u 250m 0 500u uic',
                  '.control', 'run', 'meas tran iend avg i(VLD) from=240m to=250m', 'meas tran imax max i(VLD) from=4m to=250m',
                  *(f'meas tran v{i} avg v(n_{n}) from=240m to=250m' for i, n in enumerate(SENSE)), '.endc', '.end']
    return '\n'.join(o)


def current(job):
    """Final and highest laser current in mA, then the voltages the processor sees. None if the simulator gave no answer."""
    with tempfile.NamedTemporaryFile('w', suffix='.cir', delete=False) as f:
        f.write(deck(*job))
    try:
        t = subprocess.run(['ngspice', '-b', f.name], capture_output=True, text=True, timeout=60)
        t = t.stdout + t.stderr
    except subprocess.TimeoutExpired:
        t = ''
    os.unlink(f.name)
    got = [re.search(rf'{k}\s*=\s*(\S+)', t) for k in ('iend', 'imax', *(f'v{i}' for i in range(len(SENSE))))]
    return tuple(float(g[1]) * (1e3 if i < 2 else 1) for i, g in enumerate(got)) if all(got) else None


def faults(parts):
    for r, (v, p) in sorted(parts.items(), key=lambda a: (a[0][0], int(re.sub(r'\D', '', a[0])))):
        q = sorted(p)
        if r[0] == 'J':
            continue
        if r.startswith('SW'):
            yield r, 'open2'
            yield r, 'open3'
            yield r, 'short2-3'
        elif r[0] in 'RC':
            yield r, 'open'
            yield r, 'short1-2'
        elif r[0] in 'DQ':
            yield from ((r, 'open' + a) for a in q)
            yield from ((r, f'short{a}-{b}') for a, b in itertools.combinations(q, 2))
        elif r[0] == 'U':
            yield from ((r, 'open' + a) for a in q)
            yield from ((r, f'short{a}-{b}') for a, b in itertools.combinations(q, 2) if int(b) - int(a) == 1)
            for a in {'TLV9': ('1', '7'), 'INA1': ('1',), 'TPS2': ('6',)}[v[:4]]:
                yield r, f'stuck{a}=hi'
                yield r, f'stuck{a}=lo'


def main():
    fitted = dict(a.split('=') for a in sys.argv[3:] if '=' in a)
    parts = load(sys.argv[1], fitted)
    bridges = [('bridge', b) for b in json.load(open(sys.argv[2]))] if len(sys.argv) > 2 else []
    pins = [('pin', n) for n in ('COVER_OK', 'COVER_MID', 'COVER_MID2', 'LASER_IMON', 'PWR_MON')] + [('pins', 'all high')]
    todo = [('none', '')] + list(faults(parts)) + bridges + pins
    jobs = [(parts, (f,), s) for f in todo for s in ALL]
    with ThreadPoolExecutor(int(os.environ.get('JOBS', os.cpu_count()))) as ex:
        got = list(ex.map(current, jobs))
    table = {f: dict(zip(ALL, got[i * len(ALL):])) for i, f in enumerate(todo)}
    show = lambda r: 'no answer' if r is None else f'{r[0]:.2f} ({r[1]:.2f})'
    print(f'{len(parts)} parts, {len(todo) - 1} single faults, {len(bridges)} of them solder bridges or flaws between copper closer than 0.35 mm.' + ''.join(f' {k} is {v}.' for k, v in fitted.items()))
    print('Laser current in mA: final value (highest value). The diode emits laser light above about 20 mA.\n')
    print('Nothing broken: ' + ', '.join(f'{s} {show(r)}' for s, r in table[('none', '')].items() if s in STATES))
    bad = 0
    for s in ('lid open', 'host loop open'):
        worst = sorted((f for f in todo if table[f][s]), key=lambda f: -table[f][s][1])
        over = [f for f in worst if table[f][s][1] > LIMIT_MA]
        bad += len(over)
        print(f'\n{s}: {len(over)} faults give more than {LIMIT_MA:g} mA. The five highest:')
        print('\n'.join(f'  {" ".join(f)}: {show(table[f][s])}' for f in (over or worst[:5])))
    s = 'laser off by program'
    over = [f for f in todo if table[f][s] and table[f][s][1] > LIMIT_MA]
    print(f'\nLaser off by program, all closed: {len(over)} faults give more than {LIMIT_MA:g} mA (the lid and the loop still stop these):')
    print('\n'.join(f'  {" ".join(f)}: {show(table[f][s])}' for f in over) or '  none')
    worst = sorted((f for f in todo if table[f]['all closed']), key=lambda f: -table[f]['all closed'][1])[:8]
    print('\nAll closed, laser wanted. The eight highest currents:')
    print('\n'.join(f'  {" ".join(f)}: {show(table[f]["all closed"])}' for f in worst))
    print('\nSimulations with no answer:', sum(r is None for r in got))
    print('RESULT:', 'pass' if not bad and None not in got else 'FAIL')
    if 'pairs' in sys.argv:
        pairs(parts, todo[1:], table)


def pairs(parts, singles, table):
    """Two faults at once. A pair matters if the first fault can sit there unseen until the second one comes."""
    good = table[('none', '')]

    def unseen(f):
        """True if laser current and every voltage that the processor reads stay as they should, in every state and in the start-up test."""
        for s in ALL:
            a, b = table[f][s], good[s]
            if a is None or abs(a[0] - b[0]) > 0.1 * max(b[0], 5) or any(abs(x - y) > 0.2 for x, y in zip(a[2:], b[2:])):
                return False
        return True

    hidden = [f for f in singles if unseen(f)]
    todo = [(f, g) for f, g in itertools.combinations(singles, 2)]
    jobs = [(parts, p, s) for p in todo for s in ('lid open', 'host loop open')]
    with ThreadPoolExecutor(int(os.environ.get('JOBS', os.cpu_count()))) as ex:
        got = list(ex.map(current, jobs, chunksize=1))
    bad = [(p, s, r) for (_, p, s), r in zip(jobs, got) if r and r[1] > LIMIT_MA]
    late = [(p, s, r) for p, s, r in bad if any(f in hidden for f in p)]
    print(f'\nTwo faults at once: {len(todo)} pairs, {sum(r is None for r in got)} simulations with no answer.')
    print(f'{len({p for p, _, _ in bad})} pairs leave more than {LIMIT_MA:g} mA with the lid or the host loop open.')
    print(f'{len(hidden)} of the {len(singles)} single faults change nothing that the processor can see, even in its start-up test.')
    print(f'{len({p for p, _, _ in late})} of the bad pairs contain such an unseen fault, so they could build up one after the other:')
    seen = {}
    for p, s, r in late:
        seen.setdefault(' + '.join(sorted(' '.join(f) for f in p)), []).append(f'{s} {r[0]:.0f} mA')
    print('\n'.join(f'  {k}: {", ".join(v)}' for k, v in sorted(seen.items())) or '  none')


if __name__ == '__main__':
    main()
