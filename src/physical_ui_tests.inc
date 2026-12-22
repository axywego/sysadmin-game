// Included inside runUiAcceptance(), after the independent freeform reload.
// Every mutation below goes through the normal gameInputTick/automation path.
{
    using K = CableJackKind;
    const int physicalPc = findDevice("pc1");
    const int physicalPort = findPort("pc1","eth0");
    auto jack = [&](K kind,int id) {
        std::vector<CableJack> all;
        workshopCableJacks(all);
        for (const auto& j:all) if (j.kind==kind&&j.id==id) return j;
        return CableJack{};
    };
    // Actual world draw, same fixed camera on the actual jack before/after Cut.
    // Two presented frames avoid a stale backbuffer in hidden GLFW on Windows.
    auto jackMacro = [&](const CableJack& j,const char* file){
        if(screenshots.empty()||j.kind==K::None)return;
        Vector3 flat={j.normal.x,0,j.normal.z};float l=vlen(flat);if(l<.05f)return;flat=vmul(flat,1.f/l);
        Vector3 side{-flat.z,0,flat.x};const auto eye=vadd(j.pos,vadd(vmul(flat,.30f),vadd(vmul(side,.12f),{0,.065f,0})));
        Camera3D camera={eye,j.pos,{0,1,0},43,CAMERA_PERSPECTIVE};
        for(int n=0;n<2;++n){
            BeginDrawing();ClearBackground({18,22,28,255});BeginMode3D(camera);
            drawWorld((float)gTime,-1,-1);parcelsDrawWorld();cablingDrawWorld();EndMode3D();EndDrawing();
        }
        capture(file);
    };
    auto wired = [&](K kind,int id) { return jack(kind,id).linkedKind!=K::None; };
    auto closePanel = [&]() {
        for(int i=0;i<4&&uiPanelOpen();++i) key(KEY_ESCAPE);
    };
    auto aimJack = [&](K kind,int id) {
        const auto j=jack(kind,id);
        if (j.kind==K::None) return false;
        Vector3 flat{j.normal.x,0,j.normal.z};
        float len=vlen(flat);
        flat=len>.1f?vmul(flat,1.f/len):Vector3{0,0,1};
        const Vector3 side{-flat.z,0,flat.x};
        // Actual visible face, varying stand positions to account for local
        // furniture collision resolution. Never press a key on a missed aim.
        for(float distance:{1.25f,1.0f,1.65f,2.0f,.7f})
            for(float lateral:{0.f,.30f,-.30f,.65f,-.65f}) {
                Vector3 stand=vadd(j.pos,vadd(vmul(flat,distance),vmul(side,lateral)));
                playerSetPose(stand.x,stand.z,j.pos.x,j.pos.y,j.pos.z);
                frame();
                if (cablingTargetIs(kind,id)) return true;
            }
        // Upward socket faces may be underneath a tabletop; approach the
        // existing outlet from the other side rather than clicking through it.
        if (len<=.1f)
            for(float distance:{1.0f,1.5f,.8f})
                for(float lateral:{0.f,.4f,-.4f}) {
                    Vector3 stand=vadd(j.pos,vadd(vmul(flat,-distance),vmul(side,lateral)));
                    playerSetPose(stand.x,stand.z,j.pos.x,j.pos.y,j.pos.z);
                    frame();
                    if (cablingTargetIs(kind,id)) return true;
                }
        return false;
    };
    auto act = [&](K kind,int id,int input) {
        if(!aimJack(kind,id)) return false;
        key(input);
        return true;
    };
    auto join = [&](K first,int fi,K second,int si) {
        if(!act(first,fi,settingsKey(GameAction::Use)) || !cablingHasPending()) return false;
        if(!act(second,si,settingsKey(GameAction::Use))) { key(KEY_ESCAPE); return false; }
        bool success=!cablingHasPending() && jack(first,fi).linkedKind==second &&
                     jack(first,fi).linkedId==si && jack(second,si).linkedKind==first &&
                     jack(second,si).linkedId==fi;
        if(cablingHasPending()) key(KEY_ESCAPE);
        return success;
    };
    auto aimBody = [&](int dev) {
        if (dev<0||dev>=(int)gDevs.size()) return;
        const auto p=gDevs[dev].body;
        playerSetPose(p.x,p.z+1.35f,p.x,p.y,p.z);
        frame();
    };
    auto aimEthernet = [&](int port) {
        if(port<0||port>=(int)gPorts.size())return false;
        const Port p=gPorts[port];
        for(float d:{1.4f,1.0f,1.7f})
            for(float l:{0.f,.25f,-.25f}) {
                Vector3 side{-p.normal.z,0,p.normal.x};
                Vector3 stand=vadd(p.pos,vadd(vmul(p.normal,d),vmul(side,l)));
                playerSetPose(stand.x,stand.z,p.pos.x,p.pos.y,p.pos.z);frame();
                if(gHover==port)return true;
            }
        return false;
    };
    auto clickService = [&](Vector3 point) {
        const Vector2 screen=GetWorldToScreen(point,serviceCamera());
        if(screen.x<0||screen.y<0||screen.x>=GetScreenWidth()||screen.y>=GetScreenHeight()) return false;
        clickAt((int)std::lround(screen.x),(int)std::lround(screen.y));
        return true;
    };
    check(physicalPc>=0 && physicalPort>=0 && gPorts[physicalPort].link>=0 &&
          workshopOnline(physicalPc),"physical fixture: powered PC-1 and plugged Ethernet after cold reload");
    if (physicalPc>=0 && physicalPort>=0) {
        const int originalMonitor=workshopMonitorForPc(physicalPc);
        check(originalMonitor>=0 && act(K::MonitorScreen,originalMonitor,settingsKey(GameAction::Device)) &&
              uiPanelOpen() && uiPanelMonitor()==originalMonitor && uiPanelDev()==physicalPc &&
              uiPanelDesktopReady(),"F at actual powered monitor opens that PC desktop");
        capture("physical-original-desktop.png");
        closePanel();
        aimBody(physicalPc);frame();capture("physical-case-before.png");key(KEY_G);
        check(!pcCarryActive(),"G cannot lift PC while cables are attached");
        // Physical front switch is distinct from the AC inlet and HDMI.
        check(act(K::DevicePower,physicalPc,settingsKey(GameAction::Use)) && !workshopBooted(physicalPc),
              "aimed front power button switches PC off");
        const bool aimedHdmi=aimJack(K::PCVideo,physicalPc);
        const auto seatedHdmi=jack(K::PCVideo,physicalPc);
        if(aimedHdmi){jackMacro(seatedHdmi,"wire-rear-hdmi-seated.png");key(settingsKey(GameAction::Cut));}
        check(aimedHdmi && !wired(K::PCVideo,physicalPc) && workshopMonitorForPc(physicalPc)==-1,
              "aim actual HDMI OUT and cut, monitor loses PC connection");
        jackMacro(seatedHdmi,"wire-rear-hdmi-empty.png");
        check(act(K::DeviceAC,physicalPc,settingsKey(GameAction::Cut)) &&
              !wired(K::DeviceAC,physicalPc),"aim actual AC inlet and cut its cable");
        aimBody(physicalPc);key(KEY_G);
        check(!pcCarryActive()&&gPorts[physicalPort].link>=0,"G explicitly still rejects PC with Ethernet cable");
        check(aimEthernet(physicalPort),"actual restored Ethernet jack is aimable");
        if(gHover==physicalPort) key(settingsKey(GameAction::Cut));
        check(gPorts[physicalPort].link<0,"current Cut binding detaches restored Ethernet cable");
        aimBody(physicalPc);key(KEY_G);
        check(pcCarryIsHeld(physicalPc),"G lifts the now disconnected original PC");
        if(pcCarryIsHeld(physicalPc)) {
            playerSetPose(0,-1.7f,.60f,PcServiceDesk.y,PcServiceDesk.z);
            frame();const Vector3 before=gPlayer.feet;
            key(settingsKey(GameAction::Forward));
            check(pcCarryIsHeld(physicalPc)&&vlen(vsub(gPlayer.feet,before))>.001f,
                  "PC remains held while normal player walking works");
            playerSetPose(.60f,-2.75f,.60f,PcServiceDesk.y,PcServiceDesk.z);
            for(int i=0;i<16;++i)frame();
            capture("physical-case-carried.png");
            key(KEY_G);
            check(!pcCarryActive()&&pcCarryBenchDev()==physicalPc&&workshopPcAtBench(physicalPc),
                  "look at actual service tabletop and dock same PC");
        } else check(false,"cannot reach service bench without physically carrying PC");
        if(pcCarryBenchDev()==physicalPc) {
            frame();capture("physical-case-placed.png");
            key(KEY_H);
            check(serviceActive(),"near service bench, H opens 3D service camera");
            if(serviceActive()) {
#include "orbit_ui_tests.inc"
                check(clickService(serviceLidTarget())&&workshopServiceCaseOpen(physicalPc),
                      "click on actual case lid opens it");
                capture("physical-open-case.png");
                if(workshopServiceCaseOpen(physicalPc)) {
                    const bool cableA=workshopServiceCableEnd(physicalPc,9,0);
                    const bool cableB=workshopServiceCableEnd(physicalPc,9,1);
                    capture("internal-wire-attached.png");
                    check(cableA&&cableB&&clickService(serviceCableTarget(9,0))&&
                          !workshopServiceCableEnd(physicalPc,9,0)&&workshopServiceCableEnd(physicalPc,9,1),
                          "click SATA-data socket at first end independently disconnects and parks it");
                    frame();capture("internal-wire-parked.png");
                    check(clickService(serviceCableTarget(9,0))&&!workshopServiceCableEnd(physicalPc,9,0),
                          "empty socket alone cannot magically reconnect parked cable");
                    check(clickService(serviceLooseCableTarget(9,0))&&clickService(serviceCableTarget(9,0))&&
                          workshopServiceCableEnd(physicalPc,9,0)&&workshopServiceCableEnd(physicalPc,9,1),
                          "aim parked physical SATA plug then its actual socket to reconnect");
                    check(workshopServicePart(physicalPc,3)&&clickService(servicePartTarget(3))&&
                          !workshopServicePart(physicalPc,3)&&parcelHeldSku()==3,
                          "click mounted RAM, physically take it in hand");
                    capture("physical-ram-in-hand.png");
                    if(parcelHeldSku()==3) {
                        // Empty socket is lower than installed module geometry.
                        // Aim center and a small set of lower physical centers.
                        Vector3 slot=servicePartTarget(3);
                        for(float offset:{-.035f,-.02f,0.f,.015f}) {
                            if(parcelHeldSku()!=3)break;
                            Vector3 target=slot;target.y+=offset;clickService(target);
                        }
                    }
                    check(workshopServicePart(physicalPc,3)&&parcelHeldSku()<0,
                          "place the held RAM back into its empty physical socket");
                    check(parcelHeldSku()<0&&clickService(serviceLidTarget())&&
                          !workshopServiceCaseOpen(physicalPc),"close actual lid after repair");
                }
                key(KEY_ESCAPE);
                check(!serviceActive(),"Esc leaves service camera and returns world controls");
            }
            // Bench monitor starts with a default AC cable: disconnect at the
            // actual wall-end socket, then reconstruct both ends physically.
            const int benchMonitor=-2,benchOutletA=100000,benchOutletB=100001;
            if(wired(K::MonitorAC,benchMonitor)) {
                const int oldSocket=jack(K::MonitorAC,benchMonitor).linkedId;
                check(act(K::Outlet,oldSocket,settingsKey(GameAction::Cut)) &&
                      !wired(K::MonitorAC,benchMonitor),"disconnect bench monitor at actual outlet end");
            }
            check(join(K::MonitorAC,benchMonitor,K::Outlet,benchOutletB),
                  "select bench monitor AC input and physical outlet to reconnect");
            if(!jack(K::MonitorPower,benchMonitor).powered)
                check(act(K::MonitorPower,benchMonitor,settingsKey(GameAction::Use)) &&
                      jack(K::MonitorPower,benchMonitor).powered,"aim bench monitor power button to turn display on");
            check(join(K::DeviceAC,physicalPc,K::Outlet,benchOutletA),
                  "select moved PC AC inlet and service outlet, real cable attaches");
            check(join(K::PCVideo,physicalPc,K::MonitorVideo,benchMonitor),
                  "select moved PC HDMI OUT and service monitor HDMI IN, cable attaches");
            check(act(K::DevicePower,physicalPc,settingsKey(GameAction::Use)) &&
                  workshopBooted(physicalPc)&&workshopDisplayBooted(benchMonitor),
                  "physical power button starts repaired PC, service monitor displays");
            check(act(K::MonitorScreen,benchMonitor,settingsKey(GameAction::Device)) &&
                  uiPanelOpen()&&uiPanelMonitor()==benchMonitor&&uiPanelDev()==physicalPc&&uiPanelDesktopReady(),
                  "aim service monitor and F opens real desktop of moved PC");
            capture("physical-bench-desktop.png");
            closePanel();
        } else check(false,"service repair fixture requires physically docked PC");
    }
    closePanel();
    if(serviceActive()||workshopIsOpen()||settingsIsOpen()||cablingHasPending()) key(KEY_ESCAPE);
#include "server_move_ui_tests.inc"
    check(configLoad(gConfigPath),"restore previous isolated saved world after physical UI acceptance");
    frame();
}
