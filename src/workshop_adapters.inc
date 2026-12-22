// Bridge the world-space equipment systems to the one authoritative workshop model.
// Included at the end of workshop.cpp; these functions do not operate on the host's network.
bool workshopStoreSku(int item) {
    if(item<0 || item>=Count || stock[item]>=maxStock) return false;
    ++stock[item]; return true;
}
Vector3 workshopServiceBenchPos(){ return PcServiceDesk; }
std::vector<std::pair<AABB2,float>> workshopPhysicalSurfaces(){
    std::vector<std::pair<AABB2,float>> out{{deliveryBounds(),.815f},{{-5.65f,-4.29f,-2.95f,-3.11f},.79f},
        {{2.95f,-4.29f,5.65f,-3.11f},.79f},{{PcServiceDesk.x-1.225f,PcServiceDesk.z-.55f,PcServiceDesk.x+1.225f,PcServiceDesk.z+.55f},PcServiceDesk.y}};
    for(const auto& f:furniture) if(baseItem(f.type))out.push_back({footprint(f.type,f.pos,f.rotation),f.type==Desk?.815f:2.f});
    return out;
}
// Physical support surfaces and non-solid furniture obstructions for external cable path planning.
// This uses current placement transforms and the same exact authored dimensions as drawWorld.
namespace {
AABB2 cableBounds(Vector3 root,int rot,Vector3 offset,float w,float dep) {
    Vector3 pos=localToWorld(root,rot,offset);
    if(rot%2)std::swap(w,dep);
    return {pos.x-w*.5f,pos.z-dep*.5f,pos.x+w*.5f,pos.z+dep*.5f};
}
void cableOutletGeometry(std::vector<CableSupport>* surfaces,std::vector<CableObstacle>* obstacles) {
    // Permanently mounted floor outlet boxes are rendered in workshopDrawWorld; dynamic
    // outlets share a continuous rail and bench outlets share the service power strip.
    for(const Vector3& p:outlets)if(p.y>=.09f) {
        AABB2 b{p.x-.085f,p.z-.075f,p.x+.085f,p.z+.075f};
        if(surfaces)surfaces->push_back({b,p.y-.018f});
        if(obstacles) {
            obstacles->push_back({b,0.f,p.y-.018f});
            obstacles->push_back({{p.x-.10f,p.z-.09f,p.x+.10f,p.z+.09f},0.f,.024f});
        }
    }
    for(const auto& f:furniture)if(baseItem(f.type)) {
        const float z=f.type==Desk?-.53f:-.36f,w=f.type==Desk?1.64f:.96f;
        AABB2 b=cableBounds(f.pos,f.rotation,{0,0,z},w,.18f);
        if(surfaces)surfaces->push_back({b,.052f});
        if(obstacles)obstacles->push_back({b,0,.052f});
    }
    const AABB2 benchRail{-0.85f,PcServiceDesk.z-.60f,.85f,PcServiceDesk.z-.42f};
    if(surfaces)surfaces->push_back({benchRail,.122f});
    if(obstacles)obstacles->push_back({benchRail,0,.122f});
}
}
void workshopCableSupports(std::vector<CableSupport>& out) {
    worldDeskCableGeometry(deliveryPos,2.1f,1.15f,.815f,0,&out,nullptr);
    for(const auto& f:furniture) {
        if(f.type==Desk)worldDeskCableGeometry(f.pos,2.1f,1.15f,.815f,f.rotation,&out,nullptr);
        else if(f.type==Rack) {
            worldRackCableGeometry(f.pos,1.05f,.76f,f.rotation,&out,nullptr);
            for(Item t:{Switch,Router})out.push_back({cableBounds(f.pos,f.rotation,{},.96f,.72f),itemY(t)-itemSize(t).y*.5f});
        }
    }
    cableOutletGeometry(&out,nullptr);
}
void workshopCableObstacles(std::vector<CableObstacle>& out) {
    worldDeskCableGeometry(deliveryPos,2.1f,1.15f,.815f,0,nullptr,&out);
    for(const auto& f:furniture) {
        if(f.type==Desk)worldDeskCableGeometry(f.pos,2.1f,1.15f,.815f,f.rotation,nullptr,&out);
        else if(f.type==Rack) {
            worldRackCableGeometry(f.pos,1.05f,.76f,f.rotation,nullptr,&out);
            for(Item t:{Switch,Router}) {
                const float top=itemY(t)-itemSize(t).y*.5f;
                out.push_back({cableBounds(f.pos,f.rotation,{},.96f,.72f),top-.028f,top});
            }
        }else if(f.type==Switch||f.type==Router) {
            Vector3 size=itemSize(f.type);
            out.push_back({cableBounds(f.pos,f.rotation,{0,0,RackDeviceDepthCenter},size.x,size.z),f.pos.y-size.y*.5f,f.pos.y+size.y*.5f});
        }
    }
    for(int i=0;i<(int)displays.size();++i) {
        int rot=0;for(const auto& f:furniture)if(f.type==Monitor&&f.dev==i){rot=f.rotation;break;}
        worldMonitorCableGeometry(displays[i].pos,i<2?.86f:.76f,i<2?.79f:.815f,rot,out);
    }
    worldMonitorCableGeometry(PcServiceMonitor,.77f,PcServiceDesk.y,0,out);
    cableOutletGeometry(nullptr,&out);
}
bool workshopPcAtBench(int dev){return pc(dev)&&pcCarryBenchDev()==dev&&!pcCarryIsHeld(dev);}
bool workshopPcPanelOpen(int dev){return pc(dev) && dev<(int)machines.size() && machines[dev].panel;}
bool workshopServiceCaseOpen(int dev){return workshopPcPanelOpen(dev);}
bool workshopServiceCanWork(int dev){return workshopPcAtBench(dev)&&!machines[dev].on&&machines[dev].outlet<0;}
bool workshopServiceSetCase(int dev,bool open){
    if(!workshopServiceCanWork(dev))return false;
    machines[dev].panel=open;return true;
}
bool workshopServicePart(int dev,int item){return pc(dev)&&dev<(int)machines.size()&&item>=0&&item<PC&&machines[dev].parts[item];}
bool workshopServiceCableEnd(int d,int i,int e){
    return pc(d)&&d<(int)machines.size()&&i>=ATX&&i<=FanCable&&e>=0&&e<2&&(machines[d].ends[i-ATX]&(1<<e));
}
namespace {
bool canServiceOpenCase(int d){return workshopServiceCanWork(d)&&machines[d].panel;}
int cableSocket(int cable,int end){
    // End 0 is the board/PSU/controller side as labelled in servicebench; returned dependency is present hardware.
    const int owners[5][2]={{PSU,Board},{PSU,Board},{Board,SSD},{PSU,SSD},{Board,Cooler}};
    return owners[cable-ATX][end];
}
}
bool workshopServiceSetCableEnd(int d,int i,int end,bool connect){
    if(!canServiceOpenCase(d)||i<ATX||i>FanCable||end<0||end>1)return false;
    auto& m=machines[d];auto& mask=m.ends[i-ATX];const unsigned char bit=static_cast<unsigned char>(1<<end);
    if(connect==((mask&bit)!=0))return false;
    if(connect){
        if(!m.parts[cableSocket(i,end)])return false;
        if(!mask && !parcelConsumeHeld(i))return false;
        mask|=bit;
    }else{
        if(mask==bit && !parcelTrySpawnHeld(i))return false;
        mask=static_cast<unsigned char>(mask & ~bit);
    }
    m.parts[i]=mask==3;refresh();return true;
}
bool workshopServiceInstallPart(int d,int i){
    if(!canServiceOpenCase(d)||i<Board||i>NIC)return false;
    auto& m=machines[d];if(m.parts[i])return false;
    if((i==CPU||i==Cooler||i==RAM||i==NIC)&&!m.parts[Board])return false;
    if(i==Cooler&&!m.parts[CPU])return false;
    if(!parcelConsumeHeld(i))return false;
    m.parts[i]=true;refresh();return true;
}
bool workshopServiceRemovePart(int d,int i){
    if(!canServiceOpenCase(d)||i<Board||i>NIC||parcelHeldSku()>=0)return false;
    auto& m=machines[d];if(!m.parts[i])return false;
    if(i==Board && (m.parts[CPU]||m.parts[Cooler]||m.parts[RAM]||m.parts[NIC]))return false;
    if(i==CPU&&m.parts[Cooler])return false;
    for(int wire=ATX;wire<=FanCable;++wire)for(int e=0;e<2;++e)
        if(cableSocket(wire,e)==i && workshopServiceCableEnd(d,wire,e))return false;
    if(!parcelTrySpawnHeld(i))return false;
    m.parts[i]=false;refresh();return true;
}
bool workshopPcCarryAllowed(int d,std::string& reason){
    if(!pc(d)){reason="Это не переносимый системный блок.";return false;}
    if(machines[d].on || machines[d].outlet>=0){reason="Выключите ПК и отсоедините сетевой шнур питания.";return false;}
    if(machines[d].panel){reason="Закройте боковую крышку перед переноской.";return false;}
    if(benchScreen.pc==d || std::any_of(displays.begin(),displays.end(),[&](const Display& m){return m.pc==d;})){
        reason="Отсоедините HDMI от системного блока.";return false;}
    for(int p:gDevs[d].ports)if(p>=0 && p<(int)gPorts.size()&&gPorts[p].link>=0){reason="Отсоедините Ethernet от системного блока.";return false;}
    if(parcelHeldSku()>=0){reason="Сначала освободите руки.";return false;}
    reason.clear();return true;
}
std::vector<CarryDesk> workshopPcCarryDesks(){
    std::vector<CarryDesk> out;
    for(int i=0;i<(int)furniture.size();++i){auto& f=furniture[i]; if(f.type==Desk)out.push_back({i,footprint(Desk,f.pos,f.rotation),.815f,f.rotation});}
    return out;
}
bool workshopServerCarryAllowed(int d,std::string& reason){
    if(!valid(d)||gDevs[d].id!="srv1"||d>=(int)machines.size()){reason="Сервер не найден.";return false;}
    if(machines[d].on||machines[d].outlet>=0){reason="Выключите сервер и отсоедините сетевой шнур питания.";return false;}
    if(parcelHeldSku()>=0||pcCarryActive()){reason="Сначала освободите руки.";return false;}
    for(int p:gDevs[d].ports)if(p>=0&&p<(int)gPorts.size()&&gPorts[p].link>=0){reason="Отсоедините все Ethernet-кабели сервера.";return false;}
    reason.clear();return true;
}
std::vector<ServerSupport> workshopServerSupports(){
    std::vector<ServerSupport> out;for(int i=0;i<(int)furniture.size();i++){const auto&f=furniture[i];if(f.type==Desk||f.type==Rack)out.push_back({i,footprint(f.type,f.pos,f.rotation),f.pos,f.type==Rack?.32f:.815f,f.type==Rack?(f.rotation+2)%4:f.rotation,f.type==Rack});}return out;
}
bool workshopServerDockFree(int id,AABB2 box,std::string& reason){
    if(id==ServerOriginalRack||(id>=0&&id<(int)furniture.size()&&furniture[id].type==Rack)){reason.clear();return true;}
    auto monitorConflict=[&](Vector3 p,int rot){return intersects(box,footprint(Monitor,p,rot),.04f);};
    if(id==PcDeskService){if(monitorConflict(PcServiceMonitor,0)){reason="На верстаке стоит монитор.";return false;}}
    else if(id==PcDeskLeft||id==PcDeskRight){int mi=id==PcDeskLeft?0:1;float cx=mi==0?-4.3f:4.3f;
        if(monitorConflict(displays[mi].pos,0)){reason="На столе стоит монитор.";return false;}
        if(intersects(box,{cx-.35f,-3.53f,cx+.35f,-3.26f},.03f)){reason="Здесь уже клавиатура.";return false;}}
    else if(id>=0&&id<(int)furniture.size()&&furniture[id].type==Desk){for(auto&f:furniture)if(f.parent==id&&f.type==Monitor&&monitorConflict(f.pos,f.rotation)){reason="На столе стоит монитор.";return false;}}
    else{reason="Нет подходящей опоры для сервера.";return false;}reason.clear();return true;
}
bool workshopPcCarryDockFree(int dev,int support,Vector3 body,int rotation,std::string& reason){
    const auto b=footprint(PC,body,rotation);
    if(serverMoveOccupied(b)){reason="Место занято сервером.";return false;}
    (void)dev; // active PC occupancy is checked in pcCarryPlace, not while restoring a layout
    auto monitorConflict=[&](Vector3 p,int rot){return intersects(b,footprint(Monitor,p,rot),.04f);};
    if(support==PcDeskService){if(monitorConflict(PcServiceMonitor,0)){reason="На этом месте стоит тестовый монитор.";return false;}}
    else if(support==PcDeskLeft||support==PcDeskRight){
        const int mi=support==PcDeskLeft?0:1;
        if(monitorConflict(displays[mi].pos,0)){reason="На этом месте стоит монитор.";return false;}
        const float cx=mi==0?-4.3f:4.3f;
        if(intersects(b,{cx-.35f,-3.53f,cx+.35f,-3.26f},.03f)){reason="Здесь лежит клавиатура.";return false;}
    }else if(support>=0 && support<(int)furniture.size()&&furniture[support].type==Desk){
        for(const auto& f:furniture)if(f.parent==support&&f.type==Monitor&&monitorConflict(f.pos,f.rotation)){
            reason="На этом месте стоит монитор.";return false;}
    }else {reason="У корпуса нет подходящей опоры.";return false;}
    reason.clear();return true;
}
void workshopPcDrawTowerYaw(int d,Vector3 pos,float yaw){
    if(!pc(d)||(serviceActive()&&workshopPcAtBench(d)))return;
    drawTower(pos,d,yaw);
}
void workshopPcDrawTower(int d,Vector3 pos,int rotation){ workshopPcDrawTowerYaw(d,pos,90.f*rotation); }
int workshopMonitorCount(){return (int)displays.size();}
int workshopMonitorPc(int id){auto m=display(id);return m?m->pc:-1;}
int workshopMonitorForPc(int d){if(!pc(d))return -1;if(benchScreen.pc==d)return benchMonitorId; for(int i=0;i<(int)displays.size();++i)if(displays[i].pc==d)return i;return -1;}
MonitorState workshopMonitorState(int i){
    auto m=display(i);if(!m||m->outlet<0||!m->on)return MonitorState::Off;
    if(!workshopDisplayOnline(i))return MonitorState::NoSignal;
    return workshopDisplayBooted(i)?MonitorState::Desktop:MonitorState::Bios;
}
std::vector<std::string> workshopPcStatus(int d){
    if(!pc(d))return {};
    std::vector<std::string> lines={gDevs[d].label+" / "+gDevs[d].hostname, bootStatus(machines[d])};
    for(int i=0;i<PC;++i)lines.emplace_back(std::string(names[i])+"  "+(machines[d].parts[i]?"OK":"—"));
    return lines;
}

namespace {
using K=CableJackKind;
constexpr K NoJack=K::None;
int deviceRot(int id){
    if(id==serverMoveDev())return serverMoveRotation();
    if(pc(id)&&pcCarryManaged(id))return pcCarryRotation(id);
    for(const auto& f:furniture)if(f.type!=Monitor&&f.dev==id && f.dev>=0)return f.rotation;
    return 0;
}
int monitorRot(int id){ for(const auto& f:furniture)if(f.type==Monitor&&f.dev==id && id>=0)return f.rotation;return 0;}
struct ConnectorHost {
    const char* asset=nullptr;
    Vector3 center{},size{};
    float yaw=0;
};
ConnectorHost deviceHost(int d){
    if(!valid(d))return {};
    const auto& dev=gDevs[d];const auto rot=deviceRot(d);
    if(pc(d))return {machines[d].panel?"pc_open":"pc_case",dev.body,{.27f,.52f,.49f},90.f*rot};
    if(dev.id=="sw1")return {"switch",{0,1.45f,-5.86f},{1.f,.17f,.26f},180.f};
    if(dev.id=="r1")return {"router",{6.1f,1.48f,-5.86f},{.74f,.15f,.26f},180.f};
    if(dev.id=="isp1")return {"router",{7.f,1.62f,-5.86f},{.34f,.22f,.22f},180.f};
    // Functional chassis plus its attached patch strip share serverMove's physical dock.
    if(dev.id=="srv1")return {"server",serverMoveCenter(),ServerAssetSize,90.f*serverMoveRotation()};
    if(dev.id=="prn1")return {"printer",{6.30f,1.345f,4.30f},{.64f,.40f,.46f},0.f};
    if(dev.kind=="switch"||dev.kind=="router")
        return {dev.kind=="switch"?"switch":"router",dev.body,
                itemSize(dev.kind=="switch"?Switch:Router),90.f*rot+180.f};
    return {};
}
ConnectorHost monitorHost(int id){
    auto* m=display(id);if(!m)return {};
    const float w=id==benchMonitorId?.77f:(id<2?.86f:.76f);
    const float top=id==benchMonitorId?PcServiceDesk.y:(id<2?.79f:.815f);
    const float h=std::max(.50f,(m->pos.y-top)/.684f),dep=.24f;
    const int rot=monitorRot(id);
    return {"monitor",localToWorld(m->pos,rot,{0,-h*.184f,.03f-dep*.499f}),
            {w,h,dep},90.f*rot+180.f};
}
Vector3 hostTurn(const ConnectorHost& host,Vector3 p){
    const float r=host.yaw*DEG2RAD;
    return {p.x*cosf(r)+p.z*sinf(r),p.y,-p.x*sinf(r)+p.z*cosf(r)};
}
Vector3 hostPoint(const ConnectorHost& host,Vector3 normalized){
    return vadd(host.center,hostTurn(host,{normalized.x*host.size.x,normalized.y*host.size.y,normalized.z*host.size.z}));
}
Vector3 deviceNormal(K k,int d){
    const auto host=deviceHost(d);
    if(pc(d)) return hostTurn(host,{0,0,k==K::DevicePower?-1.f:1.f});
    if(gDevs[d].kind=="printer")return {0,0,k==K::DevicePower?-1.f:1.f};
    // Network devices are wall/rack-mounted, so accessible IEC sockets and power controls are on the front.
    return hostTurn(host,{0,0,-1});
}
Vector3 deviceJack(K k,int d){
    const auto host=deviceHost(d);
    if(pc(d)){
        if(k==K::DeviceAC)return localToWorld(gDevs[d].body,deviceRot(d),PcTowerAcOffset);
        if(k==K::PCVideo)return localToWorld(gDevs[d].body,deviceRot(d),PcTowerVideoOffset);
        return localToWorld(gDevs[d].body,deviceRot(d),PcTowerPowerOffset);
    }
    const auto& dev=gDevs[d];
    if(dev.kind=="printer")return hostPoint(host,k==K::DevicePower?Vector3{.4f,.376f,-.362f}:Vector3{-.32f,-.30f,.515f});
    if(dev.kind=="server")return hostPoint(host,k==K::DevicePower?Vector3{.41f,.20f,-.505f}:Vector3{-.37f,-.15f,-.505f});
    if(dev.kind=="isp")return hostPoint(host,k==K::DevicePower?Vector3{-.33f,.22f,-.505f}:Vector3{.33f,-.18f,-.505f});
    return hostPoint(host,k==K::DevicePower?Vector3{-.43f,.22f,-.505f}:Vector3{.44f,-.14f,-.505f});
}
Vector3 monitorJack(K k,int id){
    auto* m=display(id);if(!m)return {};
    const auto host=monitorHost(id);const float h=host.size.y,w=host.size.x;
    // The HDMI input is separated from the stand mount; both inputs contact the rear panel.
    // The screen and power LED share the exact face coordinates drawn by worldDrawMonitor.
    if(k==K::MonitorAC)return hostPoint(host,{-.16f,-.02f,-.267f});
    if(k==K::MonitorVideo)return hostPoint(host,{.23f,-.02f,-.267f});
    const Vector3 offset=k==K::MonitorPower?Vector3{.40f*w,-.505f*h*.53f,.047f}:Vector3{0,0,.040f};
    return localToWorld(m->pos,monitorRot(id),offset);
}
}
bool workshopConnectorHost(const CableJack& jack,const char*& asset,Vector3& center,Vector3& size,float& yaw){
    ConnectorHost h;
    switch(jack.kind){
        case K::DeviceAC:case K::DevicePower:case K::PCVideo:h=deviceHost(jack.id);break;
        case K::MonitorAC:case K::MonitorVideo:case K::MonitorPower:case K::MonitorScreen:h=monitorHost(jack.id);break;
        default:return false;
    }
    if(!h.asset)return false;
    asset=h.asset;center=h.center;size=h.size;yaw=h.yaw;
    return true;
}
void workshopCableJacks(std::vector<CableJack>& v){
    v.clear(); v.reserve(outlets.size()+machines.size()*3+displays.size()*4+10);
    auto add=[&](K k,int id,Vector3 pos,Vector3 norm,std::string label,bool powered=false,K linked=K::None,int peer=-1){
        v.push_back({k,id,pos,norm,std::move(label),linked,peer,powered});
    };
    auto socket=[&](int id){
        // Floor and bench sockets have their front face tilted upward.
        add(K::Outlet,id,outletPos(id),{0,1,0},id>=benchOutlet0?"Розетка сервисного стола "+std::to_string(id-benchOutlet0+1):"Розетка "+std::to_string(id+1),true);
    };
    for(int i=0;i<(int)outlets.size();++i)socket(i);
    socket(benchOutlet0);socket(benchOutlet0+1);
    auto linkOutlet=[&](int outlet,K kind,int idx){
        if(!isOutlet(outlet))return;
        auto& j=v[outlet>=benchOutlet0?outlets.size()+outlet-benchOutlet0:static_cast<size_t>(outlet)]; j.linkedKind=kind;j.linkedId=idx;
    };
    std::vector<int> pcToDisplay(machines.size(),-1);
    for(int i=0;i<(int)displays.size();++i)if(pc(displays[i].pc))pcToDisplay[displays[i].pc]=i;
    if(pc(benchScreen.pc))pcToDisplay[benchScreen.pc]=benchMonitorId;
    for(int i=0;i<(int)machines.size();++i){
        if(!valid(i)||pcCarryIsHeld(i)||serverMoveIsHeld(i))continue;
        const auto& m=machines[i]; const std::string label=gDevs[i].label+" · ";
        add(K::DeviceAC,i,deviceJack(K::DeviceAC,i),deviceNormal(K::DeviceAC,i),label+"вход питания",m.outlet>=0,m.outlet>=0?K::Outlet:NoJack,m.outlet);
        linkOutlet(m.outlet,K::DeviceAC,i);
        add(K::DevicePower,i,deviceJack(K::DevicePower,i),deviceNormal(K::DevicePower,i),label+"кнопка питания",m.on);
        if(pc(i))add(K::PCVideo,i,deviceJack(K::PCVideo,i),deviceNormal(K::PCVideo,i),label+"HDMI OUT",m.on,pcToDisplay[i]!=-1?K::MonitorVideo:NoJack,pcToDisplay[i]);
    }
    auto mon=[&](int id,Display& m){
        std::string who=id==benchMonitorId?"Тестовый монитор":("Монитор "+std::to_string(id+1));
        auto front=rotateQuarter({0,0,1},monitorRot(id));auto rear=vmul(front,-1);
        add(K::MonitorAC,id,monitorJack(K::MonitorAC,id),rear,who+" · вход питания",m.outlet>=0,m.outlet>=0?K::Outlet:NoJack,m.outlet);
        linkOutlet(m.outlet,K::MonitorAC,id);
        add(K::MonitorVideo,id,monitorJack(K::MonitorVideo,id),rear,who+" · HDMI IN",m.on,m.pc>=0?K::PCVideo:NoJack,m.pc);
        add(K::MonitorPower,id,monitorJack(K::MonitorPower,id),front,who+" · кнопка питания",m.on);
        add(K::MonitorScreen,id,monitorJack(K::MonitorScreen,id),front,who+" · экран",workshopMonitorState(id)==MonitorState::Desktop);
    };
    for(int i=0;i<(int)displays.size();++i)mon(i,displays[i]);mon(benchMonitorId,benchScreen);
}
bool workshopCableConnect(K a,int ai,K b,int bi){
    if(a==K::Outlet){std::swap(a,b);std::swap(ai,bi);}
    if(a==K::MonitorVideo){std::swap(a,b);std::swap(ai,bi);}
    if(b==K::Outlet && isOutlet(bi) && !outletUsed(bi)){
        if(a==K::DeviceAC && valid(ai) && !pcCarryIsHeld(ai) && !serverMoveIsHeld(ai) && vlen(vsub(deviceJack(a,ai),outletPos(bi)))<=acCableLimit) return plugMachine(ai,bi);
        if(a==K::MonitorAC && display(ai) && display(ai)->outlet<0 && vlen(vsub(monitorJack(a,ai),outletPos(bi)))<=acCableLimit){
            display(ai)->outlet=bi; return true;
        }
    }
    if(a==K::PCVideo && b==K::MonitorVideo && pc(ai)&&!pcCarryIsHeld(ai)&&display(bi)&&vlen(vsub(deviceJack(a,ai),monitorJack(b,bi)))<=videoCableLimit)
        return connectVideo(bi,ai);
    return false;
}
bool workshopCableDisconnect(K kind,int id){
    if(kind==K::Outlet && isOutlet(id)){
        for(int i=0;i<(int)machines.size();++i)if(machines[i].outlet==id)return workshopCableDisconnect(K::DeviceAC,i);
        for(int i=0;i<(int)displays.size();++i)if(displays[i].outlet==id)return workshopCableDisconnect(K::MonitorAC,i);
        if(benchScreen.outlet==id)return workshopCableDisconnect(K::MonitorAC,benchMonitorId);
    }else if(kind==K::DeviceAC&&valid(id)&&machines[id].outlet>=0){unplugMachine(id);return true;}
    else if(kind==K::MonitorAC&&display(id)&&display(id)->outlet>=0){display(id)->outlet=-1;display(id)->on=false;return true;}
    else if(kind==K::MonitorVideo&&display(id)&&display(id)->pc>=0){display(id)->pc=-1;return true;}
    else if(kind==K::PCVideo&&pc(id)){
        int mi=workshopMonitorForPc(id);if(mi!=-1){display(mi)->pc=-1;return true;}
    }
    return false;
}
bool workshopCablePower(K kind,int id){
    if(kind==K::DevicePower && valid(id) && !pcCarryIsHeld(id) && !serverMoveIsHeld(id) && machines[id].outlet>=0){
        bool prev=machines[id].on;setPower(id,!prev);return machines[id].on!=prev;}
    if(kind==K::MonitorPower&&display(id)&&display(id)->outlet>=0){auto& m=*display(id);m.on=!m.on;return true;}
    return false;
}
bool workshopCableOpenDisplay(int i){if(!display(i))return false;uiOpenMonitor(i);return uiPanelOpen();}

bool workshopDeployHeldCase(){
    if(parcelHeldSku()!=PC || pcCarryActive() || (int)furniture.size()>=160) return false;
    if(!parcelConsumeHeld(PC))return false;
    // Register the case exactly once. Its temporary seed is detached: no phantom PC at the pickup point.
    ++stock[PC]; Vector3 seed=gPlayer.feet;
    if(!placeObject(PC,seed,0,-1,false,true)){--stock[PC];parcelTrySpawnHeld(PC);return false;}
    return pcCarryAcceptNewCase(furniture.back().dev);
}
