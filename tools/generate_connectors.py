"""Original recessed female appliance inlets, face -Z, scale at socket contact."""
from meshkit import Scene

def rim(s, w, h, outer="graphite"):
    # A shallow visible recess overlays the solid appliance mesh; the dark base and terminals
    # are behind the lip, so a connected plug's nose seats in the recess.
    left=(1-w)/2
    top=(1-h)/2
    for x in (-.5+left/2,.5-left/2):
        s.box((x,0,0),(left,1,.98),outer,bevel=.014)
    for y in (-.5+top/2,.5-top/2):
        s.box((0,y,0),(w,top,.98),outer,bevel=.014)
    s.box((0,0,-.36),(w,h,.08),"black",bevel=.008)

def iec():
    s=Scene("receptacle_iec")
    rim(s,.78,.70,"graphite")
    # Three conducting blades are inside the appliance inlet, not on its lip.
    for x,y in ((-.23,-.15),(.23,-.15),(0,.17)):
        s.box((x,y,-.432),(.065,.16,.06),"silver",bevel=.008)
    for x in (-.45,.45):
        s.box((x,0,-.497),(.055,.16,.006),"steel",bevel=.004)
    s.save()

def hdmi():
    s=Scene("receptacle_hdmi")
    rim(s,.82,.62,"steel")
    # The dark shallow cavity exposes a central insulator and two contact rows.
    s.box((0,0,-.416),(.67,.16,.06),"plastic",bevel=.007)
    for i in range(9):
        x=-.286+i*.0715
        s.box((x,.093,-.438),(.024,.028,.055),"gold")
        s.box((x,-.093,-.438),(.024,.028,.055),"gold")
    s.save()

if __name__=="__main__":
    iec();hdmi()
