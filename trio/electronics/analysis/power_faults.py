"""Break one part at a time on the power board and see what its outputs do.

Reads the KiCad netlist, builds a circuit from every part, then opens or shorts each part, each pair of neighbouring
chip pins and each pair of nets whose copper runs closer than 0.35 mm. Run: python3 power_faults.py power-board.net bridges.json
Simple models: the charger U1 is a supply that feeds SYS, the converters are averaged. This shows logic and voltages,
not part damage, charging of the pack or ripple. A fuse opens after 50 ms at three times its rating.
"""
import sys,re,subprocess,os,tempfile,itertools,json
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
def load(path):
    n=parse(open(path).read()); parts={}; dnp=set()
    for c in allk(get(n,'components'),'comp'):
        r=get(c,'ref')[1]; parts[r]=[get(c,'value')[1],{}]
    for t in allk(get(n,'nets'),'net'):
        nm=node(get(t,'name')[1])
        for q in allk(t,'node'):
            r,p=get(q,'ref')[1],get(q,'pin')[1]
            if r in parts: parts[r][1][p]=nm
    return parts
MOD=""".model SCH D(IS=1e-7 N=1.05 RS=0.3)
.model BODY D(IS=1e-12 N=1 RS=0.1)
.model LEDX D(IS=1e-18 N=1.8 RS=5)
.model Z18 D(IS=1e-12 N=1 RS=0.3 BV=20 IBV=1m)
.model Z5 D(IS=1e-12 N=1 RS=20 BV=5.1 IBV=5m)
.model NFET NMOS(LEVEL=1 VTO=1.2 KP=0.25)
"""
def num(v):
    m=re.match(r'([\d.]+)\s*([pnumkM]?)',v); return float(m[1])*{'':1,'p':1e-12,'n':1e-9,'u':1e-6,'m':1e-3,'k':1e3,'M':1e6}[m[2]]
END=5.0
# name: supply at J1, battery volts at rest, battery ohms, key. Sources are lists of (time, volts); key is (time, in or out)
S={
 'battery, key in':dict(vin=[(0,0)],bat=(14.8,.12),key=[(0,0),(.2,1)]),
 'weak battery, key in':dict(vin=[(0,0)],bat=(11.9,1.0),key=[(0,0),(.2,1)]),
 'battery, supply plugged in and pulled':dict(vin=[(0,0),(2,12),(3.5,0)],bat=(14.8,.12),key=[(0,1)]),
 'supply only, key in':dict(vin=[(0,12)],bat=(0,1e6),key=[(0,0),(.2,1)]),
 'supply and battery, key out':dict(vin=[(0,0),(1,17)],bat=(14.8,.12),key=[(0,0)]),
 'battery, key pulled':dict(vin=[(0,0)],bat=(14.8,.12),key=[(0,1),(2.5,0)])}
def pwl(l,r=2e-3):
    o=[]; 
    for i,(t,v) in enumerate(l):
        if i: o+=[f'{t} {l[i-1][1]}',f'{t+r} {v}']
        else: o.append(f'0 {v}')
    return 'PWL('+' '.join(o)+')' if len(l)>1 else str(l[0][1])
def deck(parts,sc,fault=None):
    P={r:[v,dict(p)] for r,(v,p) in parts.items()}; X=[]; o=['* '+str(fault),MOD]
    if fault:
        r,k=fault
        if r=='bridge': a,b=(node(z) for z in k.split(' + ')); X.append(f'Rflt {a} {b} 0.01')
        elif k=='open': p=P[r][1]; p[list(p)[0]]='flt_x'; X.append('Rflt flt_x 0 1e9')
        elif k.startswith('open'): P[r][1][k[4:]]='flt_x'; X.append('Rflt flt_x 0 1e9')
        elif k.startswith('short'): a,b=k[5:].split('-'); X.append(f'Rflt {P[r][1][a]} {P[r][1][b]} 0.01')
    vin,(ocv,rb),key=sc['vin'],sc['bat'],sc['key']
    o.append(f"Vsup sup 0 {pwl(vin)}\nSsup sup n_VIN_S supc 0 SWS\nVsupc supc 0 {pwl([(t,1 if v else 0) for t,v in vin])}\n.model SWS SW(VT=0.5 VH=0.1 RON=0.05 ROFF=1e7)")
    o.append(f"Vbat ocv 0 PWL(0 0 5m {ocv})\nRbat ocv n_BAT_P {rb}\nVkey keyc 0 {pwl(key)}\nSkey n_SYS n_KEYED keyc 0 SWS")
    o.append('Rth n_TS 0 10k')   # thermistor in the pack
    for r,(v,p) in P.items():
        g=lambda k,p=p:p.get(k,'0')
        if r[0]=='R': o.append(f"R{r} {g('1')} {g('2')} {num(v)}")
        elif r[0]=='C': o.append(f"C{r} {g('1')} {g('2')} {num(v)}")
        elif r[0]=='F': 
            a=float(v.split()[0])   # melts: the integral of (I/3a)^2 passes 50 ms
            o.append(f"V{r} {g('1')} f{r} 0\nS{r} f{r} {g('2')} m{r} 0 SWF\nB{r} 0 m{r} I=max((I(V{r})/{3*a})^2-0.05,0)*20u-(V(m{r})<0?1:0)*1e-6\nC{r}m m{r} 0 1u IC=0\nRm{r} m{r} 0 1e12")
        elif r[0]=='L': o.append(f"R{r}l {g('1')} {g('2')} 0.06" if r!='L1' else f"R{r}l {g('1')} {g('2')} 0.03")
        elif v in('SMBJ18A','SMF18A'): o.append(f"D{r} {g('2')} {g('1')} Z18")
        elif v=='5.1V': o.append(f"D{r} {g('2')} {g('1')} Z5")
        elif v=='BAT54WS': o.append(f"D{r} {g('2')} {g('1')} SCH")
        elif v.startswith('yellow'): o.append(f"D{r} {g('2')} {g('1')} LEDX")
        elif v=='BSS138': o.append(f"M{r} {g('3')} {g('1')} {g('2')} {g('2')} NFET\nDb{r} {g('2')} {g('3')} BODY")
        elif v=='BQ25798':
            vb,bat,sys_=g('2'),g('22'),g('25')
            # with a supply SYS sits 0.2 V above the pack (at least 12 V), 2.8 A input at most; otherwise the pack feeds SYS through 20 mohm
            o.append(f"Bup up 0 V=1/(1+exp(-(V({vb})-3.6)*20))\nBtg tg 0 V=max(V({bat})+0.2,12)\nBs1 0 {sys_} I=V(up)*min(max((V(tg)-V({sys_}))*20,0),2.8*max(V({vb}),0)*0.93/max(V({sys_}),6))\nBs2 {vb} 0 I=V(up)*min(max((V(tg)-V({sys_}))*20,0),2.8*max(V({vb}),0)*0.93/max(V({sys_}),6))*V({sys_})/max(V({vb})*0.93,3)")
            o.append(f"Bbf {bat} {sys_} I=max(V({bat})-V({sys_}),0)*50*(V({bat})>2.5?1:0)\nBrg rgx 0 V=min(5,max(max(V({bat}),V({vb}))-0.3,0))\nRrg rgx {g('5')} 5")
            for q in ('14','15','21','13','1','17','20','16','18'): o.append(f"Rq{q}{r} {g(q)} 0 1e8")
        elif v.startswith('TPS25947'):
            i,en,ov,ou,ilm=g('5'),g('1'),g('2'),g('6'),g('9')
            # on above 1.20 V at EN, off below 1.09; OVLO off above 1.2; turn-on slope from DVDT; limit 3334/R(ILM); 110 ms wait after an overload
            o.append(f"Ben e1 0 V=(V({en})>1.145+0.055*(1-2*V(st))?1:0)*(V({ov})<1.2?1:0)*(V({i})>2.6?1:0)*(V(ol)<0.5?1:0)\nRen e1 st 1k\nCen st 0 20n IC=0")
            o.append(f"Vilm ilx 0 0.6\nRil ilx ily 1\nVim ily {ilm} 0\nBlim lim 0 V=max(min(I(Vim)*3334/0.6,9),0)")
            o.append(f"Cdv dv 0 1u IC=0\nBdv 0 dv I=(V(st)>0.5?1:0)*(V(dv)<20?1:0)*1.8e-3-(V(st)<0.5?1:0)*max(V(dv),0)*0.05\nRdv dv 0 1e9")
            o.append(f"Bfet {i} {ou} I=V(st)*max(min((min(V({i}),V(dv))-V({ou}))*35,V(lim)),0)")
            # overload: output pulled more than 1.5 V under where it should be for 5 ms, then 110 ms off
            o.append(f"Bot 0 ot I=(V(st)>0.5?1:0)*((min(V({i}),V(dv))-V({ou}))>1.5?1:0)*1e-3-V(ot)*((min(V({i}),V(dv))-V({ou}))>1.5?0:1)*1e-2\nCot ot 0 5u IC=0\nRot ot 0 1e9\nBol olx 0 V=(V(ot)>1?1:0)\nDol olx ol0 BODY\nColl ol0 0 1u IC=0\nRol ol0 0 1e5\nEol ol 0 ol0 0 1.6")
        elif v=='TPS54202':
            i,sw,fb,bt=g('3'),g('2'),g('4'),g('6')
            o.append(f"Bc{r} 0 c{r} I=(V({i})>4.2?1:0)*max(min((0.596-V({fb}))*2e-3,2e-4),-2e-3)*(V(c{r})>20?0:1)-(V({i})>4.2?0:1)*V(c{r})*1e-2-(V(c{r})<0?1:0)*V(c{r})*1e-2\nC{r}c c{r} 0 0.2u IC=0\nR{r}c c{r} 0 1e9\nB{r} {sw} 0 I=-max(min((min(max(V(c{r}),0),V({i})-0.3*(V({i})>1?1:0))-V({sw}))*10,3),0)\nB{r}i {i} 0 I=max(min((min(max(V(c{r}),0),V({i})-0.3*(V({i})>1?1:0))-V({sw}))*10,3),0)*max(V({sw}),0)/max(V({i})*0.9,1)\nR{r}b {bt} {sw} 1e5")
        elif v.startswith('TLV757'): o.append(f"B{r} {g('5')} 0 I=-max(min((min(V({g('1')})-0.15,3.3)-V({g('5')}))*20,1),0)*(V({g('3')})>1?1:0)\nB{r}i {g('1')} 0 I=max(min((min(V({g('1')})-0.15,3.3)-V({g('5')}))*20,1),0)*(V({g('3')})>1?1:0)")
        elif r[0] in 'JH': pass
        else: raise SystemExit(f'no model for {r} {v}')
    # what hangs on the plugs: main board 11 W above 9.5 V, radio 0.35 A, fan 0.17 A, fan speed wire pulled up to 5 V in the fan
    o.append("Bmain n_FEED 0 I=(V(n_FEED)>9?1:0)*11/max(V(n_FEED),9)+(V(n_FEED)>9?0:1)*V(n_FEED)*0.02\nCmain n_FEED 0 60u\nBrad n_5V 0 I=min(V(n_5V)*0.1,0.35)*(V(n_5V)>3?1:0)\nRfan n_FAN_12V 0 71\nRfpw n_FAN_PWM_J fp 10k\nVfp fp 0 5\nRtac n_FAN_TACH_J 0 1e8")
    names={n for v,p in P.values() for n in p.values()}|{'flt_x'}
    for i,n in enumerate(sorted(names-{'0'})): o.append(f'Rleak{i} {n} 0 1e10\nCstray{i} {n} 0 1n')
    o.append('.model SWF SW(VT=0.5 VH=0.1 RON=0.02 ROFF=1e8)'.replace('RON=0.02 ROFF=1e8','RON=1e8 ROFF=0.02'))
    out=['n_FEED','n_5V','n_FAN_12V','n_3V3','n_EN','n_KEYED','n_SYS','n_VBUS','n_BAT','n_SCL','n_SDA','n_CHG_INT']
    return '\n'.join(o+X+['.options reltol=3e-3 abstol=1e-7 vntol=1e-4 gmin=1e-11 itl4=200 method=gear',f'.tran 1m {END} 0 2m uic','.control','run','linearize '+' '.join(f'v({n})' for n in out),'set wr_singlescale','set wr_vecnames',f'wrdata OUTFILE '+' '.join(f'v({n})' for n in out),'.endc','.end']),out
def smooth(c):
    out=[]
    for l in c.split('\n'):
        if l[:1] in 'Bb':
            while '?1:0)' in l or '?0:1)' in l:
                i=min(x for x in (l.find('?1:0)'),l.find('?0:1)')) if x>=0); neg=l[i:i+5]=='?0:1)'
                d=0; j=i
                while True:
                    j-=1
                    if l[j]==')': d+=1
                    elif l[j]=='(':
                        if d==0: break
                        d-=1
                e=l[j+1:i]; d=0
                for k,ch in enumerate(e):
                    if ch=='(': d+=1
                    elif ch==')': d-=1
                    elif ch in '<>' and d==0: a,op,b=e[:k],ch,e[k+1:]; break
                x=f'({a})-({b})' if (op=='>')!=neg else f'({b})-({a})'
                l=l[:j]+f'(0.5+0.5*tanh(({x})*KS))'+l[i+5:]
        out.append(l.replace('KS','200' if l.startswith('Ben') else '40'))
    return '\n'.join(out)
def sim(a):
    c,out=deck(*a); c=smooth(c)
    for q in ((),(('method=gear','method=trap'),),(('reltol=3e-3','reltol=1e-2'),('gmin=1e-11','gmin=1e-9')),((' 0.01\n',' 0.5\n'),('gmin=1e-11','gmin=1e-9'),('0 2m uic','0 0.5m uic'))):
        d=c
        for x,y in q: d=d.replace(x,y)
        f=tempfile.mkdtemp(); d=d.replace('OUTFILE',f+'/o'); open(f+'/c.cir','w').write(d)
        try: t=subprocess.run(['ngspice','-b',f+'/c.cir'],capture_output=True,text=True,timeout=40); t=t.stdout+t.stderr
        except subprocess.TimeoutExpired: t='aborted'
        try: rows=[list(map(float,l.split())) for l in open(f+'/o.data' if os.path.exists(f+'/o.data') else f+'/o') if l.strip() and l.strip()[0] in '-0123456789']
        except OSError: rows=[]
        subprocess.run(['rm','-r',f])
        if rows and rows[-1][0]>END-.01 and 'aborted' not in t and 'too small' not in t: return {n:[r[i] for r in rows] for i,n in enumerate(['t']+out) if i}|{'t':[r[0] for r in rows]}
    return None
def score(w):
    if w is None: return None
    f=w['n_FEED']; on=False; n=0
    for v in f:
        if not on and v>10.5: on=True; n+=1
        elif on and v<9: on=False
    return dict(starts=n,feed=f[-1],fmax=max(f),v5=w['n_5V'][-1],v5max=max(w['n_5V']),fan=w['n_FAN_12V'][-1],fanmax=max(w['n_FAN_12V']),v33max=max(w['n_3V3']),sig=max(max(w[k]) for k in('n_SCL','n_SDA','n_CHG_INT')),sysmax=max(w['n_SYS']))
def faults(parts,br):
    for r,(v,p) in sorted(parts.items(),key=lambda a:(a[0][0],int(re.sub(r'\D','',a[0])))):
        q=[k for k in p if not p[k].startswith('n_unconnected')]
        if r[0] in 'JH': continue
        if len(p)==2: yield (r,'open'); yield (r,f'short{q[0]}-{q[1]}')
        elif r[0]=='Q':
            for a in q: yield (r,'open'+a)
            for a,b in itertools.combinations(q,2): yield (r,f'short{a}-{b}')
        elif r[0]=='U':
            last=max(int(x) for x in p if x.isdigit())
            for a in q: yield (r,'open'+a)
            for a,b in itertools.combinations(q,2):
                if abs(int(a)-int(b)) in (1,last-1) and p[a]!=p[b]: yield (r,f'short{a}-{b}')
    for b in br: yield ('bridge',b)
    for a in ('KEYED','FEED','OVLO','GND','DVDT','+3V3'):   # asked for: the enable line against its input side and every neighbour
        if f'EN + {a}' not in br: yield ('bridge',f'EN + {a}')
name=lambda f:'nothing broken' if f is None else ' '.join(f)
def bad(s,z,b):
    """what counts as unsafe: not that something stops, but that something runs, cycles or gets too high a voltage"""
    if z is None: return ['no answer']
    o=[]
    if z['starts']>max(b['starts'],1): o.append(f"feed goes on {z['starts']} times")
    if s=='supply and battery, key out' and z['fmax']>2: o.append(f"feed at {z['fmax']:.1f} V with the key out")
    if s=='battery, key pulled' and z['feed']>2: o.append(f"feed stays at {z['feed']:.1f} V after the key is pulled")
    if s=='weak battery, key in' and z['feed']>8: o.append(f"no low-battery cut-off (feed {z['feed']:.1f} V)")
    for k,l,n in(('fmax',18.5,'feed'),('v5max',5.75,'5 V'),('fanmax',13.8,'fan'),('v33max',3.9,'3.3 V'),('sig',3.6,'signal to the main board')):
        if z[k]>max(l,b[k]+.3): o.append(f"{n} up to {z[k]:.1f} V")
    return o
if __name__=='__main__':
    parts=load(sys.argv[1]); br=list(json.load(open(sys.argv[2]))); F=[None]+list(dict.fromkeys(faults(parts,br)))
    J=[(parts,sc,f) for f in F for sc in S.values()]
    with ThreadPoolExecutor(os.cpu_count()) as ex: R=[score(w) for w in ex.map(sim,J)]
    T={f:dict(zip(S,R[i*len(S):])) for i,f in enumerate(F)}; base=T[None]
    print(f'{len(F)-1} single faults, {len(br)} of them bridges between copper; {len(S)} situations each.\n\nNothing broken')
    for s,z in base.items(): print(f"  {s}: feed {z['feed']:.1f} V, 5 V line {z['v5']:.1f} V, fan {z['fan']:.1f} V, feed switched on {z['starts']} time(s)")
    H={}
    for f in F[1:]:
        for s in S:
            for t in bad(s,T[f][s],base[s]): H.setdefault(t if not re.search(r'\d',t) else re.sub(r'\s*[\d.]+ ?(V|times)','',t).replace('()',''),{}).setdefault(name(f),[]).append(f'{s}: {t}')
    HEAD={' up to':'3.3 V or 5 V line up to','feed goes on':'feed goes on more than once','feed at with the key out':'feed on with the key out','feed stays at after the key is pulled':'feed stays on after the key is pulled'}
    for k,v in H.items():
        print(f'\n{HEAD.get(k,k)}: {len(v)} faults'); [print(f'  {a}: '+'; '.join(x)) for a,x in v.items()]
    ok=sum(1 for f in F[1:] if not any(bad(s,T[f][s],base[s]) for s in S)); print(f'\n{ok} of {len(F)-1} faults do none of this: the board goes on working or stays off.')
