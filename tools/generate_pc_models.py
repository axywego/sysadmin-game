"""Original SysAdmin case and component assets, generated from geometry only.

All coordinates are local Y-up. Standard tower front = -Z, rear I/O = +Z.
The horizontal bench variants have a separate lid and match service hitboxes.
Generator has no downloads, dependencies or stochastic effects.
"""
from math import cos, sin, tau, pi
from meshkit import Scene


def box(s, p, d, m, bevel=0):
    s.box(p, d, m, bevel=bevel)


def cyl(s, p, r, h, m, axis='y', sides=16):
    s.cylinder(p, r, h, m, axis=axis, sides=sides)


def bar(s, a, b, r, m, sides=6):
    s.bar(a, b, r, m, sides=sides)


def ring(s, center, r, tube, mat, axis='y', segments=28):
    x, y, z = center
    def point(a):
        c, q = cos(a)*r, sin(a)*r
        if axis == 'z': return x+c, y+q, z
        if axis == 'x': return x, y+c, z+q
        return x+c, y, z+q
    for i in range(segments):
        bar(s, point(tau*i/segments), point(tau*(i+1)/segments), tube, mat)


def fan(s, center, r, axis='y', mat='graphite'):
    x,y,z=center
    cyl(s,center,r,.021,'vent',axis,32)
    ring(s,center,r*.89,.009,'steel',axis,32)
    def pt(t, rr, shift=.016):
        a,b=rr*cos(t),rr*sin(t)
        if axis=='z': return (x+a,y+b,z+shift)
        if axis=='x': return (x+shift,y+a,z+b)
        return (x+a,y+shift,z+b)
    for i in range(9):
        t=tau*i/9
        bar(s,pt(t,.23*r),pt(t+.49,.78*r),r*.115,mat,6)
    cyl(s,pt(0,0,.022),r*.24,.025,'charcoal',axis,24)
    cyl(s,pt(0,0,.038),r*.10,.009,'silver',axis,12)


def tower(name, open_side):
    s=Scene(name)
    # Full chassis floor, roof and edges around the open interior.
    box(s,(0,-.466,0),(.92,.068,.92),'graphite',.01)
    box(s,(0,.466,0),(.92,.068,.92),'graphite',.012)
    for x in (-.441,.441):
        for z in (-.441,.441): box(s,(x,0,z),(.062,.91,.062),'graphite',.008)
    for z in (-.452,.452):
        box(s,(0,-.43,z),(.85,.055,.028),'steel')
        box(s,(0,.43,z),(.85,.055,.028),'steel')
    box(s,(-.448,0,0),(.025,.88,.84),'charcoal',.004)
    # Motherboard mounting tray behind the opening, with captive spacers.
    box(s,(-.405,.08,.08),(.024,.68,.67),'steel')
    for yy in (-.21,.04,.29,.39):
        for z in (-.21,.15,.33): cyl(s,(-.383,yy,z),.015,.022,'gold','x',10)
    # PSU shroud and lower opening channel.
    box(s,(0,-.34,.04),(.78,.15,.76),'charcoal',.009)
    for i in range(8): box(s,(.398,-.34,-.27+i*.075),(.008,.028,.052),'vent')
    # Distinct bevelled front bezel, mesh grille, separate switch+I/O cluster.
    box(s,(0,0,-.482),(.87,.86,.036),'charcoal',.012)
    box(s,(0,.019,-.504),(.70,.65,.013),'vent',.002)
    for i in range(22): box(s,(0,-.278+i*.027,-.514),(.62,.010,.008),'graphite')
    for y in (-.30,.33): box(s,(0,y,-.519),(.70,.025,.009),'steel')
    for x in (-.39,.39): box(s,(x,.03,-.507),(.018,.71,.011),'cyan')
    box(s,(0,.388,-.516),(.49,.061,.014),'black')
    cyl(s,(-.174,.388,-.529),.027,.018,'silver','z',20)
    cyl(s,(-.174,.388,-.542),.011,.010,'cyan','z',12)
    for x in (-.065,.038):
        box(s,(x,.388,-.529),(.074,.035,.012),'silver'); box(s,(x,.388,-.537),(.059,.021,.008),'black')
        box(s,(x,.381,-.542),(.051,.004,.004),'blue')
    cyl(s,(.140,.388,-.529),.014,.016,'black','z',12)
    # Rear steel plate and distinct IO, exhaust fan and expansion covers.
    box(s,(0,0,.466),(.84,.86,.032),'steel',.003)
    box(s,(-.269,.212,.487),(.25,.36,.017),'silver')
    for k in range(4):
        y=.332-k*.071
        box(s,(-.316,y,.504),(.11,.047,.021),'black')
        box(s,(-.315,y-.007,.516),(.082,.010,.007),'blue' if k<2 else 'gold')
    box(s,(-.187,.182,.503),(.092,.092,.026),'black')
    for y in (.072,.016): cyl(s,(-.20,y,.509),.018,.02,'plastic','z',12)
    fan(s,(.165,.245,.502),.183,'z')
    for y in (-.02,-.076,-.132,-.188,-.244):
        box(s,(0,y,.5),(.74,.041,.018),'graphite')
        for x in (-.285,-.13,.025,.18,.335): box(s,(x,y,.514),(.092,.009,.006),'vent')
        cyl(s,(-.391,y,.513),.010,.012,'silver','z',9)
    box(s,(.13,-.365,.503),(.25,.105,.018),'black')
    for x in (.035,.125,.215): box(s,(x,-.365,.516),(.048,.014,.006),'silver')
    box(s,(-.23,-.365,.502),(.17,.089,.027),'black')
    box(s,(-.23,-.367,.518),(.12,.057,.006),'plastic')
    for x in (-.30,.30):
        for z in (-.31,.31): box(s,(x,-.514,z),(.16,.035,.145),'rubber',.007)
    if not open_side:
        # Dark tinted side panel bounded by narrow dark steel rails and recessed bolts.
        box(s,(.451,0,0),(.024,.835,.825),'darkglass',.004)
        for y in (-.42,.42): box(s,(.471,y,0),(.018,.037,.86),'graphite')
        for z in (-.42,.42): box(s,(.471,0,z),(.018,.86,.027),'graphite')
        for y in (-.375,.375):
            for z in (-.37,.37): cyl(s,(.487,y,z),.020,.016,'silver','x',12)
    else:
        # Open tower shows actual cavity and structural ribs, not a hollow cube façade.
        for yy in (-.2,.18,.39): box(s,(-.36,yy,0),(.02,.028,.75),'graphite')
        box(s,(.30,.383,-.16),(.23,.044,.32),'steel')
        for k in range(6): box(s,(.30,.407,-.27+k*.043),(.19,.012,.014),'vent')
    s.save()


def lid(name, plane):
    # Panel variant generated in its own local orientation for actual physical placement.
    s=Scene(name)
    if plane=='x':
        def p(a,b,h=0): return (h,a,b)
        def d(a,b,h): return (h,a,b)
        axis='x'
    elif plane=='z':
        def p(a,b,h=0): return (a,b,h)
        def d(a,b,h): return (a,b,h)
        axis='z'
    else:
        def p(a,b,h=0): return (a,h,b)
        def d(a,b,h): return (a,h,b)
        axis='y'
    box(s,p(0,0),d(.92,.92,.032),'graphite',.008)
    box(s,p(-.05,0,.018),d(.69,.75,.010),'darkglass',.003)
    for a in (-.43,.43): box(s,p(a,0,.026),d(.034,.88,.014),'steel')
    for b in (-.43,.43): box(s,p(0,b,.026),d(.88,.028,.014),'steel')
    for k in range(11): box(s,p(.346,-.29+k*.055,.027),d(.075,.019,.009),'vent')
    for a in (-.40,.40):
        for b in (-.39,.39):
            cyl(s,p(a,b,.034),.018,.014,'silver',axis,12)
            box(s,p(a,b,.042),d(.020,.004,.004),'black')
    box(s,p(-.16,.41,.033),d(.18,.020,.013),'graphite')
    s.save()


def bench_case():
    s=Scene('bench_open')
    # Horizontal steel chassis, floor bottom and wall flanges. Empty cavity remains visible.
    box(s,(0,-.412,0),(.96,.10,.95),'charcoal',.006)
    for x in (-.467,.467):
        box(s,(x,-.007,0),(.049,.79,.96),'steel',.004)
        box(s,(x,.405,0),(.073,.064,.969),'graphite',.004)
    for z in (-.467,.467):
        box(s,(0,-.007,z),(.94,.79,.049),'steel',.004)
        box(s,(0,.405,z),(.944,.064,.072),'graphite',.004)
    for x in (-.42,.42):
        for z in (-.41,.41):
            cyl(s,(x,-.325,z),.024,.08,'silver','y',10)
            cyl(s,(x,-.275,z),.013,.018,'black','y',8)
    box(s,(-.12,-.33,0),(.72,.035,.86),'graphite')
    for i in range(9): box(s,(-.12,-.307,-.35+i*.088),(.59,.008,.016),'steel')
    # Edge cable channels, rear exhaust and front connector ledge.
    for z in (-.31,-.10,.11,.32): box(s,(.412,-.27,z),(.066,.06,.12),'vent')
    for i in range(10): box(s,(-.35+i*.073,.118,.494),(.04,.18,.011),'vent')
    box(s,(-.30,.05,.497),(.24,.22,.02),'graphite')
    for j in range(5): box(s,(-.30,.1-j*.04,.513),(.16,.015,.006),'silver')
    box(s,(.30,.08,-.494),(.27,.20,.012),'graphite')
    for i in range(5): box(s,(.30,.15-i*.032,-.505),(.18,.012,.006),'vent')
    # Match the upright case’s graphite front and cyan edge accents.
    box(s,(0,.02,-.495),(.59,.43,.015),'charcoal',.004)
    for i in range(12): box(s,(-.02,-.16+i*.031,-.509),(.51,.012,.008),'vent')
    for x in (-.32,.32): box(s,(x,.02,-.518),(.018,.40,.01),'cyan')
    cyl(s,(-.39,.24,-.515),.025,.018,'silver','z',16)
    cyl(s,(-.39,.24,-.527),.009,.008,'cyan','z',12)
    s.save()


def motherboard():
    s=Scene('motherboard')
    box(s,(0,-.035,0),(.97,.070,.97),'pcb',.008)
    # solder pads / copper traces across thin layered PCB
    for k in range(15):
        z=-.43+k*.055
        x0=-.43; x1=.18-((k%4)*.027)
        bar(s,(x0,.006,z),(x1,.006,z),.0025,'trace',4)
        bar(s,(x1,.006,z),(x1+.08,.006,z+.035),.0025,'trace',4)
        bar(s,(x1+.08,.006,z+.035),(.43,.006,z+.035),.0025,'trace',4)
    for x in (-.425,.425):
        for z in (-.425,.10,.425):
            ring(s,(x,.009,z),.024,.009,'copper','y',12)
    # CPU LGA socket frame, contacts and retention lever.
    cx,cz=-.20,-.26
    box(s,(cx,.014,cz),(.337,.028,.33),'black',.004)
    for x in (cx-.17,cx+.17): box(s,(x,.034,cz),(.025,.022,.34),'silver')
    for z in (cz-.16,cz+.16): box(s,(cx,.034,z),(.34,.022,.025),'silver')
    for i in range(8):
        for j in range(8): box(s,(cx-.115+i*.032,.030,cz-.112+j*.032),(.012,.008,.012),'gold')
    bar(s,(cx+.185,.028,cz+.16),(cx+.205,.028,cz-.17),.009,'silver')
    # 2 DIMM slots, PCIe slot, SATA banks; actual removable modules separate.
    for x in (.26,.34):
        box(s,(x,.022,-.17),(.035,.044,.43),'charcoal')
        box(s,(x,.046,-.17),(.014,.007,.39),'vent')
        for z in (-.382,.042): box(s,(x,.045,z),(.050,.026,.032),'silver')
    box(s,(-.09,.025,.32),(.62,.050,.043),'plastic')
    box(s,(-.09,.05,.32),(.58,.006,.014),'black')
    for i in range(19): box(s,(-.36+i*.030,.05,.32),(.01,.008,.011),'gold')
    for z in (.20,.31,.42):
        box(s,(.38,.025,z),(.12,.05,.07),'charcoal')
        box(s,(.440,.026,z),(.008,.035,.051),'vent')
    # VRM heatsinks and small voltage regulation components.
    for i in range(7):
        box(s,(-.425,.026,-.38+i*.052),(.056,.05,.036),'charcoal',.004)
        cyl(s,(-.36,.039,-.38+i*.052),.012,.045,'silver','y',12)
    box(s,(-.08,.04,.40),(.29,.075,.12),'steel',.003)
    for i in range(12): box(s,(-.207+i*.023,.081,.40),(.008,.025,.11),'silver')
    for x,z in [(-.31,.07),(.14,.08),(.16,.40),(-.26,.39)]:
        box(s,(x,.015,z),(.075,.026,.070),'charcoal')
        for k in range(5): box(s,(x-.03+k*.014,.015,z-.039),(.007,.009,.013),'silver')
    # Rear I/O housing and 24-pin header openings.
    box(s,(-.458,.06,-.18),(.072,.11,.24),'silver')
    for z in (-.255,-.18,-.105): box(s,(-.498,.061,z),(.012,.059,.046),'black')
    box(s,(.447,.027,.10),(.067,.053,.29),'black')
    for i in range(12):
        for x in (.432,.459): cyl(s,(x,.057,-.027+i*.023),.007,.010,'gold','y',8)
    box(s,(.12,.025,-.45),(.12,.044,.035),'plastic')
    for i in range(4): cyl(s,(.081+i*.026,.053,-.45),.006,.01,'gold','y',8)
    s.save()


def cpu():
    s=Scene('cpu')
    box(s,(0,-.103,0),(.96,.09,.96),'pcb',.008)
    box(s,(0,-.034,0),(.84,.07,.84),'charcoal',.006)
    box(s,(0,.091,0),(.81,.17,.81),'silver',.018)
    box(s,(0,.183,0),(.71,.017,.70),'steel',.004)
    for x in (-.293,-.16,-.026,.108,.242): box(s,(x,.196,-.05),(.083,.006,.29),'silver')
    for a in (-.41,.41):
        for i in range(14): box(s,(a,-.161,-.39+i*.06),(.028,.014,.026),'gold')
    for i in range(11):
        for j in range(11): cyl(s,(-.335+i*.067,-.155,-.335+j*.067),.011,.018,'gold','y',9)
    box(s,(-.41,-.047,-.415),(.064,.015,.065),'gold')
    s.save()


def cooler():
    s=Scene('cooler')
    box(s,(0,-.43,0),(.80,.06,.80),'copper',.012)
    for x in (-.34,-.22,.22,.34):
        bar(s,(x,-.41,-.35),(x,.29,-.35),.022,'copper',10)
        bar(s,(x,.29,-.35),(x,.29,.34),.022,'copper',10)
        bar(s,(x,.29,.34),(x,-.41,.34),.022,'copper',10)
    for i in range(15): box(s,(0,-.34+i*.046,0),(.81,.016,.79),'silver',.002)
    for x in (-.44,.44):
        for z in (-.44,.44): box(s,(x,.375,z),(.080,.116,.080),'graphite',.006)
    for x in (-.43,.43): box(s,(x,.375,0),(.06,.12,.87),'graphite',.004)
    for z in (-.43,.43): box(s,(0,.375,z),(.87,.12,.06),'graphite',.004)
    fan(s,(0,.424,0),.40,'y','charcoal')
    for x in (-.44,.44):
        for z in (-.44,.44): cyl(s,(x,.438,z),.024,.018,'steel','y',12)
    s.save()


def ram():
    s=Scene('ram')
    # DIMM stands vertically, long edge along Z and gold contacts on bottom.
    box(s,(0,.00,0),(.070,.91,.97),'pcb',.004)
    for z in (-.39,-.23,-.07,.09,.25,.41):
        for x in (-.051,.051):
            box(s,(x,.02,z),(.035,.48,.12),'charcoal',.002)
            for i in range(5): box(s,(x,.28,z-.05+i*.024),(.02,.012,.012),'silver')
    for i in range(29):
        z=-.45+i*.032
        if abs(z-.075)<.043: continue
        for x in (-.041,.041): box(s,(x,-.395,z),(.013,.116,.019),'gold')
    for x in (-.069,.069):
        box(s,(x,.29,0),(.028,.23,.92),'graphite',.012)
        box(s,(x*1.14,.36,0),(.010,.037,.81),'steel')
        for z in (-.35,-.18,0,.18,.35): box(s,(x*1.16,.28,z),(.009,.032,.076),'cyan')
    box(s,(0,.48,0),(.15,.040,.89),'graphite',.006)
    s.save()


def ssd():
    s=Scene('ssd')
    box(s,(0,0,0),(.96,.36,.96),'graphite',.024)
    box(s,(0,.188,0),(.925,.032,.92),'steel',.008)
    box(s,(0,.211,-.025),(.70,.010,.72),'cream',.004)
    box(s,(0,.22,-.25),(.66,.008,.14),'blue')
    for k in range(8): box(s,(-.25,.221,-.10+k*.035),(.26+(k%3)*.035,.005,.012),'graphite')
    for k in range(16): box(s,(.13+k*.014,.222,.29),(.006,.005,.083),'black')
    for x in (-.405,.405):
        for z in (-.40,.40):
            cyl(s,(x,.216,z),.022,.013,'silver','y',16)
            box(s,(x,.225,z),(.024,.004,.004),'vent')
    for x,ww in [(-.19,.25),(.18,.39)]:
        box(s,(x,-.025,.49),(ww,.16,.07),'black')
        for i in range(int(ww/.029)):
            box(s,(x-ww*.42+i*.029,.021,.526),(.015,.021,.008),'gold')
    for x in (-.475,.475):
        for z in (-.26,.26): cyl(s,(x,-.04,z),.022,.018,'silver','x',12)
    s.save()


def psu():
    s=Scene('psu')
    box(s,(0,0,0),(.96,.88,.96),'graphite',.018)
    box(s,(0,.453,0),(.90,.026,.90),'charcoal',.012)
    fan(s,(0,.474,0),.34,'y')
    for i in range(8):
        angle=i*tau/8
        bar(s,(.36*cos(angle),.5,.36*sin(angle)),(-.36*cos(angle),.5,-.36*sin(angle)),.008,'steel',6)
    for x in (-.41,.41):
        for z in (-.41,.41): cyl(s,(x,.48,z),.017,.020,'silver','y',10)
    box(s,(0,0,.491),(.86,.78,.024),'vent')
    for j in range(10):
        for x in (-.33,-.21,-.09,.03,.15,.27): box(s,(x,-.35+j*.067,.508),(.074,.013,.008),'graphite')
    box(s,(.27,-.28,.523),(.22,.15,.035),'black')
    for x in (.21,.27,.33): box(s,(x,-.28,.544),(.018,.069,.011),'silver')
    box(s,(-.27,-.27,.524),(.13,.16,.033),'plastic')
    box(s,(-.27,-.22,.546),(.07,.048,.009),'amber')
    # modular harness sockets on front -Z, labels and wire retention slots
    for x in (-.27,0,.27):
        for y in (-.20,.04,.26):
            box(s,(x,y,-.494),(.20,.15,.032),'black')
            for xx in (x-.054,x,x+.054):
                for yy in (y-.036,y+.036): box(s,(xx,yy,-.517),(.031,.040,.012),'vent')
    box(s,(.486,.06,0),(.016,.58,.67),'cream')
    for i in range(9): box(s,(.497,-.17+i*.043,-.10),(.006,.014,.36),'graphite')
    s.save()


def nic():
    s=Scene('nic')
    box(s,(-.055,-.035,0),(.83,.075,.86),'pcb',.006)
    for i in range(12): bar(s,(-.40,.01,-.36+i*.057),(.34,.01,-.36+i*.057),.003,'trace',4)
    box(s,(-.48,.10,0),(.046,.37,.92),'silver',.004)
    box(s,(-.38,.12,.06),(.19,.24,.31),'steel',.005)
    box(s,(-.498,.12,.06),(.018,.18,.23),'black')
    for k in range(8): box(s,(-.51,.048,-.035+k*.026),(.008,.03,.01),'gold')
    for z in (-.09,.21): box(s,(-.51,.19,z),(.012,.030,.028),'cyan')
    box(s,(.04,.04,.02),(.31,.10,.30),'charcoal',.006)
    box(s,(.04,.097,.02),(.27,.012,.26),'steel')
    for i in range(7):
        for z in (-.14,.18): box(s,(-.09+i*.043,.037,z),(.014,.018,.04),'silver')
    for i in range(20): box(s,(-.39+i*.038,-.015,.443),(.024,.03,.065),'gold')
    s.save()


def plug(name, rows, columns, mat='graphite', top=False):
    s=Scene(name)
    def p(v):return (v[0],-v[2],v[1]) if top else v
    def d(v):return (v[0],v[2],v[1]) if top else v
    def b(c,size,m,bev=0):box(s,p(c),d(size),m,bev)
    b((0,0,-.035),(.88,.68,.77),mat,.020)
    b((0,0,.38),(.92,.72,.10),'plastic',.010)
    for i in range(columns):
        for j in range(rows):
            x=-.34+(i+.5)*.68/columns;y=-.25+(j+.5)*.50/rows
            b((x,y,.446),(.49/columns,.35/rows,.028),'black',.002)
            b((x,y,.465),(.22/columns,.15/rows,.012),'gold')
    b((0,.377,-.03),(.37,.08,.48),'plastic',.009)
    b((0,.427,.20),(.29,.057,.12),'graphite',.007)
    for x in (-.30,-.10,.10,.30):bar(s,p((x,-.07,-.41)),p((x*.8,-.07,-.57)),.031,'rubber',8)
    s.save()


def female_socket(name, rows, columns, top=False):
    s=Scene(name)
    def p(v):return (v[0],v[2],-v[1]) if top else v
    def d(v):return (v[0],v[2],v[1]) if top else v
    def b(c,size,m,bev=0):box(s,p(c),d(size),m,bev)
    # Flanged base and four raised walls; the open face has separate dark wells
    # with contacts recessed beneath the lip instead of a generic floating cap.
    b((0,0,-.31),(.98,.88,.22),'charcoal',.018)
    b((0,0,-.08),(.81,.66,.28),'black',.012)
    for x in (-.43,.43):b((x,0,.16),(.12,.79,.51),'graphite',.01)
    for y in (-.34,.34):b((0,y,.16),(.91,.10,.51),'graphite',.01)
    for i in range(columns):
        x=-.35+(i+.5)*.70/columns
        for j in range(rows):
            y=-.26+(j+.5)*.52/rows
            b((x,y,.22),(.54/columns,.39/rows,.06),'vent')
            b((x,y,.26),(.18/columns,.13/rows,.035),'gold')
        if i+1<columns:b((x+.35/columns,0,.14),(.025,.55,.42),'plastic')
    if rows>1:b((0,0,.14),(.70,.025,.42),'plastic')
    for x in (-.45,.45):b((x,.36,-.16),(.09,.06,.12),'silver')
    s.save()


def generate():
    tower('pc_case',False); tower('pc_open',True); lid('pc_lid','x')
    bench_case(); lid('bench_lid_flat','y'); lid('bench_lid_upright','z')
    motherboard();cpu();cooler();ram();ssd();psu();nic()
    plug('plug',2,4);plug('plug_atx',2,12);plug('plug_eps',2,4)
    plug('plug_sata_data',1,7);plug('plug_sata_power',1,9);plug('plug_fan',1,4,'plastic')
    for k,r,c,m in [('atx',2,12,'graphite'),('eps',2,4,'graphite'),('sata_data',1,7,'graphite'),('sata_power',1,9,'graphite'),('fan',1,4,'plastic')]:
        plug('plug_'+k+'_top',r,c,m,True)
        female_socket('socket_'+k,r,c,False)
        female_socket('socket_'+k+'_top',r,c,True)


if __name__=='__main__':
    generate()
