#include "benchmark_scene.hpp"
#include "network.hpp"
#include "workshop.hpp"
#include "player.hpp"

#include <array>

namespace {
// Workshop v1 serialized item IDs; intentionally exercise the same placement/load path.
constexpr int pcItem = 12, monitorItem = 13, deskItem = 14, rackItem = 15, switchItem = 16, routerItem = 17;
bool place(int item, int bay, int expectedDeviceCount) {
    return workshopRead(fmt("workshop_furniture %d %d", item, bay)) &&
           (int)gDevs.size() == expectedDeviceCount;
}
bool power(int dev, int outlet) {
    return workshopRead(fmt("workshop_machine %d %d 1 0 1 1 1 1 1 1 1 1 1 1 1 1", dev, outlet)) && workshopOnline(dev);
}
bool link(int a, const char* ap, int b, const char* bp) {
    return connectPorts(findDevPortByName(a, ap), findDevPortByName(b, bp));
}
}

bool prepareBenchmarkScene() {
    const int initial = (int)gDevs.size();
    const int sw = findDevice("sw1"), router = findDevice("r1");
    if (initial != 7 || sw < 0 || router < 0) return false;
    std::array<int, 6> clients{};
    std::array<int, 3> switches{}, routers{};
    int n = initial;
    // Alternate rack + workstation bays across the 24m office. All nine actual placement slots used.
    const int desks[] = {0, 2, 3, 5, 6, 8}, racks[] = {1, 4, 7};
    for (int i = 0; i < 6; ++i) {
        const int bay = desks[i], outlet = initial + 2 + 4*bay;
        if (!place(deskItem, bay, n) || !place(pcItem, bay, n+1)) return false;
        clients[i] = n++;
        if (!place(monitorItem, bay, n) || !power(clients[i], outlet) ||
            !workshopRead(fmt("workshop_monitor %d %d %d 1", 2+i, outlet+1, clients[i])) ||
            !workshopDisplayReady(clients[i])) return false;
    }
    for (int i = 0; i < 3; ++i) {
        const int bay = racks[i], outlet = initial + 2 + 4*bay;
        if (!place(rackItem, bay, n) || !place(switchItem, bay, n+1)) return false;
        switches[i] = n++;
        if (!place(routerItem, bay, n+1)) return false;
        routers[i] = n++;
        if (!power(switches[i], outlet) || !power(routers[i], outlet+1)) return false;
    }
    if (!link(sw, "p3", router, "lan1") || !link(sw,"p4",findDevice("pc2"),"eth0")) return false;
    for (int i = 0; i < 3; ++i) {
        if (!link(sw, fmt("p%d", i+5).c_str(), switches[i], "p1")) return false;
        if (!link(switches[i], "p2", clients[2*i], "eth0") ||
            !link(switches[i], "p3", clients[2*i+1], "eth0") ||
            !link(switches[i], "p4", routers[i], "lan1")) return false;
        setNetCfg(gDevs[routers[i]].id.c_str(), "lan1", fmt("192.168.10.%d", 30+i).c_str(), 24);
    }
    std::vector<NetLine> out;
    std::vector<uint32_t> addresses;
    for (int d : clients) {
        const int p = findDevPortByName(d,"eth0");
        if (p < 0 || !applyDhcp(d,p,true,out) || !portHasDhcpLease(p)) return false;
        if (std::find(addresses.begin(),addresses.end(),gPorts[p].ip) != addresses.end()) return false;
        addresses.push_back(gPorts[p].ip);
        if (!ipTrace(d, ipMake(192,168,10,1)).ok) return false;
        out.clear();
    }
    // Boxes on delivery table add visible clutter. Loading the fixture is never a user save.
    workshopRead("workshop_delivery 3 12");
    workshopRead("workshop_delivery 4 4");
    // Corner view across room; main may override with explicit --pos and --look.
    playerSetPose(-9.0f, 4.7f, 1.0f, 1.1f, -2.0f);
    std::printf("benchmark_scene devices=%zu ports=%zu ethernet_cables=%d dhcp_clients=%zu bays=9\n",
                gDevs.size(),gPorts.size(),cableCount(),addresses.size());
    return true;
}
