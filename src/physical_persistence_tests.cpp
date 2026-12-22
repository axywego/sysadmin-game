#include "config.hpp"
#include "world.hpp"
#include "workshop.hpp"
#include "cabling.hpp"
#include "pc_carry.hpp"
#include "parcels.hpp"
#include "player.hpp"
#include <cstdio>

int physicalPersistenceTests() {
    int errors=0;
    auto check=[&](bool ok,const char* text) {std::printf("%s physical persist: %s\n",ok?"PASS":"FAIL",text);if(!ok)++errors;};
    buildScene();
    auto old=gPlayer;
    const auto baseSize=gDevs.size();
    const int next=static_cast<int>(baseSize);
    using K=CableJackKind;
    check(parcelTrySpawnHeld(12)&&workshopDeployHeldCase()&&pcCarryIsHeld(next)&&parcelHeldSku()==-1&&gDevs.size()==baseSize+1,
        "an unpacked case becomes exactly one portable network entity");
    const auto id=gDevs[next].id;
    check(configSave(gConfigPath)&&configLoad(gConfigPath)&&pcCarryIsHeld(next)&&findDevice(id.c_str())==next&&gDevs.size()==baseSize+1,
        "cold reload while personally holding a new empty case preserves it and stable ID");
    std::string why;
    gPlayer.feet={.65f,0,-2.8f};
    check(pcCarryPlace(PcDeskService,{.65f,0,-4.25f},0,&why) && workshopPcAtBench(next),"new empty case docks on the permanent service bench");
    check(workshopServiceSetCase(next,true),"open unplugged case at its legal bench");
    bool installed=true;
    for(int sku=0;sku<7;++sku){
        bool thisPart=parcelTrySpawnHeld(sku)&& workshopServiceInstallPart(next,sku)&&parcelHeldSku()<0;
        installed=installed&&thisPart;
    }
    check(installed,"install all seven distinct hardware pieces from hand");
    bool fourWires=true;
    for(int sku=7;sku<11;++sku){
        bool wired=parcelTrySpawnHeld(sku)&&workshopServiceSetCableEnd(next,sku,1,true)&&workshopServiceSetCableEnd(next,sku,0,true)&&workshopServicePart(next,sku);
        fourWires=fourWires&&wired;
    }
    check(fourWires,"wire both ends of ATX, EPS, SATA data and SATA power in reverse order");
    check(parcelTrySpawnHeld(11)&&workshopServiceSetCableEnd(next,11,0,true)&&!workshopServicePart(next,11)
          && !workshopServiceRemovePart(next,0),"one plugged cable end prevents board removal but does not conduct");
    check(!workshopCableConnect(K::Outlet,100000,K::DeviceAC,next),"refuse mains plug on open case");
    check(configSave(gConfigPath)&&configLoad(gConfigPath)&&workshopPcAtBench(next)&&workshopServiceCaseOpen(next)
          && workshopServiceCableEnd(next,11,0)&&!workshopServiceCableEnd(next,11,1)&&parcelHeldSku()<0,
          "half-connected wire, open lid, bench mount and no duplicate loose cable after load");
    check(workshopServiceSetCableEnd(next,11,1,true)&&workshopServiceSetCase(next,false),"attach remaining end after reload and close case");
    check(workshopCableConnect(K::Outlet,100000,K::DeviceAC,next)&&workshopCableConnect(K::PCVideo,next,K::MonitorVideo,-2)
          &&workshopCablePower(K::DevicePower,next)&&workshopMonitorState(-2)==MonitorState::Desktop,
          "bench outlets and HDMI display fully assembled PC");
    check(configSave(gConfigPath)&&configLoad(gConfigPath)&&workshopPcAtBench(next)&&workshopMonitorState(-2)==MonitorState::Desktop
          &&workshopMonitorPc(-2)==next&&workshopOnline(next)&&gDevs.size()==baseSize+1,"complete bench wiring survives cold load");
    buildScene();gPlayer=old;
    return errors;
}
