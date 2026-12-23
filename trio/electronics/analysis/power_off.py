"""What is left on the laser supplies, the 184 V supply and the power lamp after the power plug is pulled.
Values from the main board schematic r2. The switching supplies hold their voltage until the input falls to 4 V, then stop.
Run: python3 power_off.py   (needs ngspice)"""
import subprocess, tempfile, re, os, sys
def run(vin, load, stuck, bleed_open=False):
    """load: watts the board draws until the supplies stop. stuck: the green electronic fuse stays on without its control line"""
    c = f"""* power off
.model LEDR D(IS=1e-18 N=1.8 RS=5)
.model SW1 SW(VT=0.5 VH=0.1 RON=0.15 ROFF=1e9)
Vin in 0 {vin}
Splug in vp ctl 0 SW1
Vctl ctl 0 PWL(0 1 1 1 1.00001 0)
Rf vp p12 0.05
C12 p12 0 130u ic={vin}
Rlamp p12 lp 2.2k
Dlamp lp 0 LEDR
R12 p12 0 120k
Bload p12 0 I=V(run)*{load}/max(V(p12),3)
* the supplies stop for good at 4 V
Brun run 0 V=(V(p12)>4 ? 1 : 0)
Bbuck b9 0 V=min(9.13,max(V(p12)-0.3,0))
Sbuck b9 p9 run 0 SW1
C9 p9 0 44u ic=9.13
R9a p9 0 100k
R9b p9 l9 2.2k
D9 l9 0 LEDR
Bfuse fc 0 V={'1' if stuck else 'V(run)*(time<1.002?1:0)'}
Sfuse p9 las fc 0 SW1
Clas las 0 10.2u ic=9.1
Rbl las 0 2.2k
Rl2 las 0 110k
Chv hv 0 220n ic=184
Rhva hv hx {'1e9' if bleed_open else '998k'}
Rhvb hx 0 8.1k
Rh1 hv h1 10k
Ch1 h1 0 100n ic=184
Rh2 h1 h2 10k
Ch2 h2 0 100n ic=184
Rmon h2 0 10.1meg
Vhv hs 0 184
Shv hs hv run 0 SW1
.tran 0.2m 9 0 0.5m uic
.control
run
meas tran tlas when v(las)=0.5 fall=1
meas tran thv when v(h2)=60 fall=1
meas tran tstop when v(run)=0.5 fall=1
meas tran tdark when i(vlx)=0.0002 fall=1
meas tran lasdark find v(las) when i(vlx)=0.0002 fall=1
meas tran p9dark find v(p9) when i(vlx)=0.0002 fall=1
meas tran hvdark find v(h2) when i(vlx)=0.0002 fall=1
.endc
.end
""".replace('Dlamp lp 0 LEDR', 'Vlx lp lq 0\nDlamp lq 0 LEDR')
    f = tempfile.NamedTemporaryFile('w', suffix='.cir', delete=False); f.write(c); f.close()
    t = subprocess.run(['ngspice', '-b', f.name], capture_output=True, text=True, timeout=100); os.unlink(f.name); t = t.stdout + t.stderr
    g = lambda k: (lambda m: float(m[1]) if m else float('nan'))(re.search(rf'^{k}\s*=\s*(\S+)', t, re.M))
    return {k: g(k) for k in ('tlas', 'thv', 'tstop', 'tdark', 'lasdark', 'p9dark', 'hvdark')}
ok = True
print('Seconds after the plug is pulled. The supplies stop when the input has fallen to 4 V.')
for name, a in (('12 V, all on (9 W)', (12, 9, False)), ('17 V, all on (9 W)', (17, 9, False)), ('17 V, only the processors on (2 W)', (17, 2, False)),
                ('17 V, 2 W, green electronic fuse stuck on', (17, 2, True)), ('17 V, 2 W, 184 V bleed resistor broken', (17, 2, False, True))):
    r = run(*a); s = r['tlas'] < 2 and r['thv'] < 3; ok &= s or 'broken' in name
    print(f"{name}: supplies stop {r['tstop']-1:.3f}, laser supply under 0.5 V {r['tlas']-1:.3f}, 184 V under 60 V {r['thv']-1:.2f}, power lamp dark (under 0.2 mA) {r['tdark']-1:.2f}; "
          f"at that moment laser supply {r['lasdark']:.2f} V, +9V {r['p9dark']:.2f} V, 184 V supply {r['hvdark']:.0f} V. {'ok' if s else 'over the limit'}")
print('Limits: laser supply under 0.5 V within 1 s, 184 V under 60 V within 2 s.', 'All kept without a broken part.' if ok else 'NOT KEPT')
