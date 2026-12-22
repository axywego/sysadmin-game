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
    if (power(k)) return .07f;
    return k==Kind::Outlet ? .11f : .07f;
}
float aimError(Vector3 origin,Vector3 forward,Vector3 point,float r,Vector3 normal={}) {
    const Vector3 delta=vsub(point,origin);
    const float t=vdot(delta,forward);
    if (t<.08f || t>REACH || vdot(delta,delta)>REACH*REACH) return 1e9f;
    if (vlen(normal)>.25f && vdot(vmul(delta,-1),normal)<-.005f) return 1e9f;
    const float error=vlen(vsub(delta,vmul(forward,t)));
    if (error>r) return 1e9f;
    // Favor the smaller, precisely aimed socket over broad screen targets.
    return error/t;
}
Ref pick(const std::vector<CableJack>& scene,Vector3 origin,Vector3 forward,int ethernet=-1) {
    const float len=vlen(forward);
    if (len<.01f) return {};
    forward=vmul(forward,1.0f/len);
    float best=1e9f;
    Ref result{};
    // Preserve Ethernet aiming: compare the actual centers rather than
    // divert every action whenever any AC/video connector is nearby.
    if (ethernet>=0 && ethernet<(int)gPorts.size())
        best=aimError(origin,forward,gPorts[ethernet].pos,.13f,gPorts[ethernet].normal);
    for (const auto& j:scene) {
        float e=aimError(origin,forward,j.pos,radius(j.kind),j.normal);
        if (screen(j.kind)) e+=.018f; // monitor button/connectors beat its broad screen
        if (e<best) { best=e; result=ref(j); }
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
    const Color edge=active?NC_CYAN:selected?NC_AMBER:ready?NC_GREEN:Color{60,64,69,255};
    const Vector3 n=j.normal;
    const Vector3 center=vadd(j.pos,vmul(n,.004f));
    if (screen(j.kind)) {
        // The screen itself and its bezel are already rendered by workshop.
        return;
    }
    if (power(j.kind)) {
        Vector3 size{.022f,.016f,.007f};
        if(fabsf(n.x)>.7f)size={.007f,.016f,.022f};
        DrawCubeV(center,size,j.powered?Color{92,162,115,255}:Color{58,62,68,255});
        if(active) DrawCubeWiresV(center,vmul(size,1.30f),edge);
        return;
    }
    // Realistic receptacle scale, matte plate and dark inset instead of
    // permanent colored highlights or floating spheres.
    const bool outlet=j.kind==Kind::Outlet;
    float w=outlet?.105f:ac(j.kind)?.064f:.052f;
    float h=outlet?.084f:ac(j.kind)?.040f:.022f;
    Vector3 plate{w,h,.009f};
    if (fabsf(n.y)>.7f) plate={w,.009f,h};
    else if (fabsf(n.x)>.7f) plate={.009f,h,w};
    bool rendered=false;
    if(outlet){
        rlPushMatrix();rlTranslatef(center.x,center.y,center.z);
        // Model face is -Z; use the actual jack normal for wall / tabletop sockets.
        const float q=acosf(clampf(-n.z,-1,1))*180.f/PI;
        Vector3 axis={n.y,-n.x,0};const float m=vlen(axis);
        axis=m>.00001f?vmul(axis,1/m):Vector3{0,1,0};
        if(q>.001f)rlRotatef(q,axis.x,axis.y,axis.z);
        rendered=drawAsset3D("socket",{0,0,.002f},{w,h,.019f});
        rlPopMatrix();
    }
    if(!rendered)DrawCubeV(center,plate,outlet?Color{182,184,179,255}:Color{76,79,84,255});
    if(!rendered&&!connected(j)) {
        Vector3 recess{w*.69f,h*.65f,.004f};
        if(fabsf(n.y)>.7f)recess={w*.69f,.004f,h*.65f};
        else if(fabsf(n.x)>.7f)recess={.004f,h*.65f,w*.69f};
        DrawCubeV(vadd(center,vmul(n,.005f)),recess,Color{15,17,20,255});
    }
    if(active||selected||ready) DrawCubeWiresV(vadd(center,vmul(n,.006f)),vmul(plate,1.13f),edge);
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
    test(pick(fixture,{0,1.5f,1},{0,0,-1})==Ref{Kind::DeviceAC,0},"camera aim selects actual AC contact");
    test(pick(fixture,{.2f,1.5f,1},{0,0,-1})==Ref{Kind::PCVideo,0},"precise connector aim beats nearby screen");
    test(!valid(pick(fixture,{0,1.5f,-1},{0,0,1})),"rear face cannot be chosen through device");
    test(!valid(pick(fixture,{0,1.5f,REACH+.5f},{0,0,-1})),"far cable connector not interactable");
    // Real adapter integration in the initial room, independent of graphics
    // input. Verify the fixture's actual AC and display state.
    buildScene();
    cablingReset();refresh();
    const int pc=findDevice("pc1");
    const auto aimsAtRealJack=[&](Ref target) {
        const auto* j=get(target);
        return j && vlen(j->normal)>.9f &&
               pick(jacks,vadd(j->pos,vmul(j->normal,.7f)),vmul(j->normal,-1))==target;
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
    buildScene();
    cablingReset();
    return errors;
}
