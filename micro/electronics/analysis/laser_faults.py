"""Break one part at a time in the laser circuit and see what the laser current does.

Reads the KiCad netlist of a board, builds a circuit from every part on the laser page, then opens and
shorts each part in turn, and bridges copper that runs close together. Needs ngspice. Run:
    kicad-cli sch export netlist -o main.net ../main-board/micro-main.kicad_sch
    V5=5.25 python3 laser_faults.py main.net laser_bridges.json          (add --pairs for two faults at once, about half an hour)
Generic part models: this shows logic and currents, not fine detail or part damage.
"""
import sys,re,subprocess,os,tempfile,itertools
from concurrent.futures import ThreadPoolExecutor
def parse(s):
    st=[[]]
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|([()])|([^\s()"]+)',s):
        if m[2]=='(': st.append([])
        elif m[2]==')': x=st.pop(); st[-1].append(x)
        else: st[-1].append(m[1] if m[1] is not None else m[3])
    return st[0][0]
def get(x,k): return next((i for i in x if isinstance(i,list) and i and i[0]==k),None)
def allk(x,k): return [i for i in x if isinstance(i,list) and i and i[0]==k]
def node(nm): return '0' if nm=='GND' else 'n_'+re.sub(r'\W','_',nm).strip('_')
HOST=('R62','R52','J14')   # the loop through the host plug, drawn on the power page
def load(path,sheet='Laser driver'):
    n=parse(open(path).read()); parts={}; dnp=set()
    for c in allk(get(n,'components'),'comp'):
        r=get(c,'ref')[1]
        if sheet in get(get(c,'sheetpath'),'names')[1] or r in HOST:
            parts[r]=[get(c,'value')[1],{}]
            if any(get(p,'name')[1]=='dnp' for p in allk(c,'property')): dnp.add(r)
    for t in allk(get(n,'nets'),'net'):
        nm=node(get(t,'name')[1])
        for q in allk(t,'node'):
            r,p=get(q,'ref')[1],get(q,'pin')[1]
            if r in parts: parts[r][1][p]=nm
    return {r:v for r,v in parts.items() if r not in dnp}
def num(v):
    m=re.match(r'([\d.]+)\s*([pnumkM]?)',v); return float(m[1])*{'':1,'p':1e-12,'n':1e-9,'u':1e-6,'m':1e-3,'k':1e3,'M':1e6}[m[2]]
LIM=33400*1.15   # U6 at the top of its data sheet range, 231 mA instead of 201 mA
MODELS="""
.model NFET NMOS(LEVEL=1 VTO=1.2 KP=0.25)
.model PFET PMOS(LEVEL=1 VTO=-0.9 KP=12 LAMBDA=0.02)
.model LD D(IS=1e-17 N=2.35 RS=1.6)
.model SCH D(IS=1e-6 N=1.05 RS=0.05)
.model BODY D(IS=1e-12 N=1 RS=0.1)
.model LEDR D(IS=1e-18 N=1.8 RS=5)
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
SENSE=['n_laser_imon','n_cover_ok','n_cover_mid','n_jp1_sense','n_loop_ok']
V5=float(os.environ.get('V5','5.5'))
SW={'J11':1,'J5':2,'J10':3,'J14':4}
def deck(parts,fault=None,sw=(1,1,1,1),jp=1,pins=None,extra='',also=None):
    """fault: (ref, kind) with kind 'open', 'short', 'openN', 'shortNM' or 'stuckhi'/'stucklo'"""
    P={r:[v,dict(p)] for r,(v,p) in parts.items()}; X=[]
    for nf,fault in enumerate(f for f in (fault,also) if f):
        r,k=fault; v,p=P.get(r,(None,{}))
        if r=='bridge':
            a,b=(node(z) for z in k.split(' + ')); X.append(f'Rflt{nf} {a} {b} 0.01')
            have={n for v_,p_ in P.values() for n in p_.values()}|{'0','n_5V','n_3V3','n_3_3VA'}
            for z in {a,b}-have: X.append(f'Vx{nf}{z} x{nf}{z} 0 {5 if any(w in z for w in ("PUMP_V","D6_K","VBUS","5V")) else 3.3}\nRx{nf}{z} x{nf}{z} {z} {1 if "PUMP_V" in z or "5V" in z else 30}')
        elif k.startswith('open') and len(k)>4: p[k[4:]]=f'fl{nf}_{r}'; X.append(f'Rflt{nf} fl{nf}_{r} 0 1e9')
        elif k=='open': 
            for q in list(p)[:1]: p[q]=f'fl{nf}_{r}'
            X.append(f'Rflt{nf} fl{nf}_{r} 0 1e9')
        elif k.startswith('short'):
            a,b=k[5:].split('-'); X.append(f'Rflt{nf} {p[a]} {p[b]} 0.01')
        elif k.startswith('stuck'):
            pin,lv=k[5:].split('='); X.append(f'Vflt{nf} fs{nf} 0 {5 if lv=="hi" else 0}\nRflt{nf} fs{nf} {p[pin]} 20')
    o=['* '+str(fault),MODELS,'V5 n_5V 0 PWL(0 0 1m 0 1.5m '+str(V5)+')','V33 n_3V3 0 3.3','V33A n_3_3VA 0 3.3','R0a n_3_3VA 0 1e6']
    pins=pins or {}
    for net,lv,rs in(('LASER_EN',3.3,30),('LASER_SET',3.3,1),('COVER_OK',None,0),('COVER_MID',None,0),('JP1_SENSE',None,0),('LOOP_OK',None,0)):
        lv=pins.get(net,lv)
        o.append(f'Vp{net} p{net} 0 PWL(0 0 3m 0 3.1m {lv})\nRp{net} p{net} n_{net} {rs or 30}' if lv is not None else f'Rp{net} n_{net} 0 1e8')
    names={n for v,p in P.values() for n in p.values()}
    for r,(v,p) in P.items():
        g=p.get
        if r=='JP1': o.append(f"R{r} {g('1')} {g('2')} {.01 if jp else 1e9}")
        elif r=='J14': o.append(f"R{r} {g('7')} {g('8')} {.1 if sw[3] else 1e10}"); o+=[f'Vh{q} h{q} 0 {v_}\nRh{q} h{q} {g(q)} {z}' for q,v_,z in (('3',3.3,30),('4',3.3,330),('5',3.3,30),('6',3.3,30),('1',V5,.2)) if q in p]
        elif r in SW: o.append(f"R{r} {g('1')} {g('2')} {.1 if sw[SW[r]-1] else 1e10}")
        elif r=='J6':
            c=g('3'); o.append(f"D{r} {g('1')} k_ld LD\nVLD k_ld {c} 0")
        elif r[0]=='R': o.append(f"R{r} {g('1')} {g('2')} {max(num(v),.001)}")
        elif r[0]=='C': o.append(f"C{r} {g('1')} {g('2')} {num(v)}")
        elif r=='D4': o.append(f"D{r} {g('2')} {g('1')} LEDR")
        elif r=='D5': o.append(f"D{r} {g('2')} {g('1')} SCH")
        elif v=='BSS138': o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} NFET\nDb{r} {g('2')} {g('3')} BODY\nCg{r} {g('1')} {g('2')} 50p")
        elif v=='AO3401A': o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} PFET\nDb{r} {g('3')} {g('2')} BODY\nCg{r} {g('1')} {g('2')} 630p\nCd{r} {g('1')} {g('3')} 80p")
        elif v.startswith('TPS22917'):
            q=g; o.append(f"Ron{r} {q('3')} 0 1e9\nBs{r} g{r} 0 V=1/(1+exp(-(V({q('3')})-0.7)*60))\nRs{r} g{r} h{r} 1k\nCs{r} h{r} 0 0.5u\nBr{r} {q('1')} {q('6')} I=V({q('1')},{q('6')})*(1e-9+V(h{r})*V(h{r})*12)\nBq{r} {q('5')} 0 I=V({q('5')})*(1-V(h{r}))/150\nRct{r} {q('4')} 0 1e9")
        elif v.startswith('TPS2553'):
            # OUT follows IN through 0.1 ohm, but the current stops at 23950/R(ILIM, kohm)^0.977 mA. Pin 5 sits near 0.8 V
            q=g; o.append(f"Ron{r} {q('3')} 0 1e8\nBs{r} g{r} 0 V=1/(1+exp(-(V({q('3')})-0.88)*60))\nRs{r} g{r} h{r} 1k\nCs{r} h{r} 0 0.5u\nVi{r} v{r} 0 0.8\nRi{r} v{r} w{r} 10\nVm{r} w{r} {q('5')} 0\nBr{r} {q('1')} {q('6')} I=V(h{r})*max(min(I(Vm{r})*{LIM},1.7),1e-6)*tanh(V({q('1')},{q('6')})*10/max(min(I(Vm{r})*{LIM},1.7),1e-6))\nRf{r} {q('4')} 0 1e9")
        elif v.startswith('TLV9062'): o.append(f"XA{r} {g('3')} {g('2')} {g('1')} {g('8')} {g('4')} OP\nXB{r} {g('5')} {g('6')} {g('7')} {g('8')} {g('4')} OP")
        elif v.startswith('INA180'): o.append(f"B{r} i{r} 0 V=min(max(20*(V({g('3')})-V({g('4')})),0),V({g('5')}))\nRo{r} i{r} {g('1')} 10")
        elif r.startswith('TP'): pass
        else: raise SystemExit(f'no model for {r} {v}')
    for i,nm in enumerate(sorted(names-{'0'})): o.append(f'Rleak{i} {nm} 0 1e11')
    return '\n'.join(o+X+[extra,'.options reltol=1e-3 abstol=1e-9 vntol=1e-5 gmin=1e-11 itl4=200 method=gear','.save i(VLD) '+' '.join(f'v({n})' for n in SENSE),'.tran 20u 300m 0 200u uic','.control','run','meas tran iend avg i(VLD) from=290m to=300m','meas tran imax max i(VLD) from=4m to=300m',*[f'meas tran s{i} avg v({n}) from=290m to=300m' for i,n in enumerate(SENSE)],'.endc','.end'])
def sim(a):
    # some broken circuits need other solver settings before they give an answer
    return first(deck(**a))
def first(c):
    for x in ((),(('method=gear','method=trap'),),(('reltol=1e-3','reltol=5e-3'),('gmin=1e-11','gmin=1e-9')),(('.tran 20u 300m 0 200u uic','.tran 5u 300m 0 20u uic'),),((' 0.01\n',' 1\n'),('gmin=1e-11','gmin=1e-10 rshunt=1e9'),('.tran 20u 300m 0 200u uic','.tran 5u 300m 0 50u uic')),((' 0.01\n',' 1\n'),('reltol=1e-3 abstol=1e-9 vntol=1e-5','reltol=1e-2 abstol=1e-7 vntol=1e-4'),('method=gear','method=trap'))):
        d=c
        for p,q in x: d=d.replace(p,q)
        r=once(d)
        if r: return r
def once(c):
    f=tempfile.NamedTemporaryFile('w',suffix='.cir',delete=False); f.write(c); f.close()
    try: t=subprocess.run(['ngspice','-b',f.name],capture_output=True,text=True,timeout=90); t=t.stdout+t.stderr
    except subprocess.TimeoutExpired: t=''
    os.unlink(f.name); e=re.search(r'iend\s*=\s*(\S+)',t); m=re.search(r'imax\s*=\s*(\S+)',t)
    v=[re.search(rf's{i}\s*=\s*(\S+)',t) for i in range(5)]
    return (float(e[1])*1e3,float(m[1])*1e3,*[float(q[1]) if q else 0 for q in v]) if e and m else None
def faults(parts):
    for r,(v,p) in sorted(parts.items(),key=lambda a:(a[0][0],int(re.sub(r'\D','',a[0]))) ):
        q=list(p)
        if r=='J14':
            for a in range(1,8): yield (r,f'short{a}-{a+1}')
            continue
        if r.startswith('TP') or r in SW or r in('J6','JP1'): continue
        if r[0] in 'RC': yield (r,'open'); yield (r,f'short{q[0]}-{q[1]}')
        elif r[0] in 'DQ':
            for a in q: yield (r,'open'+a)
            for a,b in itertools.combinations(q,2): yield (r,f'short{a}-{b}')
        elif r[0]=='U':
            for a in q: yield (r,'open'+a)
            for a,b in itertools.combinations(q,2):
                if abs(int(a)-int(b))==1: yield (r,f'short{a}-{b}')
            for a in {'TLV9062':('1','7'),'INA180A':('1',),'TPS2291':('6',),'TPS2553':('6',)}.get(v[:7],()): yield (r,f'stuck{a}=hi'); yield (r,f'stuck{a}=lo')
CABLE=[('bridge',f'{a} + {b}') for a in ('LOOP_OUT','/Power and USB/LOOP_IN','LOOP_MID','Net-(J11-Pin_2)','Net-(J10-Pin_1)','/Laser driver/LASER_ARM','/Laser driver/LASER_A') for b in ('+5V','+3V3')]
PINS=[('pin',n,v) for n in ('LASER_EN','LASER_SET','COVER_OK','COVER_MID','JP1_SENSE','LOOP_OK') for v in (0,3.3)]
STATES=[('closed, full power',dict()),('closed, jumper out',dict(jp=0)),('trap switch open',dict(sw=(0,1,1,1))),('front switch open',dict(sw=(1,0,1,1))),('rear switch open',dict(sw=(1,1,0,1))),('host loop open',dict(sw=(1,1,1,0)))]
def job(parts,f,k,also=None):
    a=dict(parts=parts,**k)
    if f and f[0]=='pin': a['pins']={f[1]:f[2]}
    elif f: a['fault']=f
    if also and also[0]=='pin': a['pins']={**a.get('pins',{}),also[1]:also[2]}
    elif also: a['also']=also
    return a
def run(jobs):
    with ThreadPoolExecutor(os.cpu_count()) as ex: return list(ex.map(sim,jobs))
name=lambda f:'nothing broken' if f is None else ' '.join(map(str,f))
show=lambda r:'no answer' if r is None else f'{r[0]:.1f} ({r[1]:.1f})'
if __name__=='__main__':
    import json
    parts=load(sys.argv[1]); br=[('bridge',b) for b in json.load(open(sys.argv[2]))] if len(sys.argv)>2 else []
    F=[None]+list(faults(parts))+br+PINS+[('pins','all high')]
    states=STATES+[('closed, LASER_EN low',dict(pins={'LASER_EN':0}))]
    J=[]
    for f in F+CABLE:
        for s,k in states:
            a=job(parts,None if f and f[0]=='pins' else f,{x:y for x,y in k.items() if x!='pins'})
            a['pins']={**k.get('pins',{}),**a.get('pins',{})}
            if f and f[0]=='pins': a['pins']={'LASER_EN':3.3,'COVER_OK':3.3,'COVER_MID':3.3,'JP1_SENSE':3.3,'LOOP_OK':3.3,**k.get('pins',{})}
            J.append(a)
    R=run(J); T={f:dict(zip([s for s,_ in states],R[i*len(states):])) for i,f in enumerate(F+CABLE)}
    base=T[None]; op=[s for s,_ in states if 'switch open' in s]; cl=['closed, full power','closed, jumper out']
    print(f'{len(F)-1} single faults ({len(br)} of them bridges between copper on the board) and {len(CABLE)} cable faults.\nLaser current in mA, final value (highest value). The processor asks for full current. U6 at the top of its range.')
    print('\nNothing broken'); [print(f'  {s}: {show(r)}') for s,r in base.items()]
    na=[(f,s) for f in T for s,r in T[f].items() if r is None]
    print('\nMore than 3 mA with a switch open:'); b=[(f,s) for f in F for s in op if T[f][s] and T[f][s][1]>3]; print('\n'.join(f'  {name(f)}, {s}: {show(T[f][s])}' for f,s in b) or '  none')
    print('\n1 to 5 mA with a switch open (below the laser\'s threshold, no beam):'); print('\n'.join(sorted({f'  {name(f)}: {max(T[f][s][1] for s in op):.1f}' for f in F for s in op if T[f][s] and 1<T[f][s][1]<=3})) or '  none')
    h='host loop open'; b=[f for f in F+CABLE if T[f][h] and T[f][h][1]>3]; print('\nMore than 3 mA with the host loop open, all three switches closed:'); print('\n'.join(f'  {name(f)}: {show(T[f][h])}' for f in b) or '  none')
    print('\nCable faults, more than 5 mA with a switch open:'); print('\n'.join(f'  {name(f)}, {s}: {show(T[f][s])}' for f in CABLE for s in op if T[f][s] and T[f][s][1]>5) or '  none')
    print('\nOver the hardware limit with everything closed, five worst:')
    for s in cl: print('  '+s+': '+'; '.join(f'{name(f)} {show(T[f][s])}' for f in sorted([f for f in F if T[f][s] and T[f][s][0]>1.1*base[s][0]],key=lambda f:-T[f][s][0])[:5]))
    print('  number over: '+', '.join(f"{s} {sum(1 for f in F if T[f][s] and T[f][s][0]>1.1*base[s][0])}" for s in cl))
    def seen(f):
        for s,_ in states:
            a,b=T[f][s],base[s]
            if a is None: return True
            if abs(a[2]-b[2])>max(.15,.07*b[2]) or any(abs(a[i]-b[i])>.5 for i in (3,4)) or (abs(a[5]-b[5])>.15 and s in cl) or abs(a[6]-b[6])>.5: return True
        return f in RES
    RES={('R18','open'),('R47','open'),('R18','short1-2'),('R47','short1-2'),('R18','short2-1'),('R47','short2-1')}
    lat=[f for f in F[1:] if not seen(f)]
    print(f'\n{len(lat)} faults change nothing that the processor or the resistor test can see:\n  '+'; '.join(map(name,lat)))
    print('\nSimulations with no answer:',len(na),na[:10])
    sys.stdout.flush()
    if '--pairs' in sys.argv:
        P=[(a,b) for a in lat for b in F[1:] if a!=b and b[0]!='pins']; st=STATES[2:5]
        R=run([job(parts,a,k,b) for a,b in P for _,k in st]); bad={}
        for i,(a,b) in enumerate(P):
            for j,(s,_) in enumerate(st):
                r=R[i*3+j]
                if r and r[1]>5: bad.setdefault(frozenset((a,b)),[]).append((s,r[1]))
        print(f'\nHidden fault plus one more: {len(R)} runs, {sum(r is None for r in R)} with no answer. Pairs over 5 mA with a switch open: {len(bad)}')
        miss=sorted({' + '.join(map(name,P[i//3])) for i,r in enumerate(R) if r is None})
        if miss: print('  no answer: '+'; '.join(miss))
        for k,v in bad.items(): print('  '+' + '.join(map(name,k))+': '+', '.join(f'{s} {c:.0f}' for s,c in v))
