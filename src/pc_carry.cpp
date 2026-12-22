#include "pc_carry.hpp"
#include "network.hpp"
#include "player.hpp"
#include "app.hpp"
#include "ui_draw.hpp"
#include "world.hpp"
#include "workshop.hpp"
#include <map>
#include <sstream>
#include <ostream>
#include <iomanip>

namespace {
struct DockState {
    int support = -1;
    int rotation = 0;
    Vector3 pos{};
    bool detached = false;
};
std::map<int, DockState> docked;
int held = -1, heldRotation = 0;
struct Preview { bool target = false, valid = false; int support = -1, rot = 0; Vector3 pos{}; std::string reason; };
Preview preview;
constexpr float halfWidth=.135f, halfDepth=.245f, halfHeight=.26f, carryReach=3.0f;
bool pc(int d) { return d>=0 && d<(int)gDevs.size() && gDevs[d].kind=="pc"; }
int normRot(int r) { return (r%4+4)%4; }
Vector3 rotate(Vector3 v,int r) {
    switch(normRot(r)) { case 1:return {v.z,v.y,-v.x}; case 2:return {-v.x,v.y,-v.z}; case 3:return {-v.z,v.y,v.x}; default:return v; }
}
AABB2 footprint(Vector3 p,int rot) {
    float x=halfWidth,z=halfDepth; if (rot%2) std::swap(x,z);
    return {p.x-x,p.z-z,p.x+x,p.z+z};
}
bool overlaps(AABB2 a,AABB2 b,float gap=.035f) {
    return a.x0 < b.x1+gap && a.x1 > b.x0-gap && a.z0 < b.z1+gap && a.z1 > b.z0-gap;
}
bool within(AABB2 a,AABB2 b) {
    constexpr float g=.03f;
    return a.x0>=b.x0+g && a.x1<=b.x1-g && a.z0>=b.z0+g && a.z1<=b.z1-g;
}
std::vector<CarryDesk> desks() {
    auto result=workshopPcCarryDesks();
    result.push_back({PcDeskLeft,{-5.65f,-4.29f,-2.95f,-3.11f},.79f,0});
    result.push_back({PcDeskRight,{2.95f,-4.29f,5.65f,-3.11f},.79f,0});
    result.push_back({PcDeskService,{-1.225f,-4.80f,1.225f,-3.70f},PcServiceDesk.y,0});
    return result;
}
bool finite(Vector3 p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z); }
void report(std::string* why,const std::string& reason) { if(why) *why=reason; }
bool pointOnDesk(int dev,int support,Vector3& p,int rot,std::string& reason,bool checkPC=true) {
    if(!pc(dev)||rot<0||rot>3||!finite(p)) { reason="Некорректная позиция."; return false; }
    auto list=desks();
    auto it=std::find_if(list.begin(),list.end(),[&](CarryDesk d){return d.support==support;});
    if(it==list.end()) { reason="Нет подходящей столешницы."; return false; }
    p.y=it->topY+halfHeight;
    if(!within(footprint(p,rot),it->bounds)) { reason="Корпус должен целиком помещаться на столе."; return false; }
    if(checkPC && support==PcDeskService && pcCarryBenchDev()>=0 && pcCarryBenchDev()!=dev) {
        reason="Сервисный стол уже занят системным блоком."; return false;
    }
    if(checkPC && pcCarryOccupied(footprint(p,rot),dev)) { reason="Место занято другим ПК."; return false; }
    if(!workshopPcCarryDockFree(dev,support,p,rot,reason)) return false;
    return true;
}
void relocate(int d,int support,Vector3 pos,int rot) {
    // Preserve all network config, DHCP settings, MACs, hardware and identity: update only physical anchors.
    gDevs[d].body=pos;
    gDevs[d].labelPos=vadd(pos,{0,.60f,0});
    for(int p:gDevs[d].ports) {
        if(p<0||p>=(int)gPorts.size()) continue;
        auto& port=gPorts[p];
        if(port.parent>=0)continue;
        port.pos=vadd(pos,rotate({0,-.12f,halfDepth+.005f},rot));
        port.normal=rotate({0,0,1},rot);
    }
    docked[d]={support,rot,pos,false};
}
int pickCase() {
    Camera3D cam=playerCamera(); Vector3 fwd=playerForward();
    Ray ray{cam.position,fwd}; int best=-1; float distance=carryReach;
    for(int d=0;d<(int)gDevs.size();++d) if(pc(d)) {
        auto state=docked.find(d);
        if(state!=docked.end()&&state->second.detached)continue;
        const Vector3 pos=gDevs[d].body; const AABB2 b=footprint(pos,pcCarryRotation(d));
        // A little padding for the small case (no projected label or distant PC shortcuts).
        RayCollision hit=GetRayCollisionBox(ray,{{b.x0-.035f,pos.y-halfHeight-.03f,b.z0-.035f}, {b.x1+.035f,pos.y+halfHeight+.03f,b.z1+.035f}});
        if(hit.hit&&hit.distance<distance) { distance=hit.distance;best=d; }
    }
    return best;
}
Preview aim() {
    Preview r; r.rot=heldRotation;
    if(!pc(held))return r;
    const Camera3D cam=playerCamera(); const Vector3 fwd=playerForward();
    if(fwd.y>=-.025f) { r.reason="Наведите прицел на столешницу.";return r; }
    float closest=carryReach+.01f;
    for(const auto& desk:desks()) {
        const float t=(desk.topY-cam.position.y)/fwd.y;
        if(t<=0||t>carryReach||t>=closest) continue;
        Vector3 p=vadd(cam.position,vmul(fwd,t));
        if(p.x<desk.bounds.x0||p.x>desk.bounds.x1||p.z<desk.bounds.z0||p.z>desk.bounds.z1)continue;
        closest=t;r.support=desk.support;r.pos=p;r.target=true;
    }
    if(r.target)r.valid=pointOnDesk(held,r.support,r.pos,r.rot,r.reason);
    else r.reason="Подойдите к свободной столешнице.";
    return r;
}
void ghost(Vector3 p,int rot,bool valid) {
    Vector3 size{2*halfWidth,2*halfHeight,2*halfDepth}; if(rot%2)std::swap(size.x,size.z);
    Color c=valid?NC_GREEN:NC_RED;
    DrawCube(p,size.x,size.y,size.z,ColorAlpha(c,.21f));
    DrawCubeWires(p,size.x+.01f,size.y+.01f,size.z+.01f,c);
}
}

void pcCarryReset() { docked.clear();held=-1;heldRotation=0;preview={}; }
bool pcCarryActive() {return pc(held);}
bool pcCarryIsHeld(int dev) {return pcCarryActive()&&held==dev;}
bool pcCarryManaged(int dev) {return pcCarryIsHeld(dev)||docked.find(dev)!=docked.end();}
void pcCarryMarkSeedDetached(int dev) {if(pc(dev))docked[dev]={-1,pcCarryRotation(dev),gDevs[dev].body,true};}
int pcCarryDock(int dev) {
    auto it=docked.find(dev);
    return pcCarryIsHeld(dev)||it==docked.end()||it->second.detached ? -1 : it->second.support;
}
int pcCarryBenchDev() {
    for(const auto& e:docked)if(pc(e.first)&&!pcCarryIsHeld(e.first)&&!e.second.detached&&e.second.support==PcDeskService)return e.first;
    return -1;
}
int pcCarryRotation(int dev) {
    auto it=docked.find(dev);if(it!=docked.end()) return it->second.rotation;
    if(pc(dev))for(int pi:gDevs[dev].ports) if(pi>=0&&pi<(int)gPorts.size()&&gPorts[pi].parent<0) {
        const auto n=gPorts[pi].normal;
        if(std::abs(n.x)>std::abs(n.z))return n.x>0?1:3;
        return n.z>=0?0:2;
    }
    return 0;
}
bool pcCarryOccupied(AABB2 rectangle,int exceptDev) {
    for(int d=0;d<(int)gDevs.size();++d)if(pc(d)&&d!=exceptDev&&!pcCarryIsHeld(d)) {
        auto it=docked.find(d);if(it!=docked.end()&&it->second.detached)continue;
        if(overlaps(rectangle,footprint(gDevs[d].body,pcCarryRotation(d))))return true;
    }
    return false;
}
bool pcCarryBegin(int dev,std::string* reason) {
    if(!pc(dev)||pcCarryActive()) {report(reason,"Нельзя поднять этот предмет."); return false;}
    std::string why;
    if(!workshopPcCarryAllowed(dev,why)) {report(reason,why);return false;}
    for(int i:gDevs[dev].ports) if(i>=0&&i<(int)gPorts.size()&&gPorts[i].link>=0) {
        report(reason,"Отсоедините все Ethernet-кабели, даже неактивные.");return false;
    }
    heldRotation=pcCarryRotation(dev);held=dev;preview={};
    gPending=-1;gHover=-1;gHoverDev=-1;
    return true;
}
bool pcCarryAcceptNewCase(int dev) {
    if(!pcCarryBegin(dev))return false;
    pcCarryMarkSeedDetached(dev);
    return true;
}
bool pcCarryPlace(int support,Vector3 pos,int rotation,std::string* reason) {
    std::string why;
    if(!pcCarryActive()||!pointOnDesk(held,support,pos,rotation,why)) {report(reason,why.empty()?"В руках нет системного блока.":why);return false;}
    const int d=held;relocate(d,support,pos,rotation);held=-1;preview={};return true;
}
bool pcCarryHandleG() {
    if(!pcCarryActive()) {
        int d=pickCase();if(d<0)return false;
        std::string why;
        if(pcCarryBegin(d,&why))addToast("В руках "+gDevs[d].label+". Подойдите к столу и нажмите G.",NC_GREEN);
        else addToast(why,NC_AMBER);
        return true;
    }
    preview=aim();std::string why;
    if(preview.valid&&pcCarryPlace(preview.support,preview.pos,preview.rot,&why))addToast("Системный блок установлен на стол.",NC_GREEN);
    else addToast(why.empty()?preview.reason:why,NC_AMBER);
    return true;
}
void pcCarryUpdate() {if(pcCarryActive()){if(IsKeyPressed(KEY_R))heldRotation=normRot(heldRotation+1);preview=aim();}}
void pcCarryDrawWorld() {
    // Permanent ESD service bench: open top, feet, tool mat and underside power rail.
    const Vector3 p=PcServiceDesk; const Color metal{60,71,82,255}, surface{48,80,74,255};
    DrawCube({p.x,p.y-.035f,p.z},2.45f,.07f,1.10f,surface);
    DrawCube({p.x+.48f,p.y+.002f,p.z},1.20f,.014f,.92f,{27,52,48,255});
    for(float x:{-1.11f,1.11f})for(float z:{-.46f,.46f})DrawCube({x,.37f,p.z+z},.08f,.74f,.08f,metal);
    DrawCube({0,.16f,p.z-.51f},1.70f,.10f,.13f,metal);
    const Vector3 m=PcServiceMonitor;
    DrawCube({m.x,.83f,m.z},.37f,.03f,.23f,metal);
    DrawCube({m.x,.98f,m.z},.07f,.29f,.07f,metal);
    DrawCube(m,.77f,.48f,.07f,{31,37,44,255});
    const bool lit=workshopDisplayOnline(-2), boot=workshopDisplayBooted(-2);
    DrawCube(vadd(m,{0,0,.041f}),.70f,.41f,.012f,lit?Color{14,47,45,255}:Color{12,18,23,255});
    if(lit&&boot) {
        DrawCube(vadd(m,{-.02f,.14f,.049f}),.61f,.026f,.004f,{92,180,158,255});
        for(int i=0;i<4;i++)DrawCube(vadd(m,{-.10f,.07f-i*.065f,.049f}),.35f+(i%2)*.12f,.014f,.004f,{91,153,131,255});
    }
    DrawCube(vadd(m,{.34f,-.21f,.048f}),.020f,.010f,.008f,workshopMonitorLight(-2));
    for(const auto& e:docked)if(pc(e.first)&&!pcCarryIsHeld(e.first)&&!e.second.detached)workshopPcDrawTower(e.first,e.second.pos,e.second.rotation);
    if(pcCarryActive()) {
        if(preview.target)ghost(preview.pos,preview.rot,preview.valid);
        const Camera3D cam=playerCamera();Vector3 f=playerForward();Vector3 h{f.x,0,f.z};
        float m=vlen(h);h=m>.01f?vmul(h,1/m):Vector3{0,0,-1};Vector3 right{-h.z,0,h.x};
        // Keep the carried crate low and close, not blocking the crosshair.
        Vector3 p=vadd(cam.position,vadd(vmul(h,.65f),vadd(vmul(right,.30f),{0,-.53f,0})));
        int worldRot=(int)std::lround(std::atan2(h.x,h.z)/1.57079632679f);
        workshopPcDrawTower(held,p,normRot(worldRot+heldRotation));
    }
}
void pcCarryDrawHud() {
    if(!pcCarryActive())return;
    const float w=(float)GetScreenWidth(),h=(float)GetScreenHeight();
    DrawCircle((int)(w*.5f),(int)(h*.5f),3,NC_WHITE);
    PillStyle p; p.border=preview.valid?NC_GREEN:NC_AMBER;
    DrawPillC(gFontBold,17,"В руках: "+gDevs[held].label+"  |  G — поставить  /  R — повернуть",w*.5f,h-84,p);
    DrawPillC(gFontReg,15,preview.valid?"Свободное место на столешнице":preview.reason,w*.5f,h-43,p);
}
void pcCarryWrite(std::ostream& out) {
    for(const auto& e:docked)if(pc(e.first)&&!e.second.detached) {
        const auto& d=e.second;
        out<<"workshop_carry "<<gDevs[e.first].id<<' '<<d.support<<' '<<d.rotation<<' '<<std::setprecision(9)<<d.pos.x<<' '<<d.pos.y<<' '<<d.pos.z<<'\n';
    }
    // A held PC remains held after loading; it must never be silently duplicated or dropped on an occupied desk.
    if(pcCarryActive())out<<"workshop_carry_held "<<gDevs[held].id<<' '<<heldRotation<<'\n';
}
bool pcCarryRead(const std::string& line) {
    std::istringstream in(line);std::string key,id;in>>key>>id;
    if(key!="workshop_carry"&&key!="workshop_carry_held")return false;
    int d=findDevice(id.c_str());if(!pc(d))return false;
    if(key=="workshop_carry_held") {
        int r;if(!(in>>r)||r<0||r>3||pcCarryActive())return false;
        held=d;heldRotation=r;preview={};return true;
    }
    int support,rotation;Vector3 p{};
    if(!(in>>support>>rotation>>p.x>>p.y>>p.z))return false;
    std::string why;
    // During load another relocated PC may temporarily occupy its old position; all records
    // restore before interaction. Check actual support and accessories, but permit this transient overlap.
    if(!pointOnDesk(d,support,p,rotation,why,false))return false;
    relocate(d,support,p,rotation);return true;
}
int pcCarryTests() {
    int failed=0;auto check=[&](bool ok,const char* name){std::printf("[%s] %s\n",ok?" OK ":"FAIL",name);if(!ok)++failed;};
    buildScene();const int d=findDevice("pc1"), port=findPort("pc1","eth0");std::string why;
    check(!pcCarryBegin(d,&why),"carry rejects PC with cables/power");
    // Use real workshop state loader to disconnect mains/video; Ethernet must be removed separately.
    workshopRead(fmt("workshop_machine %d -1 0 0 1 1 1 1 1 1 1 1 1 1 1 1",d));
    workshopRead("workshop_monitor 0 7 -1 1");
    check(!pcCarryBegin(d,&why),"inactive Ethernet cable still blocks pickup");
    disconnectPort(port);
    check(pcCarryBegin(d,&why)&&pcCarryIsHeld(d)&&pcCarryManaged(d),"physical PC lifted without changing identity");
    check(!pcCarryPlace(PcDeskService,{3,0,-4.25f},0,&why)&&pcCarryActive(),"outside tabletop rejected");
    check(pcCarryPlace(PcDeskService,{.60f,0,-4.25f},1,&why)&&pcCarryBenchDev()==d&&!pcCarryActive(),"service desk docking");
    check(gPorts[port].normal.x>.9f&&std::abs(gPorts[port].pos.x-gDevs[d].body.x-.25f)<.01f&&findDevice("pc1")==d,"rotated physical port, same device ID");
    check(pcCarryOccupied({.3f,-4.5f,.9f,-4.f}),"dock footprint blocks overlap");
    std::ostringstream saved;pcCarryWrite(saved);
    pcCarryReset();std::istringstream lines(saved.str());std::string line;
    bool ok=true;while(std::getline(lines,line))ok=pcCarryRead(line)&&ok;
    check(ok&&pcCarryBenchDev()==d&&pcCarryManaged(d),"stable service dock save/restore");
    check(pcCarryBegin(d,&why),"service case can be picked up again while unplugged");
    std::ostringstream inHand;pcCarryWrite(inHand);
    pcCarryReset();std::istringstream heldLines(inHand.str());ok=true;
    while(std::getline(heldLines,line))ok=pcCarryRead(line)&&ok;
    check(ok&&pcCarryIsHeld(d)&&pcCarryBenchDev()==-1,"held case is restored as held, not a second tower");
    check(!pcCarryPlace(PcDeskRight,{3.42f,0,-3.55f},0,&why),"occupied original workstation cannot receive another PC");
    check(pcCarryPlace(PcDeskLeft,{-3.42f,0,-3.55f},0,&why)&&pcCarryDock(d)==PcDeskLeft&&!pcCarryActive(),"return case to vacant original workstation");
    check(!pcCarryOccupied({.3f,-4.5f,.9f,-4.f}),"service surface released when PC returned");
    buildScene();return failed;
}
