"""Original low-poly office equipment, authored from geometric product silhouettes.

Every asset uses meters in local normalized units, Y up, conventionally faces -Z.
Runtime scales each axis to the equipment's existing simulation footprint.
No downloaded geometry, textures, logos, or manufacturer branding.
"""
from math import cos, sin, pi
from meshkit import Scene


def make(name, fn):
    model = Scene(name)
    fn(model)
    model.save()


def desk(s):
    # Laminated work surface, inset bevel and a thin banded front edge.
    s.box((0,.445,0),(1,.11,1),"walnut",bevel=.025)
    s.box((0,.387,0),(0.96,.024,.96),"charcoal",bevel=.008)
    for x in (-.40,.40):
        for z in (-.38,.38):
            s.box((x,-.03,z),(.075,.84,.075),"graphite",bevel=.012)
            s.box((x,-.465,z),(.14,.07,.14),"rubber",bevel=.012)
    for x in (-.4,.4):
        s.box((x,-.22,0),(.055,.055,.74),"steel",bevel=.008)
    s.box((0,.11,.375),(.79,.48,.045),"graphite",bevel=.012)
    s.box((0,.20,.423),(.69,.04,.06),"steel",bevel=.006)
    s.cylinder((.34,.5009,.34),.043,.005,"black",sides=12)


def rack(s):
    # 19-inch rack cabinet: side panels, perforated uprights and open front.
    for y in (-.465,.465):
        s.box((0,y,0),(1,.07,1),"graphite",bevel=.018)
    for x in (-.46,.46):
        s.box((x,0,.03),(.08,.88,.90),"charcoal",bevel=.012)
        for z in (-.43,.43):
            s.box((x,0,z),(.065,.92,.07),"steel",bevel=.006)
        s.box((x*.92,0,-.415),(.055,.873,.05),"silver")
        for i in range(13):
            y=-.38+i*.063
            s.box((x*.92,y,-.445),(.023,.026,.008),"black")
    s.box((0,0,.465),(.834,.896,.028),"vent",bevel=.004)
    for z in (-.27,.0,.27):
        s.box((0,-.36,z),(.829,.04,.265),"graphite",bevel=.004)
    for y in (-.43,.43):
        for x in (-.37,.37):
            s.cylinder((x,y,-.483),.014,.016,"silver",axis="z",sides=8)
    for x in (-.33,.33):
        s.box((x,-.50,0),(.14,.016,.80),"rubber",bevel=.004)


def monitor(s):
    # Bezel and recessed front screen. Actual screen face is at z=-.49.
    s.box((0,.18,-.405),(.98,.64,.15),"charcoal",bevel=.028)
    s.box((0,.184,-.485),(.89,.535,.02),"darkglass",bevel=.014)
    s.box((0,.184,-.494),(.86,.505,.01),"screen",bevel=.004)
    s.box((0,-.126,-.47),(.91,.028,.016),"graphite",bevel=.006)
    s.box((.395,-.129,-.486),(.055,.01,.006),"cyan")
    for x in (-.19,-.12,-.05,.02,.09,.16,.23):
        s.box((x,.035,-.315),(.038,.018,.014),"vent",bevel=.003)
    s.box((0,.04,-.245),(.28,.29,.12),"graphite",bevel=.02)
    s.box((0,-.23,-.02),(.12,.47,.12),"steel",bevel=.018)
    s.box((0,-.447,.05),(.58,.10,.9),"graphite",bevel=.024)
    s.box((0,-.49,.05),(.52,.02,.82),"rubber",bevel=.006)
    # Back sockets that complement the physical simulation indicators.
    s.box((-.16,-.02,-.31),(.10,.055,.024),"black")
    s.box((.23,-.02,-.31),(.14,.055,.024),"black")
    s.box((.23,-.02,-.292),(.115,.023,.009),"steel")


def port(s,x,y,z,width=.11,height=.3):
    s.box((x,y,z),(width,height,.026),"steel")
    s.box((x,y,z-.017),(width*.80,height*.72,.012),"black")
    for q in (-.2,0,.2):
        s.box((x+q*width,y+height*.19,z-.025),(width*.085,height*.14,.005),"gold")


def switch(s):
    s.box((0,0,0),(1,.84,.95),"graphite",bevel=.025)
    s.box((0,0,-.464),(.98,.76,.028),"charcoal",bevel=.008)
    for i in range(8):
        x=-.40+i*.107
        port(s,x,-.025,-.471,.095,.34)
        s.box((x,.25,-.474),(.046,.065,.012),"cyan" if i%2==0 else "amber")
    for x in (-.48,.48):
        s.box((x,0,-.44),(.018,.92,.12),"steel",bevel=.003)
        for y in (-.3,.3):
            s.cylinder((x,y,-.498),.016,.013,"silver",axis="z",sides=8)
    for n in range(13):
        s.box((-.40+n*.062,.432,.27),(.038,.012,.22),"vent",bevel=.002)
    s.box((.45,.22,-.473),(.04,.04,.02),"cyan")


def router(s):
    s.box((0,0,.02),(.96,.72,.94),"charcoal",bevel=.065)
    s.box((0,-.39,0),(.87,.10,.90),"rubber",bevel=.018)
    s.box((0,-.03,-.4665),(.84,.50,.016),"graphite",bevel=.01)
    for i in range(4):
        x=-.225+i*.14
        port(s,x,-.01,-.470,.12,.32)
        s.box((x,.22,-.476),(.045,.045,.006),"amber" if i==0 else "cyan")
    s.box((-.40,-.02,-.476),(.07,.18,.014),"blue")
    for x in (-.41,.4):
        s.cylinder((x,.395,.37),.038,.20,"graphite",sides=10)
        s.box((x,.43,.365),(.065,.10,.03),"silver",bevel=.005)
    for i in range(13):
        s.box((-.33+i*.055,.368,.04),(.028,.016,.43),"vent",bevel=.003)
    s.box((.35,.372,-.29),(.14,.015,.11),"darkglass",bevel=.01)


def server(s):
    # Managed rack server, dual bay faces and removable handles.
    s.box((0,0,.027),(1,.88,.936),"graphite",bevel=.018)
    s.box((0,0,-.470),(.96,.82,.026),"steel",bevel=.007)
    for i in range(4):
        x=-.35+i*.19
        s.box((x,-.03,-.481),(.168,.56,.008),"charcoal",bevel=.006)
        s.box((x,.02,-.484),(.125,.082,.005),"silver",bevel=.004)
        s.box((x,-.225,-.484),(.09,.055,.005),"blue")
        for j in range(4):
            s.box((x-.052+j*.034,.20,-.486),(.019,.087,.004),"vent")
    s.box((.41,0,-.4825),(.12,.61,.006),"black",bevel=.003)
    for y in (.22,.1,-.02):
        s.cylinder((.414,y,-.486),.023,.008,"cyan" if y>0 else "amber",axis="z",sides=8)
    for x in (-.48,.48):
        s.box((x,0,-.47),(.025,.9,.06),"steel")
        s.cylinder((x,.30,-.490),.013,.018,"silver",axis="z",sides=8)
        s.cylinder((x,-.30,-.490),.013,.018,"silver",axis="z",sides=8)


def box(s):
    # Corrugated packing box with folded flaps, two tape bands and generic label.
    s.box((0,0,0),(1,.98,.982),"cardboard",bevel=.018)
    s.box((0,.492,0),(.095,.012,.998),"tape",bevel=.003)
    s.box((0,-.492,0),(.095,.012,.998),"tape")
    for z in (-.494,.494):
        s.box((0,.22,z),(.095,.55,.009),"tape")
    s.box((-.28,.13,-.496),(.30,.22,.006),"cream",bevel=.004)
    for i in range(6):
        w=.009 if i%2==0 else .015
        s.box((-.39+i*.039,.08,-.498),(w,.085,.003),"black")
    s.box((.29,-.25,-.498),(.22,.11,.004),"walnut")
    for x in (-.25,.25):
        s.box((x,.488,0),(.005,.007,.94),"walnut")


def keyboard(s):
    # Tenkeyless board: broad deck, individual caps and asymmetric space bar.
    s.box((0,-.06,0),(1,.82,1),"graphite",bevel=.045)
    s.box((0,-.477,0),(.91,.046,.88),"rubber",bevel=.012)
    x0=-.43
    for row in range(4):
        cols=14 if row<2 else 13
        for col in range(cols):
            x=x0+col*.064
            z=-.25+row*.175
            s.box((x,.407,z),(.054,.18,.125),"charcoal")
    for x,w in ((-.40,.10),(-.28,.10),(-.17,.085),(.06,.32),(.31,.09),(.43,.11)):
        s.box((x,.405,-.422),(w,.18,.12),"charcoal")
    s.box((.39,.38,.38),(.07,.02,.07),"cyan")
    s.box((.29,.38,.38),(.07,.02,.07),"amber")


def mouse(s):
    # Two-part shell and scroll wheel. Nested bevel shapes avoid a block look.
    s.box((0,-.25,.025),(.88,.5,.95),"graphite",bevel=.16)
    s.box((0,.04,.10),(.91,.56,.77),"charcoal",bevel=.14)
    s.box((-.215,.21,-.205),(.425,.35,.48),"graphite",bevel=.07)
    s.box(( .215,.21,-.205),(.425,.35,.48),"graphite",bevel=.07)
    s.box((0,.22,-.19),(.045,.026,.43),"black",bevel=.005)
    s.cylinder((0,.38,-.16),.12,.10,"rubber",axis="x",sides=12)
    s.box((0,.19,.15),(.07,.035,.15),"cyan",bevel=.01)
    s.box((0,-.43,-.10),(.25,.12,.28),"black",bevel=.035)


def chair(s):
    # Office swivel chair, five casters, padded seat and curved-looking back.
    s.cylinder((0,-.2,0),.065,.44,"steel",sides=12)
    s.cylinder((0,-.345,0),.11,.16,"graphite",sides=12)
    for i in range(5):
        a=2*pi*i/5
        x,z=.40*cos(a),.40*sin(a)
        s.bar((0,-.355,0),(x,-.42,z),.045,"graphite",sides=8)
        s.cylinder((x,-.453,z),.047,.09,"rubber",axis="x",sides=10)
    s.box((0,-.008,-.03),(.82,.12,.82),"charcoal",bevel=.06)
    s.box((0,.275,.365),(.79,.45,.16),"graphite",bevel=.07)
    s.box((0,.275,.28),(.72,.40,.10),"blue",bevel=.045)
    s.box((0,.02,.37),(.16,.18,.13),"steel",bevel=.015)
    for x in (-.45,.45):
        s.bar((x,-.03,.10),(x,.13,.12),.030,"steel")
        s.box((x,.15,-.035),(.10,.06,.47),"charcoal",bevel=.02)


def socket(s):
    # Generic European-style outlet, no logo. Face -Z, wall mounting +Z.
    s.box((0,0,.03),(.98,.98,.91),"cream",bevel=.09)
    s.box((0,0,-.419),(.75,.75,.095),"plastic",bevel=.075)
    s.cylinder((0,0,-.465),.30,.025,"charcoal",axis="z",sides=24)
    s.cylinder((0,0,-.477),.265,.015,"cream",axis="z",sides=24)
    for x in (-.125,.125):
        s.cylinder((x,0,-.490),.052,.018,"black",axis="z",sides=12)
    for y in(-.22,.22):
        s.box((0,y,-.490),(.095,.048,.02),"steel",bevel=.012)
    s.cylinder((.37,.37,-.43),.022,.03,"silver",axis="z",sides=8)


def plug_ac(s):
    # Plug with two rounded pins and strain relief on the rear.
    s.box((0,0,.13),(.88,.78,.62),"charcoal",bevel=.10)
    s.cylinder((0,0,.415),.18,.16,"rubber",axis="z",sides=12)
    for x in (-.24,.24):
        s.cylinder((x,0,-.34),.08,.32,"silver",axis="z",sides=12)
        s.cylinder((x,0,-.19),.084,.07,"black",axis="z",sides=12)
    for i in range(3):
        s.box((0,0,.33+i*.05),(.37-i*.04,.32-i*.04,.015),"rubber",bevel=.006)


def plug_iec(s):
    # Appliance end: shrouded, keyed rectangular connector, not another wall plug.
    s.box((0,0,.10),(.91,.78,.62),"charcoal",bevel=.09)
    s.box((0,.027,-.25),(.80,.62,.48),"black",bevel=.11)
    for x,y in ((-.23,-.08),(0,.14),(.23,-.08)):
        s.box((x,y,-.485),(.108,.20,.02),"vent",bevel=.01)
    for k in range(4):
        s.cylinder((0,0,.30+k*.042),.21-k*.012,.065,"rubber",axis="z",sides=10)

def plug_hdmi(s):
    s.box((0,0,.18),(.94,.82,.61),"graphite",bevel=.08)
    s.box((0,0,-.265),(.76,.56,.46),"steel",bevel=.05)
    s.box((0,0,-.482),(.64,.40,.013),"black",bevel=.03)
    for i in range(9):
        x=-.26+i*.065
        s.box((x,.13,-.491),(.018,.04,.015),"gold")
        s.box((x,-.13,-.491),(.018,.04,.015),"gold")
    s.box((0,0,.44),(.40,.37,.11),"rubber",bevel=.03)


def plug_eth(s):
    s.box((0,0,.13),(.94,.72,.72),"cyan",bevel=.08)
    s.box((0,.035,-.32),(.77,.70,.34),"plastic",bevel=.032)
    s.box((0,.39,-.18),(.25,.17,.42),"charcoal",bevel=.02)
    for i in range(8):
        x=-.27+i*.076
        s.box((x,.21,-.487),(.042,.18,.024),"gold")
    s.box((0,-.05,.45),(.45,.46,.10),"rubber",bevel=.03)


def cable_coil(s):
    # Compact curled cable: closed loops plus two short connector leads.
    for layer in range(3):
        y=-.34+layer*.28
        for i in range(16):
            a=2*pi*i/16; b=2*pi*(i+1)/16
            r=.41-layer*.03
            s.bar((r*cos(a),y,r*sin(a)),(r*cos(b),y,r*sin(b)),.065,"black",sides=6)
    s.box((.32,.40,.04),(.18,.16,.29),"graphite",bevel=.025)
    s.box((.32,.40,-.13),(.13,.11,.09),"steel",bevel=.008)
    s.box((-.28,.37,-.05),(.18,.19,.25),"charcoal",bevel=.025)
    s.box((-.28,.37,-.20),(.13,.10,.09),"gold",bevel=.006)


def light(s):
    # Slim suspended rectangular luminaire.
    s.box((0,.14,0),(1,.72,.98),"white",bevel=.05)
    s.box((0,-.32,0),(.91,.25,.90),"silver",bevel=.022)
    s.box((0,-.465,0),(.86,.07,.84),"cream",bevel=.025)
    for x in (-.435,.435):
        s.box((x,-.27,0),(.035,.18,.82),"graphite",bevel=.005)
    for z in (-.35,.35):
        s.box((0,.473,z),(.65,.08,.08),"steel",bevel=.01)


def door(s):
    s.box((0,0,0),(1,1,.76),"walnut",bevel=.022)
    for x in (-.456,.456):
        s.box((x,0,-.385),(.05,.96,.08),"graphite",bevel=.008)
    for y in (-.46,.46):
        s.box((0,y,-.385),(.89,.065,.08),"graphite",bevel=.008)
    for y,h in ((.215,.39),(-.22,.38)):
        s.box((0,y,-.405),(.72,h,.035),"cream",bevel=.015)
        s.box((0,y,-.426),(.665,h-.055,.015),"walnut",bevel=.012)
    s.box((.36,-.045,-.452),(.065,.13,.045),"steel",bevel=.012)
    s.box((.29,-.045,-.475),(.16,.035,.05),"silver",bevel=.013)


def whiteboard(s):
    s.box((0,0,.01),(1,.98,.88),"silver",bevel=.022)
    s.box((0,.005,-.458),(.95,.90,.055),"white",bevel=.006)
    s.box((0,-.465,-.450),(.84,.065,.10),"graphite",bevel=.012)
    for x,c in ((-.27,"blue"),(-.16,"amber"),(-.05,"black")):
        s.cylinder((x,-.417,-.472),.016,.087,c,axis="x",sides=8)
    s.box((.31,-.417,-.475),(.11,.048,.035),"graphite",bevel=.008)
    for x in (-.47,.47):
        for y in (-.46,.46):
            s.cylinder((x,y,-.475),.011,.020,"steel",axis="z",sides=8)


def heater(s):
    # Wall radiator with individual pressed-steel fins.
    s.box((0,0,.17),(.97,.88,.65),"cream",bevel=.025)
    for i in range(9):
        x=-.43+i*.108
        s.box((x,0,-.12),(.071,.86,.72),"white",bevel=.026)
        s.box((x,.39,-.11),(.066,.06,.60),"silver",bevel=.009)
    s.box((0,-.47,.13),(.88,.06,.63),"steel",bevel=.008)
    s.cylinder((.46,.32,.13),.058,.08,"silver",axis="x",sides=12)
    s.cylinder((.493,.32,.13),.072,.022,"plastic",axis="x",sides=12)


def laptop(s):
    # Open terminal laptop: keyboard deck front -Z, display upright rear +Z.
    s.box((0,-.395,-.09),(.98,.18,.82),"graphite",bevel=.045)
    s.box((0,-.298,-.09),(.92,.018,.76),"steel",bevel=.014)
    for row in range(4):
        for col in range(11):
            s.box((-.39+col*.078,-.278,-.02+row*.073),(.064,.021,.058),"charcoal")
    s.box((0,-.275,-.314),(.26,.021,.22),"darkglass",bevel=.018)
    s.cylinder((0,-.27,.32),.036,.76,"graphite",axis="x",sides=12)
    s.box((0,.12,.39),(.98,.73,.19),"charcoal",bevel=.027)
    s.box((0,.12,.285),(.90,.64,.027),"screen",bevel=.014)
    s.cylinder((0,.456,.279),.010,.012,"black",axis="z",sides=8)
    for z in (-.35,.22):
        s.box((-.457,-.49,z),(.07,.017,.09),"rubber",bevel=.006)
        s.box((.457,-.49,z),(.07,.017,.09),"rubber",bevel=.006)


def printer(s):
    # Desktop laser printer, stepped paper cassette, output tray and control panel.
    s.box((0,-.17,.045),(.99,.62,.91),"cream",bevel=.055)
    s.box((0,.22,.108),(.96,.54,.78),"white",bevel=.06)
    s.box((0,-.17,-.417),(.87,.41,.13),"graphite",bevel=.02)
    s.box((0,-.18,-.483),(.75,.24,.033),"charcoal",bevel=.014)
    s.box((0,-.23,-.497),(.27,.045,.006),"silver",bevel=.006)
    s.box((0,.07,-.296),(.83,.13,.19),"vent",bevel=.018)
    s.box((0,.045,-.36),(.73,.046,.27),"black",bevel=.008)
    s.box((0,.483,.064),(.70,.034,.57),"charcoal",bevel=.018)
    s.box((0,.495,.07),(.61,.02,.49),"white")
    s.box((.32,.37,-.298),(.24,.12,.11),"graphite",bevel=.014)
    s.box((.29,.377,-.354),(.10,.055,.008),"screen",bevel=.003)
    s.cylinder((.40,.376,-.354),.022,.008,"cyan",axis="z",sides=10)
    for i in range(7):
        s.box((.497,-.08+i*.043,.19),(.006,.025,.34),"vent")
        s.box((-.497,-.08+i*.043,.19),(.006,.025,.34),"vent")
    for x in (-.37,.37):
        s.box((x,-.486,.08),(.12,.028,.70),"rubber",bevel=.008)


def plant(s):
    # Five-stem geometric desk plant; muted colors are part of the shared atlas.
    s.cylinder((0,-.315,0),.33,.36,"walnut",sides=12)
    s.cylinder((0,-.145,0),.36,.055,"cream",sides=12)
    s.cylinder((0,-.116,0),.30,.012,"black",sides=12)
    for i in range(6):
        a=2*pi*i/6
        x,z=.27*cos(a),.27*sin(a)
        y=.29+(i%3)*.035
        s.bar((0,-.10,0),(x,y,z),.026,"green",sides=6)
        for j in range(2):
            t=.48+j*.30
            sx,sz=x*t,z*t
            ey=y*t
            s.bar((sx,ey,sz),(sx+.13*cos(a+.8+j),ey+.10,sz+.13*sin(a+.8+j)),.05,"pcb",sides=5)
        s.bar((x,y-.02,z),(x*.95,y+.12,z*.95),.05,"trace",sides=6)

if __name__ == "__main__":
    for key, fn in (
        ("desk",desk),("rack",rack),("monitor",monitor),("switch",switch),
        ("router",router),("box",box),("keyboard",keyboard),("mouse",mouse),
        ("chair",chair),("socket",socket),("plug_ac",plug_ac),("plug_iec",plug_iec),("plug_hdmi",plug_hdmi),
        ("plug_eth",plug_eth),("cable_coil",cable_coil),("light",light),("door",door),
        ("whiteboard",whiteboard),("heater",heater),("server",server),("laptop",laptop),
        ("printer",printer),("plant",plant),
    ):
        make(key,fn)
