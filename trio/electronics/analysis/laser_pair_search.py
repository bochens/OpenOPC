"""Two faults at once, in two steps. SUPPLY=12 python3 laser_pair_search.py violet main-board.net bridges.json laser_faults_violet.txt out.txt
Step 1 simulates 60 ms. Step 2 repeats every pair with over 1 mA or over 0.3 V on the laser supply for the full 300 ms.
A pair is one hidden fault (listed at the end of laser_faults_<colour>.txt) plus any other fault."""
import sys,re,os
OUT=sys.argv.pop(); TXT=sys.argv.pop()
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'laser_faults.py')).read().split("if __name__=='__main__':")[0]
exec(src)
def deckf(a):
    c=deck(**a)
    return c.replace('.tran 20u 300m 0 200u uic','.tran 20u 60m 0 200u uic').replace('from=290m to=300m','from=50m to=60m').replace('from=4m to=300m','from=4m to=60m')
def quick(a):
    c=deckf(a); r=once(c,1) or once(c.replace('method=gear','method=trap').replace('gmin=1e-11','gmin=1e-10'),4) or once(c)
    if r and r[1]<1 and r[6]<.3: return r
    return sim(a)
def main():
    import json,time
    parts=load(sys.argv[1]); own={n for r,(v,p) in parts.items() for n in p.values()}-set(RAILS)-{'0'}
    br=[('bridge',b) for b in json.load(open(sys.argv[2])) if {node(z) for z in b.split(' + ')}&own]
    F=list(faults(parts))+br+PINS; N={name(f):f for f in F}
    t=open(TXT).read(); lat=[N[x] for x in re.search(r'faults change nothing.*?:\n(.*)',t)[1].strip().split('; ') if x in N]
    seen=set(); P=[]
    for a in lat:
        for b in F:
            k=frozenset((a,b))
            if a!=b and k not in seen: seen.add(k); P.append((a,b))
    if os.environ.get('SAMPLE'): import random; random.seed(1); P=random.sample(P,int(os.environ['SAMPLE']))
    st=STATES[2:]+[('closed, LASER_EN low',dict(pins={'LASER_EN':0}))]; J=[]
    # the four switches sit in one line. If neither fault touches that line, all four open switches give the same circuit: run one
    line={n for r in SW for n in parts[r][1].values()}|{'n_LASER_ARM','n_COVER_OK','n_COVER_MID','n_LASER_EN'}
    def touches(f): return bool(({node(z) for z in f[1].split(' + ')} if f[0]=='bridge' else {node(f[1])} if f[0]=='pin' else set(parts[f[0]][1].values()))&(line-{'0','n_9V','n_5VD','n_3V3'}))
    IDX={}
    for a,b in P:
        full=touches(a) or touches(b)
        for s,k in st:
            if not full and s.startswith('switch') and s!='switch 1 open': continue
            IDX[len(J)]=(a,b,s)
            q=job(parts,a,{x:y for x,y in k.items() if x!='pins'},b); q['pins']={**k.get('pins',{}),**q.get('pins',{})}; J.append(q)
    t0=time.time()
    # saved every 4000 runs, so that a restart goes on where it stopped
    PART=OUT+'.part'; R=[]
    if os.path.exists(PART): R=[json.loads(l) for l in open(PART)]; R=[tuple(r) if r else None for r in R]
    with ThreadPoolExecutor(os.cpu_count()+1) as ex, open(PART,'a') as pf:
        for i in range(len(R),len(J),4000):
            q=list(ex.map(quick,J[i:i+4000])); R+=q; pf.write(''.join(json.dumps(r)+'\n' for r in q)); pf.flush(); print(len(R),'of',len(J),round(time.time()-t0),'s',file=sys.stderr,flush=True)
    if os.environ.get('SAMPLE'):   # compare step 1 with the full simulation
        with ThreadPoolExecutor(os.cpu_count()) as ex: G=list(ex.map(sim,J))
        print('largest difference to the full 300 ms, mA:',max(abs(x[1]-y[1]) for x,y in zip(R,G)),' over 5 mA in only one of them:',sum((x[1]>5)!=(y[1]>5) for x,y in zip(R,G)))
    out=[f'{len(lat)} hidden faults, {len(P)} pairs, {len(R)} runs, {sum(r is None for r in R)} with no answer, {time.time()-t0:.0f} s']; n=0; L=[]
    G={}
    for i,r in enumerate(R): G.setdefault(IDX[i][:2],[]).append((IDX[i][2],r))
    for (a,b),v in G.items():
        v=[(s,r[1]) for s,r in v if r and r[1]>5]
        if any('open' in s for s,_ in v): n+=1; L.append('  '+name(a)+' + '+name(b)+': '+', '.join(f'{s} {c:.0f}' for s,c in v))
    out=[f'Hidden fault plus one more: {out[0]}. Pairs over 5 mA with a switch open: {n}']; open(OUT,'w').write('\n'.join(out+L)+'\n'); print('\n'.join(out))
if __name__=='__main__': main()
