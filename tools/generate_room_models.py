"""Neutral laboratory flooring and woven runner; original geometry, no external assets."""
from meshkit import Scene,make_atlas
def make():
    floor=Scene("lab_floor")
    floor.box((0,-.027,0),(24,.05,12),"graphite")
    for x in range(24):
        for z in range(12):
            cx=x-11.5;cz=z-5.5
            m=("tile_a","tile_b","tile_c","tile_a","tile_c")[(x*17+z*13)%5]
            floor.face([(cx-.493,0,cz-.493),(cx+.493,0,cz-.493),(cx+.493,0,cz+.493),(cx-.493,0,cz+.493)],m,(0,1,0))
    floor.save()
    runner=Scene("runner");runner.box((0,0,0),(3.86,.014,2.38),"rug")
    for side in (-1,1):
        for d in (.0,.045):
            runner.box((0,.008,side*(1.12-d)),(3.69,.003,.012),"rug_edge")
            runner.box((side*(1.82-d),.008,0),(.012,.003,2.21),"rug_edge")
        for i in range(9):
            runner.box((-1.4+i*.35,.009,side*.95),(.08,.003,.014),"rug_edge")
    runner.save()
if __name__=="__main__":make_atlas();make()
