"""Original retro textile and fully 3D courtyard art. No external images/assets.
Run from any folder with Pillow installed (same dependency as meshkit).
"""
from pathlib import Path
from math import sin, cos, pi, sqrt
import random
from PIL import Image,ImageDraw
from meshkit import Scene
ROOT=Path(__file__).resolve().parents[1]

def textile():
    # Design on a knot grid, then upsample individual knots and simulate wool fibres.
    W,H=201,135
    red=(114,39,45); maroon=(73,29,39); ink=(29,48,54); teal=(56,91,84)
    ivory=(218,190,144); sand=(180,141,87); rust=(162,77,53); rose=(176,91,82)
    im=Image.new('RGB',(W,H),red); d=ImageDraw.Draw(im)
    def rect(b,c):d.rectangle(b,fill=c)
    def ring(inset,width,c):rect((inset,inset,W-1-inset,H-1-inset),c); rect((inset+width,inset+width,W-1-inset-width,H-1-inset-width),red)
    for i,w,c in [(0,2,maroon),(2,2,sand),(4,1,ink),(5,2,ivory),(7,1,teal),(8,13,ink),(21,1,sand),(22,2,maroon),(24,1,ivory),(25,1,teal)]:ring(i,w,c)
    def diamond(cx,cy,rx,ry,c,step=2):
        # Pixelated stepped diagonal: real woven geometric pattern instead of smooth vectors.
        for yy in range(cy-ry,cy+ry+1):
            v=abs(yy-cy); span=max(0,int(rx*(1-v/max(ry,1))));span=(span//step)*step
            d.line((cx-span,yy,cx+span,yy),fill=c)
    def rosette(cx,cy,r,c1,c2,c3):
        diamond(cx,cy,r,r,c1,1)
        for sx,sy in ((-1,-1),(1,-1),(-1,1),(1,1)):
            diamond(cx+sx*r//2,cy+sy*r//2,max(1,r//3),max(1,r//3),c2,1)
        diamond(cx,cy,max(1,r//2),max(1,r//2),c3,1)
        rect((cx-1,cy-1,cx+1,cy+1),c1)
    # Continuous guard band of alternating hooks and stepped rosettes.
    for x in range(14,W-13,12):
        for y in (14,H-15):
            diamond(x,y,5,5,sand,1);diamond(x,y,3,3,maroon,1);diamond(x,y,1,1,ivory,1)
            rect((x-6,y-1,x-5,y+1),teal)
    for y in range(26,H-23,12):
        for x in (14,W-15):
            diamond(x,y,5,5,sand,1);diamond(x,y,3,3,maroon,1);diamond(x,y,1,1,ivory,1)
            rect((x-1,y-6,x+1,y-5),teal)
    # Tiny alternating knots in the inner ivory guard line.
    for x in range(27,W-26,3):
        rect((x,25,x+1,25),ink);rect((x,H-26,x+1,H-26),ink)
    for y in range(27,H-26,3):
        rect((25,y,25,y+1),ink);rect((W-26,y,W-26,y+1),ink)
    # Patterned red field with symmetrical floral sprigs.
    for yy in range(32,H-30,15):
        for xx in range(32,W-29,15):
            rosette(xx,yy,3,rust,rose,sand)
    # Mirrored stepped corner spandrels, cream/blue/red leaves.
    for sx,sy in ((1,1),(-1,1),(1,-1),(-1,-1)):
        ox=27 if sx>0 else W-28; oy=27 if sy>0 else H-28
        for i in range(25):
            j=24-i;n=(j//3)*3
            a=ox+sx*i;b=oy+sy*n
            d.line((a,oy,a,b),fill=maroon)
        for i in range(19):
            n=((18-i)//3)*3;a=ox+sx*(i+2);b=oy+sy*(n+2)
            d.line((a,oy+sy*2,a,b),fill=sand)
        rosette(ox+sx*7,oy+sy*7,7,ink,teal,ivory)
        diamond(ox+sx*16,oy+sy*5,3,2,ivory,1)
    # Central medallion: elongated eight-point stepped lozenge with pendant motifs.
    cx,cy=W//2,H//2
    for dx in (-59,59):
        diamond(cx+dx,cy,13,10,maroon,1);diamond(cx+dx,cy,11,8,sand,1)
        diamond(cx+dx,cy,8,6,ink,1);rosette(cx+dx,cy,5,ivory,teal,maroon)
        diamond(cx+int(dx*.78),cy,12,4,sand,1)
    for rx,ry,c in [(52,37,maroon),(49,34,ivory),(46,31,ink),(43,28,sand),(40,25,maroon),(36,22,teal),(31,19,ink),(27,16,ivory),(23,13,maroon)]:
        diamond(cx,cy,rx,ry,c,2)
    for x in (-15,15):
        for y in (-7,7):rosette(cx+x,cy+y,5,sand,teal,ivory)
    rosette(cx,cy,12,ink,rust,ivory);rosette(cx,cy,6,maroon,sand,teal)
    for sx in (-1,1):
        for sy in (-1,1):
            rosette(cx+sx*25,cy+sy*12,4,ivory,rust,ink)
    # Guard the outer binding corners and age the woven fibre without blurring the knots.
    for px,py in ((8,8),(W-9,8),(8,H-9),(W-9,H-9)):rosette(px,py,4,sand,maroon,ivory)
    # Exact design is deterministic; thread texture is generated rather than sourced.
    rng=random.Random(9147); scale=6;tex=im.resize((W*scale,H*scale),Image.Resampling.NEAREST);pix=tex.load()
    knots=[[rng.uniform(-7,7) for _ in range(W)] for _ in range(H)]
    for y in range(tex.height):
        for x in range(tex.width):
            base=pix[x,y]
            yarn=knots[y//scale][x//scale]+2.5*sin(x*2.7)+1.9*sin(y*2.15+.4*sin(x*.13))+rng.uniform(-2.2,2.2)
            # slight faded edges, preserving the deep dyed field and border contrast
            edge=min(x,tex.width-1-x,y,tex.height-1-y)
            wear=max(0,1-edge/45)*3
            pix[x,y]=tuple(max(0,min(255,round(c+yarn+wear))) for c in base)
    dst=ROOT/'assets'/'decor';dst.mkdir(parents=True,exist_ok=True);tex.save(dst/'wall_rug.png',optimize=True)


def ellipsoid(s,center,radii,mat,rings=5,segments=9):
    cx,cy,cz=center;rx,ry,rz=radii
    def v(phi,t):return (cx+rx*cos(phi)*cos(t),cy+ry*sin(phi),cz+rz*cos(phi)*sin(t))
    ringsv=[]
    for i in range(1,rings):
        phi=-pi/2+pi*i/rings;ringsv.append([v(phi,2*pi*j/segments) for j in range(segments)])
    bot=(cx,cy-ry,cz);top=(cx,cy+ry,cz)
    for j in range(segments):
        k=(j+1)%segments
        s.face([bot,ringsv[0][j],ringsv[0][k]],mat,(0,-1,0))
        for r in range(len(ringsv)-1):
            p=ringsv[r][j];q=ringsv[r][k];a=ringsv[r+1][j];b=ringsv[r+1][k]
            s.face([p,q,b,a],mat,(p[0]-cx,p[1]-cy,p[2]-cz))
        s.face([top,ringsv[-1][k],ringsv[-1][j]],mat,(0,1,0))


def exterior():
    s=Scene('window_courtyard')
    # External yard starts outside the physical wall: no scene geometry exists in the office.
    y=-.85
    s.box((30,y-.10,0),(60,.20,80),'floor')
    # Ground slab owns the volume. Independent surface tiles have no overlapping hidden
    # bottom or side faces, and adjacent paving/road borders meet edge-to-edge.
    def surface(x0,x1,level,mat):
        s.face([(x0,level,-39.5),(x1,level,-39.5),(x1,level,39.5),(x0,level,39.5)],mat,(0,1,0))
    surface(0,1.2,y+.05,'green')
    surface(1.2,2.8,y+.11,'cream')
    surface(2.8,10,y+.05,'green')
    surface(10,12,y+.07,'tile_b')
    surface(12,18,y+.09,'graphite')
    surface(18,19.6,y+.12,'cream')
    for z in range(-38,40,4):s.box((15,y+.097,z),(.10,.008,1.8),'label')
    # Nearest trees, hedge and park lamps give visible parallax against the buildings.
    def tree(x,z,height,style):
        s.cylinder((x,y+height*.34,z),.14,height*.68,'walnut',sides=9)
        leaves=('green','pcb','green' if style%2 else 'teal')
        for j,(dx,dz,dy,r) in enumerate([(0,0,.73,1),(-.55,0,.61,.8),(.55,.28,.66,.85),(.12,-.57,.79,.78),(0,.22,.98,.70)]):
            ellipsoid(s,(x+dx,y+height*dy,z+dz),(height*.24*r,height*.28*r,height*.24*r),leaves[j%len(leaves)] if leaves[j%len(leaves)]!='teal' else 'pcb')
    for i,(x,z,h) in enumerate([(3.7,-3.1,3.8),(5.5,4.0,4.3),(8.2,-11,4.8),(7.7,12.4,4.1),(8.0,22,4.5),(9.0,-22,4.6)]):tree(x,z,h,i)
    for z in (-8,7.8,20,-21):
        s.cylinder((9.7,y+1.6,z),.045,3.2,'graphite',sides=8)
        s.box((9.7,y+3.18,z),(.35,.07,.45),'steel',bevel=.014)
        s.box((9.7,y+3.13,z),(.29,.035,.38),'cream',bevel=.008)
    for z in (-7.2,8.6):
        s.box((5.5,y+.46,z),(1.4,.08,.42),'walnut',bevel=.012)
        s.box((5.8,y+.81,z),(1.4,.52,.06),'walnut',bevel=.016)
        for x in (4.98,6.02):s.box((x,y+.22,z),(.08,.44,.10),'graphite')
    def car(x,z,mat):
        s.box((x,y+.34,z),(1.62,.50,3.65),mat,bevel=.09)
        s.box((x,y+.80,z-.12),(1.35,.48,1.92),'darkglass',bevel=.12)
        s.box((x,y+1.06,z-.12),(1.23,.09,1.61),mat,bevel=.035)
        for sx in (-1,1):
            for sz in (-1,1):s.cylinder((x+sx*.75,y+.22,z+sz*1.08),.27,.20,'rubber','x',12)
        for sx in (-1,1):s.box((x+sx*.54,y+.40,z+1.81),(.35,.14,.035),'cream')
    car(16.3,-4.5,'blue');car(13.45,12.5,'silver');car(16.2,-20,'red')
    # Multiple apartment blocks with individual recessed dark windows and projecting sills.
    def block(x,z,depth,width,floors,mat,style):
        h=floors*2.45;front=x-depth*.5
        s.box((x,y+h*.5,z),(depth,h,width),mat,bevel=.025)
        s.box((x,y+h+.13,z),(depth+.24,.26,width+.24),'graphite',bevel=.035)
        s.box((front-.025,y+.36,z),(.10,.72,width+.04),'charcoal')
        cols=int(width/1.82)
        for f in range(floors):
            yy=y+1.28+f*2.45
            for i in range(cols):
                zz=z+(i-(cols-1)*.5)*1.82
                s.box((front-.032,yy,zz),(.058,1.04,1.16),'steel')
                m='amber' if (f*17+i*7+style)%11 in (2,7) else 'darkglass'
                s.box((front-.065,yy,zz),(.018,.91,1.02),m)
                s.box((front-.08,yy,zz),(.012,.93,.047),'label')
                s.box((front-.085,yy-.50,zz),(.18,.065,1.23),'cream')
                if (f+i+style)%5==0 and f>0:
                    s.box((front-.22,yy-.72,zz),(.44,.12,1.45),'silver')
                    for pz in (-.62,.62):s.box((front-.40,yy-.31,zz+pz),(.07,.70,.07),'steel')
                    s.box((front-.42,yy-.02,zz),(.06,.06,1.33),'steel')
        # Side windows make the blocks genuinely three-dimensional from oblique viewpoints.
        for side in (-1,1):
            zz=z+side*(width*.5+.027)
            for f in range(floors):
                yy=y+1.28+f*2.45
                for xx in (x-depth*.27,x+depth*.27):
                    s.box((xx,yy,zz),(1.0,1.0,.055),'steel');s.box((xx,yy,zz+side*.038),(.86,.87,.016),'darkglass')
    block(25,-12.5,7.0,14.4,4,'wall',2)
    block(28,7.5,9.0,12.0,5,'cream',4)
    block(34,24,7.0,12.3,5,'walnut',6)
    block(36,-27,8.0,10.8,6,'wall',8)
    block(46,-1.7,7.2,12.2,6,'steel',5)
    block(51,17,7.0,13.4,5,'wall',7)
    s.save()
    pts=list(s.v);bounds=[(min(p[i] for p in pts),max(p[i] for p in pts)) for i in range(3)]
    print('Exterior bounds:',bounds,'triangles:',len(s.faces))

if __name__=='__main__':
    textile();exterior()
