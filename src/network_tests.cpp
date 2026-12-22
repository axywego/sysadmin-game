#include "network.hpp"
#include "cli.hpp"
#include "world.hpp"
#include "workshop.hpp"

int networkExtraTests() {
    int errors = 0;
    auto check = [&](bool ok, const char* name) {
        printf("%s network: %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok) ++errors;
    };
    const double savedTime = gTime;
    gTime = 0;
    buildScene();
    workshopReset();
    cliResetAll();
    const int pc1 = findDevice("pc1"), pc2 = findDevice("pc2");
    const int printer = findDevice("prn1"), router = findDevice("r1");
    const int p1 = findPort("pc1", "eth0"), p2 = findPort("pc2", "eth0");
    const int pp = findPort("prn1", "eth0"), rp = findPort("r1", "lan1");
    const int sp2 = findPort("sw1", "p4"), spp = findPort("sw1", "p5");
    if (pc1 < 0 || pc2 < 0 || printer < 0 || router < 0 ||
        p1 < 0 || p2 < 0 || pp < 0 || rp < 0 || sp2 < 0 || spp < 0) {
        check(false, "scene fixtures exist"); gTime = savedTime; return errors;
    }
    std::vector<NetLine> lines;
    check(connectByName("r1", "lan1", "sw1", "p3") &&
          connectPorts(p2, sp2) && connectPorts(pp, spp), "connect test LAN");
    auto& pool = dhcpPoolFor(router, rp);
    pool.startHost = 100; pool.endHost = 101; pool.leaseMin = 1;
    check(setDhcpServer(router, true, lines) && applyDhcp(pc2, p2, true, lines),
          "enable DHCP server and client");
    const uint32_t first = ipMake(192,168,10,100), second = ipMake(192,168,10,101);
    check(gPorts[p2].ip == first && gPorts[p2].leaseUntil == 60 &&
          gPorts[p2].gw == ipMake(192,168,10,1), "offer includes address, gateway, expiration");
    disconnectPort(p2);
    check(!portHasCable(p2) && gPorts[p2].ip == 0 &&
          gPorts[p2].leaseIp == first, "unplug clears active address but reserves lease");
    check(applyDhcp(printer, pp, true, lines) && gPorts[pp].ip == second,
          "second client cannot steal unplugged client's lease");
    check(connectPorts(p2,sp2) && gPorts[p2].ip == first,
          "reconnection reacquires reserved lease");
    check(ipTrace(pc2,gPorts[p1].ip).ok, "same subnet reachability");
    gTime = 30;
    dhcpTick();
    check(gPorts[p2].leaseUntil == 90 && portHasDhcpLease(p2),
          "automatic renewal extends expiration at half lease");
    check(setDhcpServer(router,false,lines) && gPorts[p2].ip == first &&
          ipTrace(pc2,gPorts[p1].ip).ok, "server outage keeps unexpired address and local connectivity");
    gTime = 91;
    dhcpTick();
    check(!portHasDhcpLease(p2) && gPorts[p2].ip == 0 &&
          !ipTrace(pc2,gPorts[p1].ip).ok && gDevs[pc2].dns == 0,
          "expired lease without server clears address and DHCP DNS");
    check(setDhcpServer(router,true,lines) && portHasDhcpLease(p2),
          "service recovery allocates new lease");
    check(!applyGateway(pc2,p2,"none",lines) && gPorts[p2].gw == ipMake(192,168,10,1),
          "manual gateway cannot silently override DHCP lease");
    check(!applyIp(pc1,p1,ipStrCidr(gPorts[p2].ip,ipMaskFromPrefix(24)),lines),
          "duplicate assigned address rejected");
    check(!applyGateway(pc1,p1,"192.168.10.255",lines) &&
          !applyGateway(pc1,p1,"192.168.10.0",lines) &&
          !applyGateway(pc1,p1,"10.0.0.1",lines), "reject broadcast, network and off-subnet gateways");
    check(!applyIp(pc1,p1,"127.0.0.10/24",lines) &&
          !applyIp(pc1,p1,"224.1.2.3/24",lines), "reject loopback and multicast as LAN host IP");
    gPorts[sp2].enabled = false;
    dhcpRefreshAll();
    check(!portHasCable(p2) && !ipTrace(pc2,gPorts[p1].ip).ok,
          "administrative shutdown prevents L2 forwarding");
    gPorts[sp2].enabled = true;
    dhcpRefreshAll();
    check(ipTrace(pc2,gPorts[p1].ip).ok, "interface re-enable restores DHCP and forwarding");
    check(!connectPorts(-1,sp2) && !connectPorts(99999,sp2), "invalid port indices are safe");
    // A small subnet can't be assigned an out-of-range numeric host or
    // an oversized host offset passed in dotted notation.
    setNetCfg("r1","lan2","192.168.20.1",26);
    auto run = [&](const char* command) {
        std::vector<NetLine> out;
        bool clear = false, close = false;
        runCliCommand(router,command,out,clear,close);
        return out;
    };
    run("enable");
    run("configure terminal");
    run("ip dhcp pool lan2");
    run("range 10 20");
    const int lan2 = findPort("r1","lan2");
    run("range 60 100");
    run("range 192.168.20.63 192.168.20.70");
    const DhcpPool* small = dhcpFindPool(router,lan2);
    check(small && small->startHost == 10 && small->endHost == 20,
          "invalid /26 ranges do not mutate DHCP configuration");
    run("default-router 192.168.20.63");
    small = dhcpFindPool(router,lan2);
    check(small && small->gw == 0, "broadcast gateway rejected by DHCP pool CLI");
    run("end");
    // End-to-end ICMP and DNS use actual CLI commands, not only model calls.
    auto command = [&](int dev, const char* text) {
        std::vector<NetLine> out;
        bool clear = false, close = false;
        runCliCommand(dev,text,out,clear,close);
        std::string joined;
        for (const NetLine& line : out) joined += line.text + "\n";
        return joined;
    };
    auto contains = [](const std::string& value,const char* token) {
        return value.find(token) != std::string::npos;
    };
    check(connectByName("r1","lan2","sw1","p6"),"connect second routed subnet");
    command(pc2,"enable");
    command(pc2,"ip set eth0 192.168.20.50/26");
    command(pc2,"ip gw eth0 none");
    command(pc1,"enable");
    const auto failedPing = command(pc1,"ping 192.168.20.50");
    check(contains(failedPing,"Запрос доставлен, но ответ не вернулся") &&
          !contains(failedPing,"TTL=") && ipTrace(pc1,ipMake(192,168,20,50)).returnFailed,
          "CLI ping rejects reachable destination without return gateway");
    command(pc2,"ip gw eth0 192.168.20.1");
    check(contains(command(pc1,"ping 192.168.20.50"),"TTL=63"),
          "CLI ping succeeds after destination gateway repaired");
    check(ipTrace(pc1,ipMake(192,168,20,1)).ok,
          "router accepts packets for its other local interface");
    const int srv = findDevice("srv1");
    command(srv,"enable");
    command(srv,"configure terminal");
    command(srv,"ip dns server");
    command(srv,"ip host office.test 192.168.10.11");
    command(srv,"end");
    command(pc1,"configure terminal");
    command(pc1,"ip name-server 192.168.20.10");
    command(pc1,"end");
    command(srv,"ip gw eth0 none");
    check(!contains(command(pc1,"nslookup office.test"),"nslookup: office.test"),
          "DNS lookup cannot succeed without response route");
    command(srv,"ip gw eth0 192.168.20.1");
    check(contains(command(pc1,"nslookup office.test"),"nslookup: office.test"),
          "DNS lookup succeeds after restoring response route");
    command(router,"configure terminal");
    command(router,"ip route 0.0.0.0 0.0.0.0 10.0.0.1");
    command(router,"end");
    check(!ipTrace(pc1,ipMake(172,16,50,5)).ok &&
          !ipTrace(pc1,0).ok, "ISP refuses unrouted private and unspecified addresses");
    check(ipTrace(pc1,ipMake(8,8,8,8)).internet,
          "valid default route reaches simulated Internet");
    gTime = savedTime;
    buildScene();
    workshopReset();
    cliResetAll();
    return errors;
}
