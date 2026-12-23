"""Sort the bad pairs of faults: could either fault have been found before the second one came?
python3 laser_pairs.py green|red|violet main-board.net bridges.json laser_faults_green.txt
before start: the check before every start fails. With LASER_EN low and the cover closed: a laser supply over 0.3 V, the clamp
  line low, any of the three fault lines low, or COVER_OK or COVER_MID not low. With LASER_EN high: the clamp line high
bench: the resistance from LASER_ARM to ground, or bench test 2, shows it
running: only other readings change (current, fault line, switch lines)
hidden: nothing shows it"""
import sys, json
TXT=sys.argv.pop(); BR=sys.argv.pop(); NET=sys.argv.pop()
from laser_faults import *
OTHER=[c for c in 'GRV' if c!=CO]; SENSE+=[f'n_{c}_FLT' for c in OTHER]   # the processor reads the other lasers' fault lines too
PULL='\n'.join(f'Vo{c} o{c} 0 3.3\nRo{c} o{c} n_{c}_FLT 1e4' for c in OTHER)
parts=load(NET); own={n for v,p in parts.values() for n in p.values()}
F=list(faults(parts))+PINS+[('bridge',b) for b in json.load(open(BR)) if {node(z) for z in b.split(' + ')}&own]; N={name(f):f for f in F}
L=open(TXT).read(); L=L[L.index('Hidden fault plus'):].split('\n'); head=L[0]; bad=[l.strip() for l in L[1:] if ' open ' in l and ' + ' in l and 'no answer' not in l]
pairs=[]
for l in bad:
    t=l.rsplit(': ',1); hit=[(a,t[0][len(a)+3:]) for a in N if t[0].startswith(a+' + ') and t[0][len(a)+3:] in N]
    assert hit,l; pairs.append((*hit[0],t[1]))
S=[('low, closed',dict(pins={'LASER_EN':0})),('low, open',dict(pins={'LASER_EN':0},sw=(0,1,1,1))),('high, open',dict(sw=(0,1,1,1))),('high, closed',{}),('jumper out',dict(jp=0)),('high, 4 open',dict(sw=(1,1,1,0)))]
use=sorted({x for p in pairs for x in p[:2]}); R=run([dict(job(parts,f,k),extra=PULL) for f in [None]+[N[u] for u in use] for _,k in S]); base=R[:len(S)]
RES={f'{r} {k}' for r in ('R53','R54') for k in ('open','short1-2','short2-1')}; CL={f'Q{NUM}2 open1',f'Q{NUM}2 open2',f'Q{NUM}2 open3',f'R{NUM}08 open'}
def kind(i,u):
    r=R[(i+1)*len(S):(i+2)*len(S)]
    if any(x is None for x in r): return 'no answer'
    k=47/147 if CO=='R' else 33/133
    low=r[0]
    if any(x[6]/k>.3 or x[7]<2 for x in r[:3]) or r[3][7]>1 or min(low[5],*low[8:])<2 or max(low[3],low[4])>.5: return 'before start'
    if u in RES|CL: return 'bench'
    if any(abs(a[2]-b[2])>max(.15,.07*b[2]) or any(abs(a[j]-b[j])>.5 for j in (3,4,5)) for a,b in zip(r,base)): return 'running'
    return 'hidden'
K={u:kind(i,u) for i,u in enumerate(use)}
from collections import Counter
o=sorted((('before start' in (K[a],K[b])),('bench' in (K[a],K[b])),a,b,v) for a,b,v in pairs)
print(head); print('Pairs by what finds them:',dict(Counter(' and '.join(sorted((K[a],K[b]))) for _,_,a,b,_ in o)))
for a,b,t in ((0,0,'Neither fault is found before a start or on the bench'),(0,1,'One of them fails a bench test'),(1,None,'One of them stops the next start')):
    q=[x for x in o if x[0]==a and (b is None or x[1]==b)]; print(f'\n{t}: {len(q)}'); print('\n'.join(f'  {x[2]} [{K[x[2]]}] + {x[3]} [{K[x[3]]}]: {x[4]}' for x in q))
