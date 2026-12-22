#include "assets3d.hpp"
#include <rlgl.h>
#include "cabling.hpp"
#include "flex_cable.hpp"
#include "app.hpp"
#include "network.hpp"
#include "settings.hpp"
#include "ui_draw.hpp"
#include "world.hpp"
#include "workshop.hpp"
#include "plug_visibility.hpp"
#include <limits>

namespace {
using Kind = CableJackKind;
struct Ref { Kind kind=Kind::None; int id=-1; };
bool operator==(Ref a,Ref b) { return a.kind==b.kind && a.id==b.id; }
Ref ref(const CableJack& j) { return {j.kind,j.id}; }
Ref connection(const CableJack& j) { return {j.linkedKind,j.linkedId}; }
bool valid(Ref r) { return r.kind!=Kind::None; }
bool connected(const CableJack& j) { return valid(connection(j)); }
bool power(Kind k) { return k==Kind::DevicePower || k==Kind::MonitorPower; }
bool screen(Kind k) { return k==Kind::MonitorScreen; }
bool ac(Kind k) { return k==Kind::Outlet || k==Kind::DeviceAC || k==Kind::MonitorAC; }
bool video(Kind k) { return k==Kind::PCVideo || k==Kind::MonitorVideo; }
bool compatible(Kind a,Kind b) {
    return (a==Kind::Outlet && (b==Kind::DeviceAC || b==Kind::MonitorAC)) ||
           (b==Kind::Outlet && (a==Kind::DeviceAC || a==Kind::MonitorAC)) ||
           (a==Kind::PCVideo && b==Kind::MonitorVideo) ||
           (b==Kind::PCVideo && a==Kind::MonitorVideo);
}
float maxLength(Kind a) { return ac(a) ? 3.2f : 3.0f; }
bool available(const CableJack& a,const CableJack& b) {
    return compatible(a.kind,b.kind) && !connected(a) && !connected(b) &&
           vlen(vsub(a.pos,b.pos)) <= maxLength(a.kind);
}

std::vector<CableJack> jacks;
Ref hovered{}, pending{};
bool cacheReady=false;
double cachedAt=-1;

void refresh() {
    workshopCableJacks(jacks);
    cacheReady=true; cachedAt=gTime;
}
const CableJack* get(Ref r,const std::vector<CableJack>& v) {
    if (!valid(r)) return nullptr;
    auto it=std::find_if(v.begin(),v.end(),[&](const CableJack& j){return ref(j)==r;});
    return it==v.end() ? nullptr : &*it;
}
const CableJack* get(Ref r) { return get(r,jacks); }
float radius(Kind k) {
    if (screen(k)) return .24f;
    if (power(k)) return .030f;
    return k==Kind::Outlet ? .075f : (ac(k)?.042f:.035f);
}
float aimError(Vector3 origin,Vector3 forward,Vector3 point,float r,Vector3 normal={},float maxReach=2.4f) {
    const Vector3 delta=vsub(point,origin);
    const float t=vdot(delta,forward);
    if (t<.08f || t>maxReach || vdot(delta,delta)>maxReach*maxReach) return 1e9f;
    if (vlen(normal)>.25f && vdot(vmul(delta,-1.0f/std::max(.001f,vlen(delta))),normal)<.10f) return 1e9f;
    const float error=vlen(vsub(delta,vmul(forward,t)));
    if (error>r) return 1e9f;
    // Favor the smaller, precisely aimed socket over broad screen targets.
    return error/t;
}
Ref pick(const std::vector<CableJack>& scene,Vector3 origin,Vector3 forward,int ethernet=-1,bool occlude=true) {
    const float len=vlen(forward);
    if (len<.01f) return {};
    forward=vmul(forward,1.0f/len);
    float best=1e9f, bestDistance=1e9f;
    Ref result{};
    // Preserve Ethernet aiming: compare the actual centers rather than
    // divert every action whenever any AC/video connector is nearby.
    if (ethernet>=0 && ethernet<(int)gPorts.size()) {
        best=aimError(origin,forward,gPorts[ethernet].pos,.13f,gPorts[ethernet].normal);
        bestDistance=vlen(vsub(gPorts[ethernet].pos,origin));
    }
    for (const auto& j:scene) {
        float e=aimError(origin,forward,j.pos,radius(j.kind),j.normal,screen(j.kind)?3.0f:2.4f);
        if (e>=1e8f) continue;
        if (screen(j.kind)) e+=.018f; // monitor button/connectors beat its broad screen
        const float distance=vlen(vsub(j.pos,origin));
        if(e>best+1e-5f || (fabsf(e-best)<=1e-5f&&distance>=bestDistance))continue;
        if(occlude && plugSightBlocked(origin,j.pos,screen(j.kind)?.065f:.032f))continue;
        best=e;bestDistance=distance;result=ref(j);
    }
    return result;
}
Color tint(Kind k) {
    if (ac(k)) return {248,178,75,255};
    if (video(k)) return {183,142,255,255};
    return {119,226,172,255};
}
void notify(const std::string& msg,Color c=NC_WHITE) { addToast(msg,c); }
void drawSocket(const CableJack& j,bool active,bool selected,bool ready) {
    if (screen(j.kind)) return;
    const Color edge=active?NC_CYAN:selected?NC_AMBER:ready?NC_GREEN:Color{60,64,69,255};
    const Vector3 n=j.normal;
    // Local +Z points out from the host. A model's native mating face is -Z,
    // therefore render it with 180° yaw. Its outer lip is exactly j.pos;
    // the inset housing extends inward, and the plugged metal nose seats behind the lip.
    rlPushMatrix();rlTranslatef(j.pos.x,j.pos.y,j.pos.z);
    const float angle=acosf(clampf(n.z,-1,1))*180.f/PI;
    Vector3 axis={-n.y,n.x,0};const float m=vlen(axis);
    axis=m>.00001f?vmul(axis,1/m):Vector3{0,1,0};
    if(angle>.001f)rlRotatef(angle,axis.x,axis.y,axis.z);
    if(power(j.kind)){
        const float depth=j.kind==Kind::MonitorPower?.026f:.014f;
        DrawCube({0,0,-depth*.45f},.029f,.022f,depth,{44,50,53,255});
        DrawCube({0,0,.002f},.020f,.015f,.005f,j.powered?Color{92,162,115,255}:Color{61,65,68,255});
        if(active)DrawCubeWires({0,0,.005f},.033f,.027f,.009f,edge);
        rlPopMatrix();return;
    }
    const bool outlet=j.kind==Kind::Outlet;
    const bool isAc=ac(j.kind);
    const float w=outlet?.105f:isAc?.064f:.052f;
    const float h=outlet?.084f:isAc?.046f:.032f;
    const float depth=outlet?.018f:isAc?.026f:.020f;
    const char* model=outlet?"socket":isAc?"receptacle_iec":"receptacle_hdmi";
    if(!drawAsset3D(model,{0,0,-depth*.5f},{w,h,depth},180.f)){
        // Fallback still has a recessed opening: a lip of four sides plus the dark rear wall.
        const Color col=outlet?Color{182,184,179,255}:Color{80,85,90,255};
        const float side=w*.12f,top=h*.15f;
        for(float x:{-(w-side)*.5f,(w-side)*.5f})DrawCube({x,0,-depth*.5f},side,h,depth,col);
        for(float y:{-(h-top)*.5f,(h-top)*.5f})DrawCube({0,y,-depth*.5f},w-2*side,top,depth,col);
        DrawCube({0,0,-depth*.85f},w-2*side,h-2*top,depth*.20f,{14,18,20,255});
    }
    if(active||selected||ready)DrawCubeWires({0,0,.002f},w*1.10f,h*1.10f,.008f,edge);
    rlPopMatrix();
}
}
void cablingReset() {
    jacks.clear(); hovered={}; pending={}; cacheReady=false; cachedAt=-1;
}
bool cablingHasPending() { return valid(pending); }
bool cablingTargetIs(CableJackKind kind,int id) { return hovered==Ref{kind,id}; }

bool cablingUpdate(const Camera3D& cam,Vector3 forward,int ethernetHover,int ethernetPending) {
    refresh();
    const CableJack* p=get(pending);
    if (valid(pending) && (!p || connected(*p))) pending={};
    hovered=ethernetPending>=0 ? Ref{} : pick(jacks,cam.position,forward,ethernetHover);
    const bool use=IsKeyPressed(settingsKey(GameAction::Use))||IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const bool cut=IsKeyPressed(settingsKey(GameAction::Cut));
    const bool cancel=IsKeyPressed(KEY_ESCAPE)||IsKeyPressed(settingsKey(GameAction::Cancel))||
                      IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
    const bool device=IsKeyPressed(settingsKey(GameAction::Device));
    if (cancel && valid(pending)) { pending={}; notify("Выбор кабеля отменён",NC_DIM); return true; }
    const CableJack* hit=get(hovered);
    if (!hit) {
        if (use&&valid(pending)) { notify("Наведитесь на совместимый разъём питания или HDMI.",NC_AMBER); return true; }
        return false;
    }
    if (screen(hit->kind)) {
        if (device||use) {
            if (valid(pending)) { notify("Сначала завершите подключение кабеля или отмените выбор.",NC_AMBER); return true; }
            if (!workshopCableOpenDisplay(hit->id))
                notify("Монитор не готов: проверьте питание, HDMI и загрузку ПК.",NC_AMBER);
            return true;
        }
        return false;
    }
    if (power(hit->kind)) {
        if (use) {
            if (valid(pending)) { notify("Сначала завершите подключение кабеля или отмените выбор.",NC_AMBER); return true; }
            const auto label=hit->label;
            if (workshopCablePower(hit->kind,hit->id)) { notify(label+": состояние изменено",NC_GREEN); refresh(); }
            else notify("Не удалось включить: проверьте сетевой шнур и состояние устройства.",NC_AMBER);
            return true;
        }
        return false;
    }
    if (cut) {
        const auto label=hit->label;
        if (valid(pending)&&pending==hovered) pending={};
        if (!connected(*hit)) notify(label+": кабеля нет.",NC_DIM);
        else if (workshopCableDisconnect(hit->kind,hit->id)) { notify("Отключено: "+label,NC_AMBER); refresh(); }
        else notify("Не удалось отключить кабель.",NC_RED);
        return true;
    }
    if (!use) return false;
    if (connected(*hit)) {
        notify(hit->label+": занят. "+settingsKeyName(GameAction::Cut)+" — отключить.",NC_AMBER);
        return true;
    }
    if (!valid(pending)) {
        pending=hovered; notify("Выбран "+hit->label+" — укажите другой конец.",NC_CYAN); return true;
    }
    if (pending==hovered) { pending={}; notify("Выбор отменён",NC_DIM); return true; }
    p=get(pending);
    if (!p) { pending={}; return true; }
    if (!compatible(p->kind,hit->kind)) {
        notify("Разъёмы несовместимы: питание соединяется с розеткой, HDMI — с видеовыходом.",NC_AMBER);
        return true;
    }
    if (vlen(vsub(p->pos,hit->pos))>maxLength(p->kind)) {
        notify("Кабель слишком короткий: используйте более близкий разъём.",NC_AMBER);
        return true;
    }
    const std::string label=p->label+" ↔ "+hit->label;
    if (workshopCableConnect(p->kind,p->id,hit->kind,hit->id)) {
        pending={}; notify("Подключено: "+label,NC_GREEN); refresh();
    } else notify("Нельзя подключить: разъём занят, недоступен или устройство не готово.",NC_AMBER);
    return true;
}

void cablingDrawWorld() {
    if (!cacheReady || cachedAt!=gTime) refresh();
    // Authoritative pairing rather than transient hover state. Cables are
    // drawn exactly once even after save/load and both ends can disconnect.
    for (const auto& j:jacks) {
        if (!connected(j)) continue;
        const CableJack* other=get(connection(j));
        if (!other || !(connection(*other)==ref(j)) ||
            static_cast<int>(j.kind)>static_cast<int>(other->kind)) continue;
        if (!ac(j.kind)&&!video(j.kind)) continue;
        drawFlexCable(j.pos,j.normal,other->pos,other->normal,ac(j.kind)?FlexCableKind::AC:FlexCableKind::HDMI,Color{45,48,53,255});
    }
    const CableJack* p=get(pending);
    for (const auto& j:jacks) {
        const bool active=ref(j)==hovered,selected=ref(j)==pending;
        const bool ready=p && available(*p,j);
        drawSocket(j,active,selected,ready);
    }
}
void cablingDrawHud() {
    if (!cacheReady) return;
    const CableJack* hit=get(hovered);
    const CableJack* p=get(pending);
    if (!hit&&!p) return;
    const float cx=GetScreenWidth()*.5f, cy=GetScreenHeight()*.5f;
    PillStyle style;
    style.bg={8,15,25,240};style.border=hit?tint(hit->kind):NC_AMBER;
    style.text=NC_WHITE;style.padX=12;style.padY=7;
    const std::string use=settingsKeyName(GameAction::Use),cut=settingsKeyName(GameAction::Cut);
    if (p) {
        DrawPillC(gFontBold,17,"Выбран: "+p->label+" • ПКМ / Esc — отмена",cx,cy+100,style);
    }
    if (hit) {
        std::string action;
        if (screen(hit->kind)) action=hit->label+(hit->powered?" • "+settingsKeyName(GameAction::Device)+" — открыть ПК":" • нет изображения");
        else if (power(hit->kind)) action=hit->label+(hit->powered?" • "+use+" — выключить":" • "+use+" — включить");
        else if (connected(*hit)) action=hit->label+" • "+cut+" — отсоединить";
        else if (p && compatible(p->kind,hit->kind))
            action=hit->label+(available(*p,*hit)?" • "+use+" — подключить":" • слишком далеко");
        else if (p) action=hit->label+" • несовместимый разъём";
        else action=hit->label+" • "+use+" / ЛКМ — выбрать";
        if (p&&available(*p,*hit)) style.border=NC_GREEN;
        DrawPillC(gFontReg,17,action,cx,cy+60,style);
    }
}

int cablingTests() {
    int errors=0;
    auto test=[&](bool ok,const char* text) {
        printf("%s cable: %s\n",ok?"PASS":"FAIL",text);
        if (!ok) ++errors;
    };
    test(compatible(Kind::Outlet,Kind::DeviceAC)&&compatible(Kind::MonitorAC,Kind::Outlet)&&
         compatible(Kind::PCVideo,Kind::MonitorVideo),"AC and HDMI accept only proper counterpart");
    test(!compatible(Kind::Outlet,Kind::MonitorVideo)&&!compatible(Kind::DeviceAC,Kind::DeviceAC)&&
         !compatible(Kind::MonitorVideo,Kind::MonitorVideo),"wrong socket type refused");
    const CableJack source{Kind::PCVideo,3,{0,1.5f,0},{0,0,1},"PC HDMI"};
    CableJack sink{Kind::MonitorVideo,1,{1,1.5f,0},{0,0,1},"Screen HDMI"};
    test(available(source,sink),"reachable free pair is eligible");
    sink.linkedKind=Kind::PCVideo;sink.linkedId=5;
    test(!available(source,sink),"occupied HDMI cannot be connected again");
    sink.linkedKind=Kind::None;sink.linkedId=-1;sink.pos.x=3.5f;
    test(!available(source,sink),"HDMI distance constrained");
    std::vector<CableJack> fixture{
        {Kind::DeviceAC,0,{0,1.5f,0},{0,0,1},"AC"},
        {Kind::PCVideo,0,{.2f,1.5f,0},{0,0,1},"HDMI"},
        {Kind::MonitorScreen,-2,{.23f,1.5f,0},{0,0,1},"Bench screen"}
    };
    test(pick(fixture,{0,1.5f,1},{0,0,-1},-1,false)==Ref{Kind::DeviceAC,0},"camera aim selects actual AC contact");
    test(pick(fixture,{.2f,1.5f,1},{0,0,-1},-1,false)==Ref{Kind::PCVideo,0},"precise connector aim beats nearby screen");
    test(!valid(pick(fixture,{0,1.5f,-1},{0,0,1},-1,false)),"rear face cannot be chosen through device");
    test(!valid(pick(fixture,{0,1.5f,REACH+.5f},{0,0,-1},-1,false)),"far cable connector not interactable");
    test(!valid(pick({fixture[0]},{0,1.5f,3.0f},{0,0,-1},-1,false)) &&
         valid(pick({fixture[0]},{0,1.5f,2.39f},{0,0,-1},-1,false)), "external plugs cannot be operated beyond 2.4m reach");
    // Real adapter integration in the initial room, independent of graphics
    // input. Verify the fixture's actual AC and display state.
    buildScene();
    cablingReset();refresh();
    const int pc=findDevice("pc1");
    // Verify each physical contact against the same transform as the rendered host,
    // separately from the adapter's functional connect/disconnect tests.
    auto hostGeometry=[](const CableJack& j){
        if(j.kind==Kind::Outlet)return fabsf(j.normal.y-1)<.001f&&j.pos.y>=.018f;
        const char* mesh=nullptr;Vector3 c{},s{};float yaw=0;
        if(!workshopConnectorHost(j,mesh,c,s,yaw)||!mesh||std::min({s.x,s.y,s.z})<=0)return false;
        const float r=yaw*DEG2RAD;const Vector3 rel=vsub(j.pos,c);
        const Vector3 local{rel.x*cosf(r)-rel.z*sinf(r),rel.y,rel.x*sinf(r)+rel.z*cosf(r)};
        const Vector3 normal{j.normal.x*cosf(r)-j.normal.z*sinf(r),j.normal.y,j.normal.x*sinf(r)+j.normal.z*cosf(r)};
        // Monitor rear is deliberately internal to its full stand footprint; all jacks
        // nevertheless remain within host's lateral/vertical face and face its normal axis.
        return fabsf(normal.z)>.999f&&fabsf(local.x)<=s.x*.5f+.002f&&
            fabsf(local.y)<=s.y*.5f+.003f&&fabsf(local.z)<=s.z*.5f+.027f;
    };
    bool allHosts=true;size_t hosts=0, outletsSeen=0;
    for(const auto& j:jacks){allHosts&=hostGeometry(j);if(j.kind==Kind::Outlet)++outletsSeen;else ++hosts;}
    test(allHosts&&hosts>=20&&outletsSeen>=10,"all original and service contacts lie on their rendered host footprint or an upward outlet plane");
    const auto aimsAtRealJack=[&](Ref target) {
        const auto* j=get(target);
        if(!j||vlen(j->normal)<.9f)return false;
        for(float dist:{.25f,.40f,.70f})if(pick(jacks,vadd(j->pos,vmul(j->normal,dist)),vmul(j->normal,-1))==target)return true;
        return false;
    };
    test(aimsAtRealJack({Kind::DeviceAC,pc}) && aimsAtRealJack({Kind::PCVideo,pc}) &&
         aimsAtRealJack({Kind::DevicePower,pc}), "rendered PC AC, HDMI and power button individually selectable");
    const CableJack* inlet=get({Kind::DeviceAC,pc});
    test(pc>=0&&inlet&&connected(*inlet)&&workshopOnline(pc),"initial PC physical power inlet is occupied");
    if (inlet&&connected(*inlet)) {
        const Ref outlet=connection(*inlet);
        test(aimsAtRealJack(outlet),"rendered wall/floor outlet independently targetable");
        test(!workshopCableConnect(Kind::DeviceAC,pc,outlet.kind,outlet.id),
             "adapter refuses an already occupied power pair");
        test(workshopCableDisconnect(Kind::DeviceAC,pc)&&!workshopOnline(pc),
             "physical adapter disconnect disables PC networking");
        refresh();
        test(workshopCableConnect(Kind::DeviceAC,pc,outlet.kind,outlet.id),
             "physical AC reconnect accepted");
        test(workshopCablePower(Kind::DevicePower,pc)&&workshopOnline(pc),
             "power button restores PC operation");
    }
    refresh();
    const CableJack* hdmi=get({Kind::PCVideo,pc});
    test(hdmi&&connected(*hdmi)&&workshopDisplayReady(pc),"initial PC video output displays on linked monitor");
    if (hdmi&&connected(*hdmi)) {
        const Ref monitor=connection(*hdmi);
        test(workshopCableDisconnect(Kind::PCVideo,pc)&&!workshopDisplayReady(pc),
             "physical video disconnect loses monitor image");
        test(workshopCableConnect(Kind::PCVideo,pc,monitor.kind,monitor.id)&&workshopDisplayReady(pc),
             "physical video reconnect restores monitor image");
    }
    // Rotated non-bay layout is restored using the standard persisted records,
    // then its physical jacks are checked against the *new* rendered hosts.
    buildScene();cablingReset();resetPlugVisibility();
    const int baseDevices=(int)gDevs.size(), baseDisplays=workshopMonitorCount();
    workshopRead("workshop_object 14 -9.2 1.0 1 -1");   // desk, quarter-turn
    workshopRead("workshop_object 12 -9.2 0.45 1 0");   // PC on rotated desk
    workshopRead("workshop_object 13 -9.2 1.50 1 0");   // monitor on same desk
    workshopRead("workshop_object 15 10.2 .7 2 -1");    // rack facing opposite way
    workshopRead("workshop_object 16 10.2 .7 2 3");      // switch in rack
    workshopRead("workshop_object 17 10.2 .7 2 3");      // router in rack
    refresh();
    bool rotatedOK=(int)gDevs.size()==baseDevices+3&&workshopMonitorCount()==baseDisplays+1;
    const auto checkNormal=[&](Ref r,Vector3 n){const auto* j=get(r);return j&&hostGeometry(*j)&&vdot(j->normal,n)>.999f;};
    if(rotatedOK)rotatedOK=checkNormal({Kind::DeviceAC,baseDevices},{1,0,0})&&
        checkNormal({Kind::PCVideo,baseDevices},{1,0,0})&&
        checkNormal({Kind::DevicePower,baseDevices},{-1,0,0})&&
        checkNormal({Kind::MonitorAC,baseDisplays},{-1,0,0})&&
        checkNormal({Kind::MonitorVideo,baseDisplays},{-1,0,0})&&
        checkNormal({Kind::MonitorScreen,baseDisplays},{1,0,0})&&
        checkNormal({Kind::DeviceAC,baseDevices+1},{0,0,-1})&&
        checkNormal({Kind::DeviceAC,baseDevices+2},{0,0,-1});
    test(rotatedOK,"free-positioned rotated PC, monitor, switch and router contacts follow the same host and face normal");
    buildScene();
    cablingReset();
    resetPlugVisibility();
    return errors;
}
