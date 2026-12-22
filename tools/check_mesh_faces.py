"""Audit authored OBJ assets for overlapping coplanar parallel faces with different atlas materials.
Only positive-area overlaps qualify; triangles sharing an edge are not conflicts.
Usage: python tools/check_mesh_faces.py; no external dependencies."""
from pathlib import Path
from collections import defaultdict, Counter
import math
BASE=Path(__file__).resolve().parents[1]
def cross2(a,b):return a[0]*b[1]-a[1]*b[0]
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def clip(p,a,b):
    if not p:return []
    out=[];d=sub(b,a)
    for i,c in enumerate(p):
        last=p[i-1];t=cross2(d,sub(c,a));q=cross2(d,sub(last,a))
        if (q>=0)!=(t>=0) and abs(q-t)>1e-14:
            v=q/(q-t);out.append(tuple(last[j]+v*(c[j]-last[j]) for j in (0,1)))
        if t>=0:out.append(c)
    return out
def winding(t):return cross2(sub(t[1],t[0]),sub(t[2],t[0]))
def overlaps(a,b):
    if winding(b)<0:b=b[::-1]
    result=a
    for i in range(3):result=clip(result,b[i-1],b[i])
    return abs(sum(cross2(result[i-1],p) for i,p in enumerate(result))*.5)
def audit(path):
    v=[None];uv=[None];groups=defaultdict(list);hits=Counter()
    for line in path.read_text().splitlines():
        bits=line.split()
        if not bits:continue
        if bits[0]=='v':v.append(tuple(map(float,bits[1:4])))
        if bits[0]=='vt':uv.append(tuple(map(float,bits[1:3])))
        if bits[0]!='f':continue
        f=[t.split('/') for t in bits[1:]];pts=[v[int(p[0])] for p in f];aa,bb=sub(pts[1],pts[0]),sub(pts[2],pts[0])
        n=[aa[1]*bb[2]-aa[2]*bb[1],aa[2]*bb[0]-aa[0]*bb[2],aa[0]*bb[1]-aa[1]*bb[0]];ln=math.sqrt(sum(i*i for i in n))
        if ln<1e-10:continue
        n=tuple(i/ln for i in n);dd=sum(x*y for x,y in zip(n,pts[0]))
        k=(*[round(i,5) for i in n],round(dd,6));o=max(range(3),key=lambda j:abs(n[j]));a=[tuple(p[j] for j in range(3) if j!=o) for p in pts]
        lo=[min(p[i] for p in a) for i in range(2)];hi=[max(p[i] for p in a) for i in range(2)];vt=uv[int(f[0][1])];cell=(int(vt[0]*8),int((1-vt[1])*8));gr=groups[k]
        for b,lb,hb,old in gr:
            if cell==old or any(lo[i]>=hb[i]-1e-7 or lb[i]>=hi[i]-1e-7 for i in range(2)):continue
            area=overlaps(a,b)
            if area>1e-7:hits[(k,old,cell)]+=area
        gr.append((a,lo,hi,cell))
    return hits
if __name__=='__main__':
    total=0
    for p in sorted((BASE/'assets/models').glob('*.obj')):
        h=audit(p);total+=len(h)
        if h: print(p.name,len(h),*[f'{k}: {v:.6f}' for k,v in h.most_common(3)])
    print('conflicting material/plane pairs:',total)
    raise SystemExit(1 if total else 0)
