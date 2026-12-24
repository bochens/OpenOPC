"""Break one part at a time in the laser circuit and see what the laser current does.

Reads the KiCad netlist of a board, builds a circuit from every part on the laser page, then opens and
shorts each part in turn. Run: python3 laser_faults.py green main-board.net bridges.json   (needs ngspice)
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
def load(path,sheets=None):
    sheets=sheets or ('Laser cut-off chain','Laser driver, '+COLOUR)
    n=parse(open(path).read()); parts={}; dnp=set()
    for c in allk(get(n,'components'),'comp'):
        if any(k in get(get(c,'sheetpath'),'names')[1] for k in sheets) and get(c,'ref')[1] not in ('J7','U9','R58','R59','R60','R61','R62','C51','C52','C53'):
            r=get(c,'ref')[1]; parts[r]=[get(c,'value')[1],{}]
            if any(get(p,'name')[1]=='dnp' for p in allk(c,'property')): dnp.add(r)
    for t in allk(get(n,'nets'),'net'):
        nm=node(get(t,'name')[1])
        for q in allk(t,'node'):
            r,p=get(q,'ref')[1],get(q,'pin')[1]
            if r in parts: parts[r][1][p]=nm
    return {r:v for r,v in parts.items() if r not in dnp}
def num(v):
    m=re.match(r'([\d.]+)\s*([pnumkM]?)',v); return float(m[1])*{'':1,'p':1e-12,'n':1e-9,'u':1e-6,'m':1e-3,'k':1e3,'M':1e6}[m[2]]
COLOUR=sys.argv.pop(1) if len(sys.argv)>1 and sys.argv[1] in ('green','red','violet') else 'green'
CO,NUM,RAIL,VLASER={'green':('G',7,'+9V',3.37),'red':('R',8,'+6V',.2),'violet':('V',9,'+9V',2.8)}[COLOUR]   # last number: volts on top of the diode model
LIM=9840*1.06   # the electronic fuse at the top of its data sheet range
MODELS="""
.model NFET NMOS(LEVEL=1 VTO=1.2 KP=0.25)
.model PFET PMOS(LEVEL=1 VTO=-0.9 KP=12 LAMBDA=0.02)
.model LD D(IS=1e-17 N=2.35 RS=1.6)
.model PNDT PMOS(LEVEL=1 VTO=-3 KP=1.5 LAMBDA=0.02)
.model LEDX D(IS=1e-12)
.model D4148 D(IS=2.5e-9 N=1.8 RS=0.6)
.model SCH D(IS=1e-6 N=1.05 RS=0.05)
.model BODY D(IS=1e-12 N=1 RS=0.1)
.model LEDR D(IS=1e-18 N=1.8 RS=5)
.model P84 PMOS(LEVEL=1 VTO=-1.6 KP=0.08 LAMBDA=0.02)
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
SENSE=[f'n_{CO}_IMON','n_COVER_OK','n_COVER_MID',f'n_{CO}_FLT',f'n_{CO}_VMON','n_CLAMP_MON']   # what the processor can read
SW={'J3':1,'J4':2,'J5':3,'J6':4}
LAMPR=1e9 if os.environ.get('NOLAMP') else 100; LEDA=float(os.environ.get('LEDA',0))   # lamps unplugged; warning lamp asked for by the processor
SUP=float(os.environ.get('SUPPLY',12)); NINE=float(os.environ.get('NINE',9.13))   # volts at the plug (11 to 17), and what the 9 V supply gives
RAILS={'n_12V':SUP,'n_9V':NINE,'n_6V':6.17,'n_5VA':5,'n_5VD':5,'n_3V3':3.3,'n_3_3VA':3.3}
def volts(z):
    """what a net of another page can bring to a bridge, at worst"""
    if z in RAILS: return RAILS[z]
    if z in ('n_VIN12','n_LAMP_P') or re.match(r'n_B\d',z): return SUP
    if z in ('n_PUMP_V','n_PUMP_OUT'): return 11
    if re.match(r'n_[GRV]_(LAS|VF|SRC|A|MIR|BO|BG|FBN)$',z): return NINE
    if re.match(r'n_HV_(SW|N1|N2|RAW|OUT|F1|D1|D2)$',z): return 184
    if re.match(r'n_(CH\d|VOCM|AD\d_R|VSYS)',z): return 5
    return 3.3
def ohms(z):
    """what stands behind that voltage: a supply, a processor pin, or the 10 kohm pull-up of another colour's fault line"""
    return 1e4 if re.match(r'n_[GRV]_FLT$',z) else 1 if volts(z)>4 else 30
def deck(parts,fault=None,sw=(1,1,1,1),jp=1,pins=None,extra='',also=None):
    """fault: (ref, kind) with kind 'open', 'short', 'openN', 'shortNM' or 'stuckhi'/'stucklo'"""
    P={r:[v,dict(p)] for r,(v,p) in parts.items()}; X=[]
    for nf,fault in enumerate(f for f in (fault,also) if f):
        r,k=fault; v,p=P.get(r,(None,{}))
        if r=='bridge':
            a,b=(node(z) for z in k.split(' + ')); X.append(f'Rflt{nf} {a} {b} 0.01')
            have={n for v_,p_ in P.values() for n in p_.values()}|{'0'}|set(RAILS)
            for z in {a,b}-have: X.append(f'Vx{nf}{z} x{nf}{z} 0 {volts(z)}\nRx{nf}{z} x{nf}{z} {z} {ohms(z)}')
        elif k.startswith('open') and len(k)>4: p[k[4:]]=f'fl{nf}_{r}'; X.append(f'Rflt{nf} fl{nf}_{r} 0 1e9')
        elif k=='open': 
            for q in list(p)[:1]: p[q]=f'fl{nf}_{r}'
            X.append(f'Rflt{nf} fl{nf}_{r} 0 1e9')
        elif k.startswith('short'):
            a,b=k[5:].split('-'); X.append(f'Rflt{nf} {p[a]} {p[b]} 0.01')
        elif k.startswith('stuck'):
            pin,lv=k[5:].split('='); X.append(f'Vflt{nf} fs{nf} 0 {RAILS["n_"+RAIL[1:]] if lv=="hi" else 0}\nRflt{nf} fs{nf} {p[pin]} 20')
    o=['* '+str(fault),MODELS,*[f'V{k} {k} 0 '+(str(v) if v<4 else f'PWL(0 0 1m 0 1.5m {v})')+f'\nR0{k} {k} 0 1e6' for k,v in RAILS.items()],'Vpu pu 0 4.9','Ipu 0 n_LASER_ARM 20u','Dpu n_LASER_ARM pu LEDX']
    pins=pins or {}
    for net,lv,rs in(('LASER_EN',3.3,30),(CO+'_SET',3.3,1),('COVER_OK',None,0),('COVER_MID',None,0),(CO+'_VMON',None,0),('CLAMP_MON',None,0),('LED_A',LEDA,30)):
        lv=pins.get(net,lv)
        o.append(f'Vp{net} p{net} 0 PWL(0 0 3m 0 3.1m {lv})\nRp{net} p{net} n_{net} {rs or 30}' if lv is not None else f'Rp{net} n_{net} 0 1e8')
    names={n for v,p in P.values() for n in p.values()}
    for r,(v,p) in P.items():
        g=p.get
        if r==f'JP{NUM}': o.append(f"R{r} {g('1')} {g('2')} {.01 if jp else 1e9}")
        elif r in SW: o.append(f"R{r} {g('1')} {g('2')} {.1 if sw[SW[r]-1] else 1e10}")
        elif r==f'J{NUM}1':
            c=g({'green':'3','red':'2','violet':'3'}[COLOUR]); o.append(f"D{r} {g('1')} k_ld LD\nVLD k_ld {c} {VLASER}")
        elif r[0]=='R': o.append(f"R{r} {g('1')} {g('2')} {max(num(v),.001)}")
        elif r[0]=='C': o.append(f"C{r} {g('1')} {g('2')} {num(v)}")
        elif v.startswith('red, laser'): o.append(f"D{r} {g('2')} {g('1')} LEDR")
        elif v=='BSS84': o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} P84\nDb{r} {g('3')} {g('2')} BODY\nCg{r} {g('1')} {g('2')} 50p")
        elif v in('SS14','BAT54WS'): o.append(f"D{r} {g('2')} {g('1')} SCH")
        elif v=='1N4148W': o.append(f"D{r} {g('2')} {g('1')} D4148")
        elif v=='BSS138': o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} NFET\nDb{r} {g('2')} {g('3')} BODY\nCg{r} {g('1')} {g('2')} 50p")
        elif v=='NDT2955': o.append(f"M{r} {g('2')} {g('1')} {g('3')} {g('3')} PNDT\nDb{r} {g('2')} {g('3')} BODY\nCg{r} {g('1')} {g('3')} 500p\nCd{r} {g('1')} {g('2')} 90p")
        elif v=='TPS16417':
            # OUT follows IN through 0.15 ohm. Two current limits: 9840/R(ILIM) and 16470/R(IOCP). Pin 9 shorted or open turns it off.
            # The enable pin pulls itself up with 10 uA to 4.9 V, so a broken pin 5 turns the fuse ON
            q=g; il=f"(max(I(Vm{r}),0)*{LIM}/0.8)"; ip=f"(max(I(Vn{r}),0)*16470/0.8)"; lim=f"(max(min({il},{ip}),1e-6)*(({ip}<3)?1:0))"
            o.append(f"Ie{r} 0 {q('5')} 10u\nDe{r} {q('5')} pu LEDX\nBs{r} g{r} 0 V=1/(1+exp(-(V({q('5')})-0.6)*60))*((V({q('2')})>3)?1:0)*((V({q('3')})<1.45)?1:0)\nRs{r} g{r} h{r} 1k\nCs{r} h{r} 0 0.5u\nVi{r} v{r} 0 0.8\nRi{r} v{r} w{r} 10\nVm{r} w{r} {q('8')} 0\nRj{r} v{r} u{r} 10\nVn{r} u{r} {q('9')} 0\nBr{r} {q('1')} {q('10')} I=V(h{r})*{lim}*tanh(V({q('1')},{q('10')})*7/({lim}+1e-6))\nRf{r} {q('4')} 0 1e9\nRq{r} {q('2')} 0 20k\nRo{r} {q('3')} 0 1e8\nRk{r} {q('7')} 0 1e8")
        elif v.startswith('TLV9152'): o.append(f"XA{r} {g('3')} {g('2')} {g('1')} {g('8')} {g('4')} OP\nXB{r} {g('5')} {g('6')} {g('7')} {g('8')} {g('4')} OP")
        elif v=='INA168': o.append(f"B{r} {g('5')} {g('1')} I=min(max(2e-4*(V({g('3')})-V({g('4')})),0),2e-3)*tanh(max(V({g('5')})-V({g('1')})-0.8,0)*5)\nRo{r} {g('3')} {g('4')} 10k")
        elif r=='J8': o.append(f"Rl1 {g('1')} l1 {LAMPR}\nDl1 l1 {g('2')} LEDR\nRl2 {g('1')} l2 {LAMPR}\nDl2 l2 {g('2')} LEDR\nRl3 {g('3')} l3 {1e9 if LAMPR>1e3 else .1}\nDlb l3 {g('2')} LEDR")   # two amber laser lamps with 100 ohm each, and the power lamp
        elif r.startswith('TP'): pass
        else: raise SystemExit(f'no model for {r} {v}')
    for i,nm in enumerate(sorted(names-{'0'})): o.append(f'Rleak{i} {nm} 0 1e11')
    o.append('Rz1 n_LAMP 0 1e6')   # leakage of the lamps; without it the solver crawls when they are dark
    return '\n'.join(o+X+[extra,'.options reltol=1e-3 abstol=1e-9 vntol=1e-5 gmin=1e-11 itl4=200 method=gear','.save i(VLD) '+' '.join(f'v({n})' for n in SENSE),'.tran 20u 300m 0 200u uic','.control','run','meas tran iend avg i(VLD) from=290m to=300m','meas tran imax max i(VLD) from=4m to=300m',*[f'meas tran s{i} avg v({n}) from=290m to=300m' for i,n in enumerate(SENSE)],'.endc','.end'])
def sim(a):
    # some broken circuits need other solver settings before they give an answer
    return first(deck(**a))
def first(c):
    for x in ((),(('method=gear','method=trap'),),(('itl4=200','itl4=200 cshunt=1e-12'),),(('reltol=1e-3','reltol=5e-3'),('gmin=1e-11','gmin=1e-9')),(('.tran 20u 300m 0 200u uic','.tran 5u 300m 0 20u uic'),),((' 0.01\n',' 1\n'),('gmin=1e-11','gmin=1e-10 rshunt=1e9'),('.tran 20u 300m 0 200u uic','.tran 5u 300m 0 50u uic')),((' 0.01\n',' 1\n'),('reltol=1e-3 abstol=1e-9 vntol=1e-5','reltol=1e-2 abstol=1e-7 vntol=1e-4'),('method=gear','method=trap'))):
        d=c
        for p,q in x: d=d.replace(p,q)
        r=once(d)
        if r: return r
def once(c,limit=90):
    f=tempfile.NamedTemporaryFile('w',suffix='.cir',delete=False); f.write(c); f.close()
    try: t=subprocess.run(['ngspice','-b',f.name],capture_output=True,text=True,timeout=limit); t=t.stdout+t.stderr
    except subprocess.TimeoutExpired: t=''
    os.unlink(f.name); e=re.search(r'iend\s*=\s*(\S+)',t); m=re.search(r'imax\s*=\s*(\S+)',t)
    v=[re.search(rf's{i}\s*=\s*(\S+)',t) for i in range(len(SENSE))]
    if 'aborted' in t or 'too small' in t: return None   # stopped early: the averages would read 0 mA
    return (float(e[1])*1e3,float(m[1])*1e3,*[float(q[1]) if q else 0 for q in v]) if e and m else None
def faults(parts):
    for r,(v,p) in sorted(parts.items(),key=lambda a:(a[0][0],int(re.sub(r'\D','',a[0]))) ):
        q=list(p)
        if r.startswith('TP') or r in SW or r in(f'J{NUM}1',f'JP{NUM}'): continue
        if r[0] in 'RC': yield (r,'open'); yield (r,f'short{q[0]}-{q[1]}')
        elif r[0] in 'DQ':
            for a in q: yield (r,'open'+a)
            for a,b in itertools.combinations(q,2): yield (r,f'short{a}-{b}')
        elif r[0]=='U':
            for a in q: yield (r,'open'+a)
            for a,b in itertools.combinations(q,2):
                if abs(int(a)-int(b))==1 and '11' not in (a,b): yield (r,f'short{a}-{b}')
            for a in {'TLV9152':('1','7'),'INA168':('1',),'TPS1641':('10',)}.get(v[:7],()): yield (r,f'stuck{a}=hi'); yield (r,f'stuck{a}=lo')
CABLE=[('bridge',f'{a} + {b}') for a in ('CHAIN_1','CHAIN_2','CHAIN_3','CHAIN_4','LASER_ARM',CO+'_A') for b in ('+9V','+5VD','+3V3')]
PINS=[('pin',n,v) for n in ('LASER_EN',CO+'_SET','COVER_OK','COVER_MID',CO+'_VMON','CLAMP_MON','LED_A') for v in (0,3.3)]
STATES=[('closed, full power',dict()),('closed, jumper out',dict(jp=0))]+[(f'switch {i+1} open',dict(sw=tuple(int(j!=i) for j in range(4)))) for i in range(4)]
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
    parts=load(sys.argv[1]); br=[]
    if len(sys.argv)>2 and sys.argv[2].endswith('.json'):
        # only bridges that touch this colour's circuit; a bridge between two other pages is not simulated
        own={n for r,(v,p) in parts.items() for n in p.values()}-set(RAILS)-{'0'}
        br=[('bridge',b) for b in json.load(open(sys.argv[2])) if {node(z) for z in b.split(' + ')}&own]
    F=[None]+list(faults(parts))+br+PINS+[('pins','all high')]
    states=STATES+[('closed, LASER_EN low',dict(pins={'LASER_EN':0}))]
    J=[]
    for f in F+CABLE:
        for s,k in states:
            a=job(parts,None if f and f[0]=='pins' else f,{x:y for x,y in k.items() if x!='pins'})
            a['pins']={**k.get('pins',{}),**a.get('pins',{})}
            if f and f[0]=='pins': a['pins']={'LASER_EN':3.3,'COVER_OK':3.3,'COVER_MID':3.3,**k.get('pins',{})}
            J.append(a)
    R=run(J); T={f:dict(zip([s for s,_ in states],R[i*len(states):])) for i,f in enumerate(F+CABLE)}
    base=T[None]; op=[s for s,_ in states if 'open' in s]; cl=['closed, full power','closed, jumper out']
    print(f'{len(F)-1} single faults ({len(br)} of them bridges between copper on the board) and {len(CABLE)} cable faults.\nLaser current in mA, final value (highest value). The processor asks for full current. The electronic fuse is at the top of its range.')
    print('\nNothing broken'); [print(f'  {s}: {show(r)}') for s,r in base.items()]
    na=[(f,s) for f in T for s,r in T[f].items() if r is None]
    print('\nMore than 5 mA with a switch open:'); b=[(f,s) for f in F for s in op if T[f][s] and T[f][s][1]>5]; print('\n'.join(f'  {name(f)}, {s}: {show(T[f][s])}' for f,s in b) or '  none')
    print('\n1 to 5 mA with a switch open (below the laser\'s threshold, no beam):'); print('\n'.join(sorted({f'  {name(f)}: {max(T[f][s][1] for s in op):.1f}' for f in F for s in op if T[f][s] and 1<T[f][s][1]<=5})) or '  none')
    print('\nCable faults, more than 5 mA with a switch open:'); print('\n'.join(f'  {name(f)}, {s}: {show(T[f][s])}' for f in CABLE for s in op if T[f][s] and T[f][s][1]>5) or '  none')
    print('\nOver the hardware limit with everything closed, five worst:')
    for s in cl: print('  '+s+': '+'; '.join(f'{name(f)} {show(T[f][s])}' for f in sorted([f for f in F if T[f][s] and T[f][s][0]>1.1*base[s][0]],key=lambda f:-T[f][s][0])[:5]))
    print('  number over: '+', '.join(f"{s} {sum(1 for f in F if T[f][s] and T[f][s][0]>1.1*base[s][0])}" for s in cl))
    def seen(f):
        for s,_ in states:
            a,b=T[f][s],base[s]
            if a is None: return True
            if abs(a[2]-b[2])>max(.15,.07*b[2]) or any(abs(a[i]-b[i])>.5 for i in (3,4,7)) or (abs(a[5]-b[5])>.5 and s in cl) or abs(a[6]-b[6])>.3: return True
        return f in RES
    RES={(r,k) for r in ('R53','R54') for k in ('open','short1-2','short2-1')}
    lat=[f for f in F[1:] if not seen(f)]
    print(f'\n{len(lat)} faults change nothing that the processor or the resistor test can see:\n  '+'; '.join(map(name,lat)))
    print('\nSimulations with no answer:',len(na),na[:10])
    if '--pairs' in sys.argv:
        P=[(a,b) for a in lat for b in F[1:] if a!=b and b[0]!='pins']; st=STATES[2:]
        R=run([job(parts,a,k,b) for a,b in P for _,k in st]); bad={}
        for i,(a,b) in enumerate(P):
            for j,(s,_) in enumerate(st):
                r=R[i*len(st)+j]
                if r and r[1]>5: bad.setdefault(frozenset((a,b)),[]).append((s,r[1]))
        print(f'\nHidden fault plus one more: {len(R)} runs, {sum(r is None for r in R)} with no answer. Pairs over 5 mA with a switch open: {len(bad)}')
        miss=sorted({' + '.join(map(name,P[i//len(st)])) for i,r in enumerate(R) if r is None})
        if miss: print('  no answer: '+'; '.join(miss))
        for k,v in bad.items(): print('  '+' + '.join(map(name,k))+': '+', '.join(f'{s} {c:.0f}' for s,c in v))
