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
bool workshopPcCarryDockFree(int dev,int support,Vector3 body,int rotation,std::string& reason){
    const auto b=footprint(PC,body,rotation);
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
    if(pc(id)&&pcCarryManaged(id))return pcCarryRotation(id);
    for(const auto& f:furniture)if(f.type!=Monitor&&f.dev==id && f.dev>=0)return f.rotation;
    return 0;
}
int monitorRot(int id){ for(const auto& f:furniture)if(f.type==Monitor&&f.dev==id && id>=0)return f.rotation;return 0;}
Vector3 deviceJack(K k,int d){
    const auto p=gDevs[d].body; const int rot=deviceRot(d);
    if(pc(d)){
        if(k==K::DeviceAC)return localToWorld(p,rot,PcTowerAcOffset);
        if(k==K::PCVideo)return localToWorld(p,rot,PcTowerVideoOffset);
        return localToWorld(p,rot,PcTowerPowerOffset);
    }
    const auto& kind=gDevs[d].kind;
    if(kind=="printer") return localToWorld(p,rot,k==K::DevicePower?Vector3{.256f,.150f,-.168f}:Vector3{-.24f,-.12f,.235f});
    Vector3 offset = (kind=="switch"||kind=="router") ? Vector3{-.42f,.10f,.155f}
                   : (kind=="printer")? Vector3{-.38f,0,-.37f}: Vector3{.32f,.11f,.36f};
    if(k==K::DevicePower){offset.x+=.22f;offset.y+=.045f;}
    // Built-in ISP and network gear are mounted directly to the wall: the service face faces into the room.
    offset.z=std::max(offset.z,-.37f);
    return localToWorld(p,rot,offset);
}
Vector3 monitorJack(K k,int id){auto* m=display(id);if(!m)return {};
    // Measured positions in the normalized monitor mesh, scaled exactly as worldDrawMonitor.
    const float w=id==benchMonitorId?.77f:(id<2?.86f:.76f);
    const float top=id==benchMonitorId?PcServiceDesk.y:(id<2?.79f:.815f);
    const float h=std::max(.50f,(m->pos.y-top)/.684f);
    Vector3 offset=k==K::MonitorAC?Vector3{ .16f*w,-.204f*h,-.024f}
                  :k==K::MonitorVideo?Vector3{-.10f*w,-.204f*h,-.024f}
                  :k==K::MonitorPower?Vector3{-.395f*w,-.313f*h,.047f}:Vector3{0,0,.044f};
    return localToWorld(m->pos,monitorRot(id),offset);
}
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
        if(!valid(i)||pcCarryIsHeld(i))continue;
        const auto& m=machines[i]; const std::string label=gDevs[i].label+" · ";
        auto rear=rotateQuarter({0,0,1},deviceRot(i));auto front=(pc(i)||gDevs[i].kind=="printer")?vmul(rear,-1):rear;
        add(K::DeviceAC,i,deviceJack(K::DeviceAC,i),rear,label+"вход питания",m.outlet>=0,m.outlet>=0?K::Outlet:NoJack,m.outlet);
        linkOutlet(m.outlet,K::DeviceAC,i);
        add(K::DevicePower,i,deviceJack(K::DevicePower,i),front,label+"кнопка питания",m.on);
        if(pc(i))add(K::PCVideo,i,deviceJack(K::PCVideo,i),rear,label+"HDMI OUT",m.on,pcToDisplay[i]!=-1?K::MonitorVideo:NoJack,pcToDisplay[i]);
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
        if(a==K::DeviceAC && valid(ai) && !pcCarryIsHeld(ai) && vlen(vsub(deviceJack(a,ai),outletPos(bi)))<=acCableLimit) return plugMachine(ai,bi);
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
    if(kind==K::DevicePower && valid(id) && !pcCarryIsHeld(id) && machines[id].outlet>=0){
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
