"""How warm do the lasers and the board get? A network of heat paths, with every value stated.

Metal paths use the drawn sizes. Air films use textbook values for still air. No sun on the box.
"""
import numpy as np, json
HEAT = dict(green=.110*5.8 - .040, red=.130*2.4 - .062, violet=.260*5.5 - .150, drivers=.9, pump=1.8, electronics=2.0)   # W; drivers, pump and electronics are estimates from the parts' supply currents
LIMIT = dict(green=60, red=75, violet=85)   # case, from the makers' sheets (green: same family, PLT5 520B)
AL = 167.   # W/mK, 6061
def film(area_cm2, h): return 1e4/(h*area_cm2)
def run(room, name, putty_k=3., contact=1., h_out=1., extra=0, metal_cover=False, heat=1.):
    Q = {k: v*heat for k, v in HEAT.items()}; las = Q["green"] + Q["red"] + Q["violet"]
    under = film(18.2*10.4, (3.5 + 5.5)*h_out)                               # base, facing down, black: air 3.5 + radiation 5.5 W/m2K
    inside, cover_out = 750., 2*(18.2 + 10.4)*10. + 18.2*10.4                  # cm2
    cover_skin = .003/(.2*cover_out*1e-4) if not metal_cover else 0.
    through = film(inside, 9.) + cover_skin + film(cover_out, (4.5 + 5.5)*h_out)   # metal parts to inside air, to the cover, to outside air
    if metal_cover:                                                            # a metal cover also conducts: joined to the base by its rim and four screw posts, in parallel with the inside air
        rim = 1/(1/film(inside, 9.) + 1/(.4*contact + .5)); through = rim + film(cover_out, (4.5 + 5.5)*h_out)
    paths = [under, through]
    R = 1/sum(1/p for p in paths); base = room + R*sum(Q.values())
    block = base + (las)*(.014/(AL*3*np.pi*.005**2) + .3*contact/3 + .2)       # three posts 10 mm thick, 14 mm long, plus joints
    arm = block + las*(.055/(AL*18e-3*18e-3) + .15*contact)                    # neck of the laser arm and the flange joint
    putty = .8e-3/(putty_k*np.pi*.0128*.0125) + .1*contact                       # soft heat putty, 0.8 mm thick over 12.5 mm of the holder
    brass = .012/(120*np.pi*(.006**2 - .0045**2)) + .5
    T = {k: arm + Q[k]*(putty + brass) for k in ("green", "red", "violet")}
    board = base + (Q["drivers"] + Q["electronics"])*(.0025/(3*.013*.053) + .5)
    return dict(name=name, room=room, base=base, arm=arm, board=board, R=R, **T, spare=min(LIMIT[k] - T[k] for k in T), hottest_room=room + min(LIMIT[k] - T[k] for k in T))
if __name__ == "__main__":
    worst = dict(contact=2, h_out=.75, putty_k=1.5)
    rows = [run(25, "25 C room"), run(40, "40 C shade"), run(40, "40 C shade, poor joints, stiller air, poor putty", **worst),
            run(40, "40 C, metal cover", metal_cover=True), run(40, "40 C, metal cover, poor joints, stiller air, poor putty", metal_cover=True, **worst)]
    print("total heat %.1f W" % sum(HEAT.values()), {k: round(v, 2) for k, v in HEAT.items()})
    for r in rows: print({k: (round(v, 1) if not isinstance(v, str) else v) for k, v in r.items()})
