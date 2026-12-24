"""Bench tests 1 and 2 of the README in simulation: one switch open, 10 ohm in place of the laser, then 5 V through 10 ohm into the laser supply.
python3 laser_bench_tests.py green|red|violet main-board.net"""
import sys
NET=sys.argv.pop()
from laser_faults import *
p=load(NET); N=NUM
def go(fault,sw,feed):
    c=deck(p,fault=fault,sw=sw,extra=(f'Vfeed fd 0 5\nRfeed fd n_{CO}_LAS 10' if feed else ''))
    c=c.replace(f'k_ld LD\nVLD k_ld',f'k_ld 10\nVLD k_ld').replace(f'\nDJ{N}1 ',f'\nRdummy ').replace(f' {VLASER}\n',' 0\n',1); assert 'Rdummy' in c and re.search(r'VLD k_ld \S+ 0\n',c)
    return first(c)
for f in (None,(f'Q{N}2','open1'),(f'Q{N}2','open3'),(f'R{N}08','open'),(f'U{N}1','open5')):
    a=go(f,(0,1,1,1),0); b=go(f,(0,1,1,1),1)
    print(CO,name(f),'| test 1: supply %.2f V'%(a[6]/(33/133 if CO!='R' else 47/147)),'| test 2: across 10 ohm %.3f V'%(b[0]/100))
