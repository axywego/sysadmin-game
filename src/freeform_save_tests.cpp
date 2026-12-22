#include "config.hpp"
#include "network.hpp"
#include "workshop.hpp"
#include "world.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {
namespace fs = std::filesystem;
struct IsolatedSaves {
    fs::path dir, input, output, legacy;
    IsolatedSaves() {
        std::error_code ec;
        const auto tmp = fs::temp_directory_path(ec);
        if (ec) return;
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 8; ++attempt) {
            fs::path candidate = tmp / ("sysadmin-freeform-" + std::to_string(nonce) + "-" + std::to_string(attempt));
            if (fs::create_directory(candidate,ec)) { dir = candidate; break; }
            ec.clear();
        }
        if (dir.empty()) return;
        input = dir / "custom-v6.conf";
        output = dir / "resaved-v6.conf";
        legacy = dir / "legacy-v5.conf";
    }
    ~IsolatedSaves() {
        if (dir.empty()) return;
        std::error_code ec;
        for (const auto& file : {input,output,legacy}) {
            fs::remove(file,ec);
            fs::remove(file.string()+".tmp",ec);
        }
        fs::remove(dir,ec);
    }
};
bool closeValue(float a,float b) { return std::fabs(a-b)<0.002f; }
bool closeVec(Vector3 a,Vector3 b) {
    return closeValue(a.x,b.x) && closeValue(a.y,b.y) && closeValue(a.z,b.z);
}
struct SavedObject { int item, rotation, parent; float x,z; };
std::vector<SavedObject> readObjects(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    std::vector<SavedObject> objs;
    std::string line,key;
    while (std::getline(in,line)) {
        std::istringstream row(line);
        SavedObject o{};
        if (row >> key && key=="workshop_object" &&
            row >> o.item >> o.x >> o.z >> o.rotation >> o.parent)
            objs.push_back(o);
    }
    return objs;
}
bool sameObjects(const std::vector<SavedObject>& a,const std::vector<SavedObject>& b) {
    if (a.size()!=b.size()) return false;
    for (size_t i=0;i<a.size();++i)
        if (a[i].item!=b[i].item || a[i].rotation!=b[i].rotation ||
            a[i].parent!=b[i].parent || !closeValue(a[i].x,b[i].x) || !closeValue(a[i].z,b[i].z)) return false;
    return true;
}
void completeMachine(std::ostream& out,int index,int outlet) {
    out << "workshop_machine " << index << ' ' << outlet << " 1 0";
    for (int i=0;i<12;++i) out << " 1";
    out << '\n';
}
void net(std::ostream& out,const char* d,const char* port,uint32_t ip,uint32_t mask,uint32_t gw,bool dhcp) {
    out << "net " << d << ' ' << port << ' ' << ip << ' ' << mask << ' ' << gw << ' ' << dhcp << " 1\n";
}
void dhcp(std::ostream& out) {
    out << "dhcpserver r1 1\ndhcppool r1 lan1 130 140 0 0 60 -\n";
}
bool linked(const char* a,const char* pa,const char* b,const char* pb) {
    const int p=findPort(a,pa),q=findPort(b,pb);
    return p>=0 && q>=0 && gPorts[p].link==q && gPorts[q].link==p;
}
bool workingPc(const char* id) {
    const int d=findDevice(id),p=findPort(id,"eth0");
    if (d<0 || p<0 || !workshopOnline(d) || !workshopDisplayReady(d) ||
        !portHasDhcpLease(p)) return false;
    return gPorts[p].ip == ipMake(192,168,10,130) &&
           gPorts[p].gw == ipMake(192,168,10,1) &&
           ipTrace(d,ipMake(192,168,10,1)).ok;
}
}

int freeformSaveTests() {
    int errors=0;
    auto check=[&](bool ok,const char* text) {
        printf("%s freeform save: %s\n",ok?"PASS":"FAIL",text);
        if (!ok) ++errors;
    };
    IsolatedSaves files;
    if (files.dir.empty()) { check(false,"isolated temporary directory"); return errors; }
    const std::vector<SavedObject> expected={
        {14,1,-1,-9.7f,1.15f},
        {15,2,-1,9.7f,1.1f},
        {12,1,0,-9.7f,.57f},
        {13,1,0,-9.7f,1.73f},
        {16,2,1,9.7f,1.1f}
    };
    const uint32_t mask=ipMaskFromPrefix(24);
    {
        std::ofstream out(files.input,std::ios::binary);
        out << "# sao-config 6 - independently crafted freeform fixture\nworkshop_version 2\n";
        // Intentionally not produced by workshopWrite: fixtures are authored
        // independently, with positions not equal to any original bay.
        for (const auto& o:expected)
            out << "workshop_object " << o.item << ' ' << o.x << ' ' << o.z << ' ' << o.rotation << ' ' << o.parent << '\n';
        completeMachine(out,3,3); // original router
        completeMachine(out,7,45); // mounted PC
        completeMachine(out,8,49); // mounted switch
        out << "workshop_monitor 2 46 7 1\n";
        out << "hostname pc8 custom-pc\nhostname sw9 custom-switch\n";
        net(out,"r1","lan1",ipMake(192,168,10,1),mask,0,false);
        net(out,"pc8","eth0",0,0,0,true);
        dhcp(out);
        out << "cable r1 lan1 sw9 p1 2\ncable sw9 p2 pc8 eth0 3\n";
        check(bool(out),"write independent v6 fixture");
    }
    std::string err;
    buildScene();
    check(configLoad(files.input.string(),&err),"load handmade v6 through game config loader");
    if (!err.empty()) printf("  loader: %s\n",err.c_str());
    const int pc=findDevice("pc8"),sw=findDevice("sw9");
    const int pp=findPort("pc8","eth0"),sp=findPort("sw9","p1");
    const bool present=pc>=0 && sw>=0 && pp>=0 && sp>=0;
    check(present,"stable created device identities and Ethernet ports");
    Vector3 pcBody{},swBody{},pcPort{},swPort{},pcNormal{},swNormal{};
    if (present) {
        pcBody=gDevs[pc].body; swBody=gDevs[sw].body;
        pcPort=gPorts[pp].pos; swPort=gPorts[sp].pos;
        pcNormal=gPorts[pp].normal; swNormal=gPorts[sp].normal;
    }
    check(present && closeValue(pcBody.x,expected[2].x) && closeValue(pcBody.z,expected[2].z) &&
          closeValue(std::fabs(pcNormal.x),1) && closeValue(pcNormal.z,0) &&
          closeValue(vdot(vsub(pcPort,pcBody),pcNormal),.239f) &&
          closeValue(pcPort.y-pcBody.y,.100f) &&
          closeValue(vdot(vsub(pcPort,pcBody),{pcNormal.z,0,-pcNormal.x}),-.055f),
          "quarter-turned PC and Ethernet connector follow non-bay coordinates");
    // Independent mesh dimensions: switch is 1.0x.17x.27 m, authored p1 row center
    // is x=-.349, y=-.025/.92*.17, outward contact z=.27/2+.003. Rack mount
    // center is +.22 m along its local forward axis; quarter-turn 2 reverses X/Z.
    const Vector3 expectedSwitchBody{expected[4].x,1.4f,expected[4].z-.22f};
    const Vector3 expectedSwitchP1{expectedSwitchBody.x+.349f,expectedSwitchBody.y-.025f/.92f*.17f,
                                   expectedSwitchBody.z-.138f};
    const Vector3 expectedSwitchP2{expectedSwitchP1.x-.107f,expectedSwitchP1.y,expectedSwitchP1.z};
    const int swP2=findPort("sw9","p2");
    check(present && swP2>=0 && closeVec(swBody,expectedSwitchBody) &&
          closeVec(swNormal,{0,0,-1}) && closeVec(swPort,expectedSwitchP1) &&
          closeVec(gPorts[swP2].pos,expectedSwitchP2) && closeVec(gPorts[swP2].normal,{0,0,-1}) &&
          closeValue(vdot(vsub(swPort,swBody),swNormal),.138f),
          "rack-mounted switch inherits rotated rack port geometry");
    check(linked("r1","lan1","sw9","p1") && linked("sw9","p2","pc8","eth0") &&
          workingPc("pc8"),"mounted PC boots, monitor displays, switch links and DHCP works");
    check(present && gDevs[pc].hostname=="custom-pc" && gDevs[sw].hostname=="custom-switch",
          "logical network names apply to freeform devices");
    check(configSave(files.output.string(),&err) && sameObjects(expected,readObjects(files.output)),
          "v6 save preserves arbitrary coordinates, rotations and parent indices");
    buildScene(); // destroy the in-session objects first
    check(findDevice("pc8")<0 && findDevice("sw9")<0,"cold reload starts without prior dynamic objects");
    err.clear();
    check(configLoad(files.output.string(),&err),"cold reload re-saved v6");
    const int p2=findPort("pc8","eth0"),s2=findPort("sw9","p1");
    const int pc2=findDevice("pc8"),sw2=findDevice("sw9");
    check(p2>=0 && s2>=0 && pc2>=0 && sw2>=0 &&
          closeVec(pcBody,gDevs[pc2].body) && closeVec(swBody,gDevs[sw2].body) &&
          closeVec(pcPort,gPorts[p2].pos) && closeVec(swPort,gPorts[s2].pos) &&
          closeVec(pcNormal,gPorts[p2].normal) && closeVec(swNormal,gPorts[s2].normal),
          "cold reload preserves rotated device and port positions");
    check(workingPc("pc8") && linked("r1","lan1","sw9","p1") &&
          linked("sw9","p2","pc8","eth0"),"cold reload restores power, display and DHCP topology");
    {
        std::ofstream out(files.legacy,std::ios::binary);
        out << "# sao-config 5 - independent legacy fixture\nworkshop_version 1\n";
        out << "workshop_furniture 14 0\nworkshop_furniture 12 0\nworkshop_furniture 13 0\n";
        completeMachine(out,2,2);
        completeMachine(out,3,3);
        completeMachine(out,7,9);
        out << "workshop_monitor 2 10 7 1\n";
        net(out,"r1","lan1",ipMake(192,168,10,1),mask,0,false);
        net(out,"pc8","eth0",0,0,0,true);
        dhcp(out);
        out << "cable r1 lan1 sw1 p1 2\ncable sw1 p2 pc8 eth0 3\n";
        check(bool(out),"write independent v5 slot-based fixture");
    }
    buildScene(); err.clear();
    check(configLoad(files.legacy.string(),&err),"load old v5 furniture and numeric connection records");
    check(workingPc("pc8") && linked("r1","lan1","sw1","p1") &&
          linked("sw1","p2","pc8","eth0"),"legacy placement still boots, displays and acquires DHCP");
    buildScene();
    return errors;
}
