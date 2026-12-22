"""Original procedural mesh authoring toolkit. Runtime uses shipped OBJ meshes, not Python.
One named object, one textured draw per mesh. Primitives share positions/UVs/normals.
Call python tools/meshkit.py once to regenerate the shared 512 x 512 material atlas.
"""
from pathlib import Path
from math import sqrt,sin,cos,pi
from itertools import product
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'assets'/'models'
PALETTE={
'graphite':(65,75,84),'charcoal':(49,56,60),'steel':(119,139,145),'silver':(177,190,195),
'black':(34,39,45),'vent':(49,57,59),'pcb':(36,103,87),'trace':(103,159,118),
'copper':(181,113,74),'gold':(199,166,92),'plastic':(133,143,145),'white':(217,222,215),
'cyan':(69,189,183),'blue':(71,112,150),'amber':(224,158,78),'rubber':(48,52,55),
'cream':(203,196,172),'walnut':(145,104,75),'cardboard':(184,143,98),'tape':(216,184,127),
'darkglass':(40,56,66),'screen':(52,88,103),'wall':(162,170,165),'floor':(102,116,122),
'orange':(204,109,66),'red':(179,79,75),'green':(78,141,83),'label':(205,209,196),
'tile_a':(116,129,130),'tile_b':(119,132,132),'tile_c':(113,126,126),'rug':(82,106,103),'rug_edge':(141,150,129),

}
def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def scale(a,f):return tuple(x*f for x in a)
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def unit(a):
    n=sqrt(dot(a,a))
    return scale(a,1/n) if n>1e-10 else (0,1,0)
def atlasuv(mat,s,t):
    i=list(PALETTE).index(mat);x=i%8;y=i//8
    # OBJ Y origin is bottom; raylib's OBJ reader flips V before upload.
    return ((x+(4+min(max(s,0),1)*56)/64)/8,1-(y+(4+min(max(t,0),1)*56)/64)/8)
class Scene:
    def __init__(self,name):
        self.name=name;self.v={};self.vt={};self.vn={};self.faces=[]
    def _index(self,table,p):
        p=tuple(round(x,6) for x in p)
        if p not in table:table[p]=len(table)+1
        return table[p]
    def face(self,points,mat,outward=None,normals=None):
        pts=list(points)
        if len(pts)<3:return self
        n=unit(cross(sub(pts[1],pts[0]),sub(pts[2],pts[0])))
        if outward is not None and dot(n,outward)<0:
            pts.reverse();n=scale(n,-1)
            if normals is not None:normals=list(reversed(normals))
        top=max(range(3),key=lambda j:abs(n[j]))
        axes=([2,1],[0,2],[0,1])[top]
        a=[p[axes[0]] for p in pts];b=[-p[axes[1]] for p in pts]
        da=max(max(a)-min(a),1e-7);db=max(max(b)-min(b),1e-7)
        ids=[(self._index(self.v,p),self._index(self.vt,atlasuv(mat,(a[j]-min(a))/da,(b[j]-min(b))/db)),self._index(self.vn,normals[j] if normals is not None else n)) for j,p in enumerate(pts)]
        for j in range(1,len(ids)-1):self.faces.append((ids[0],ids[j],ids[j+1]))
        return self
    def box(self,center,dims,mat,bevel=0):
        c=tuple(center);h=[abs(v)/2 for v in dims];d=min(max(bevel,0),min(h)*.75)
        def local(v):return add(c,v)
        for k in range(3):
            i=(k+1)%3;j=(k+2)%3
            for sign in (-1,1):
                pts=[]
                for si,sj in ((-1,-1),(1,-1),(1,1),(-1,1)):
                    v=[0,0,0];v[k]=sign*h[k];v[i]=si*(h[i]-d);v[j]=sj*(h[j]-d);pts.append(local(v))
                o=[0,0,0];o[k]=sign;self.face(pts,mat,o)
        if d<=0:return self
        for k in range(3):
            i=(k+1)%3;j=(k+2)%3
            for si,sj in product((-1,1),repeat=2):
                pts=[]
                for sk,t in ((-1,0),(1,0),(1,1),(-1,1)):
                    p=[0,0,0];p[k]=sk*(h[k]-d);p[i]=si*(h[i]-(d if t else 0));p[j]=sj*(h[j]-(0 if t else d));pts.append(local(p))
                o=[0,0,0];o[i]=si;o[j]=sj;self.face(pts,mat,o)
        for signs in product((-1,1),repeat=3):
            pts=[local(tuple(s*(v-(0 if j==k else d)) for j,(s,v) in enumerate(zip(signs,h)))) for k in range(3)]
            self.face(pts,mat,signs)
        return self
    def bar(self,a,b,r,mat,sides=8):
        axis=unit(sub(b,a));ref=(0,1,0) if abs(axis[1])<.9 else (0,0,1)
        v=unit(cross(axis,ref));w=cross(axis,v);sides=max(3,int(sides))
        ns=[add(scale(v,cos(2*pi*i/sides)),scale(w,sin(2*pi*i/sides))) for i in range(sides)]
        lo=[add(a,scale(n,r)) for n in ns];hi=[add(b,scale(n,r)) for n in ns]
        self.face(lo,mat,scale(axis,-1));self.face(hi,mat,axis)
        for i in range(sides):
            j=(i+1)%sides
            self.face((lo[i],lo[j],hi[j],hi[i]),mat,add(ns[i],ns[j]),(ns[i],ns[j],ns[j],ns[i]))
        return self
    def cylinder(self,center,radius,height,mat,axis='y',sides=16):
        n={'x':(1,0,0),'y':(0,1,0),'z':(0,0,1)}[axis] if isinstance(axis,str) else unit(axis)
        return self.bar(sub(center,scale(n,height/2)),add(center,scale(n,height/2)),radius,mat,sides)
    def save(self):
        OUT.mkdir(parents=True,exist_ok=True)
        def num(x):return ('%.6f'%x).rstrip('0').rstrip('.') if abs(x)>0.0000005 else '0'
        lines=['# SysAdmin Lab | original mesh; generator in tools/','o '+self.name]
        for tag,table in [('v',self.v),('vt',self.vt),('vn',self.vn)]:lines.extend(tag+' '+' '.join(map(num,row)) for row in table)
        lines.extend('f '+' '.join('%d/%d/%d'%v for v in f) for f in self.faces)
        (OUT/(self.name+'.obj')).write_text('\n'.join(lines)+'\n',encoding='ascii')
        return self

def make_atlas():
    import random
    from PIL import Image
    rng=random.Random(3107)
    im=Image.new('RGB',(512,512),(40,47,50))
    pix=im.load()
    for i,(name,base) in enumerate(PALETTE.items()):
        for y in range(64):
            for x in range(64):
                n=rng.uniform(-2,2)
                if name in ('steel','silver','copper','gold'):n+=2.6*sin(y*2.7)+1.4*cos(y*.24+x*.02)
                if name=='walnut':n+=4.2*cos(y*.55+sin(x*.07))+3*sin(y*.15+cos(x*.08))
                if name in ('cardboard','tape','wall','floor'):n+=1.3*sin(y*1.6)+rng.uniform(-1.5,1.5)
                if name=='pcb':n+=1.8*cos((x+y)*.5)
                if name=='vent' and (x%8 in (2,3,4) and y%8 in (2,3,4)):n-=11
                if name in ('darkglass','screen'):n+=4*(1-y/63)+2*cos((x+y)*.045)
                pix[(i%8)*64+x,(i//8)*64+y]=tuple(round(max(0,min(255,c+n))) for c in base)
    OUT.mkdir(parents=True,exist_ok=True);im.save(OUT/'materials.png',optimize=True)
if __name__=='__main__':make_atlas()
