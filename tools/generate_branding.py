"""Original SysAdmin TechnoLab mark. Reproducible supersampled transparent icon.

A server chassis with two status bays and a simple three-node Ethernet trace.
No stock assets, brand logotypes, platform glyphs or third-party artwork.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageOps

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/"assets"/"branding"
S=4
N=256
im=Image.new("RGBA",(N*S,N*S),(0,0,0,0))
d=ImageDraw.Draw(im)
def rr(x0,y0,x1,y1,r,c):
    d.rounded_rectangle(tuple(round(i*S) for i in (x0,y0,x1,y1)), radius=round(r*S), fill=c)
def poly(points,col):
    d.polygon([(round(x*S),round(y*S)) for x,y in points],fill=col)
def line(points,col,width):
    d.line([(round(x*S),round(y*S)) for x,y in points],fill=col,width=round(width*S),joint="curve")
def ellipse(cx,cy,r,col):
    d.ellipse(tuple(round(i*S) for i in (cx-r,cy-r,cx+r,cy+r)),fill=col)
# Industrial rounded-square carrier. Outer dark rim keeps the icon visible against light taskbars.
rr(4,4,252,252,52,(9,16,19,255))
rr(10,10,246,246,46,(58,111,109,255))
rr(14,14,242,242,42,(17,31,35,255))
# Soft top-left graphite highlight clipped to interior.
mask=Image.new("L",im.size,0); md=ImageDraw.Draw(mask)
md.rounded_rectangle((14*S,14*S,242*S,242*S), radius=42*S, fill=255)
gradient=Image.new("RGBA",im.size,(0,0,0,0)); gd=ImageDraw.Draw(gradient)
for y in range(14*S,242*S):
    f=(y-14*S)/(228*S)
    col=(round(36-18*f),round(62-32*f),round(65-29*f),255)
    gd.line((14*S,y,242*S,y),fill=col)
gradient.putalpha(mask); im.alpha_composite(gradient); d=ImageDraw.Draw(im)
# Two intentionally quiet engraved routing lines.
line([(24,166),(41,166),(41,215),(103,215)],(36,71,72,255),2)
line([(150,43),(210,43),(210,83)],(36,71,72,255),2)
# Chassis, forward face and lighter top/right bevel; bold readable at 16 px.
rr(50,41,156,217,14,(8,20,23,255))
poly([(151,45),(169,57),(169,202),(153,216),(153,57)],(45,76,77,255))
rr(49,39,154,215,13,(130,213,196,255))
rr(56,46,147,208,9,(22,44,48,255))
# Front status bars, recognizable even at tiny sizes.
rr(67,66,136,102,7,(42,77,80,255))
rr(67,109,136,145,7,(42,77,80,255))
rr(72,73,109,80,3,(161,213,202,255))
rr(72,116,109,123,3,(161,213,202,255))
for y in (91,134):
    ellipse(125,y,5,(233,174,88,255))
# Distinct recessed Ethernet port on front.
rr(72,160,130,194,6,(12,25,30,255))
rr(80,165,122,189,4,(75,137,135,255))
for x in range(84,120,7):
    rr(x,167,x+3,175,1,(221,191,112,255))
# Ethernet line emerges from port and ends at two terminal nodes.
line([(130,178),(182,178),(182,117),(203,117)],(13,25,28,255),14)
line([(130,178),(182,178),(182,117),(203,117)],(124,220,199,255),7)
line([(182,178),(203,178)],(124,220,199,255),7)
ellipse(211,117,13,(13,25,28,255)); ellipse(211,117,8,(124,220,199,255))
ellipse(211,178,13,(13,25,28,255)); ellipse(211,178,8,(238,178,87,255))
# A small front-metal light, not a text glyph.
rr(65,49,135,54,2,(179,231,215,255))

OUT.mkdir(parents=True,exist_ok=True)
base=im.resize((256,256),Image.Resampling.LANCZOS)
sizes=(16,24,32,48,64,128,256)
for size in sizes:
    base.resize((size,size),Image.Resampling.LANCZOS).save(OUT/f"app_icon_{size}.png")
base.save(OUT/"sao.ico",format="ICO",sizes=[(x,x) for x in sizes])
print("Generated 7 icon sizes and multi-image ICO")
