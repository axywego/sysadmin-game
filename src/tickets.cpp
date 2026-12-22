// tickets.cpp — заявки офиса и их проверка через ping-трассировку, DNS, VLAN и DHCP-пулы.
#include "tickets.hpp"
#include "app.hpp"

namespace {
int devPortIp(int dev, int n = 0) {
    if (dev < 0) return 0;
    int k = 0;
    for (int pi : gDevs[dev].ports) {
        if (gPorts[pi].parent >= 0) continue;
        if (k++ == n) return gPorts[pi].ip;
    }
    return 0;
}

bool reaches(int src, const char* dstId, uint32_t target, bool needInternet = false) {
    int dst = findDevice(dstId);
    if (src < 0 || dst < 0) return false;
    RouteTrace tr = ipTrace(src, target);
    if (!tr.ok) return false;
    if (needInternet) return tr.internet;
    return tr.finalDev == dst;
}

bool checkPrinter() {
    int pc1 = findDevice("pc1"), prn = findDevice("prn1");
    uint32_t ip = (uint32_t)devPortIp(prn);
    return ip != 0 && reaches(pc1, "prn1", ip);
}

bool checkServer() {
    int pc2 = findDevice("pc2"), srv = findDevice("srv1");
    uint32_t ip = (uint32_t)devPortIp(srv);
    return ip != 0 && reaches(pc2, "srv1", ip);
}

bool checkInternet() {
    return reaches(findDevice("pc1"), "isp1", ipMake(8, 8, 8, 8), true);
}

bool checkDns() {
    int pc1 = findDevice("pc1"), srv = findDevice("srv1");
    if (pc1 < 0 || srv < 0) return false;
    if (gDevs[pc1].dns == 0) return false;
    uint32_t ip = 0;
    if (!resolveName(pc1, "srv-1", ip)) return false;
    return ip == gPorts[gDevs[srv].ports[0]].ip && gPorts[gDevs[srv].ports[0]].ip != 0;
}

bool checkVlan() {
    int pc2 = findDevice("pc2"), sw = findDevice("sw1"), r1 = findDevice("r1"), srv = findDevice("srv1");
    if (pc2 < 0 || sw < 0 || r1 < 0 || srv < 0) return false;
    bool hasVlan20 = false;
    for (const Vlan& v : gDevs[sw].vlans) if (v.id == 20) hasVlan20 = true;
    if (!hasVlan20) return false;

    int pcPort = gDevs[pc2].ports.empty() ? -1 : gDevs[pc2].ports[0];
    if (pcPort < 0 || gPorts[pcPort].link < 0) return false;
    int swAccess = gPorts[pcPort].link;
    if (gPorts[swAccess].dev != sw) return false;
    if (gPorts[swAccess].trunk || gPorts[swAccess].accessVlan != 20) return false;

    bool trunkToR1 = false;
    for (int sp : gDevs[sw].ports) {
        const Port& tp = gPorts[sp];
        if (tp.parent >= 0 || !tp.trunk || !trunkAllowsVlan(tp, 20) || tp.link < 0) continue;
        const Port& rp = gPorts[tp.link];
        if (rp.dev != r1 || rp.parent >= 0) continue;
        for (int rsub : gDevs[r1].ports) {
            const Port& sub = gPorts[rsub];
            if (sub.parent == tp.link && sub.dot1q == 20 && sub.ip != 0 && sub.enabled) trunkToR1 = true;
        }
    }
    if (!trunkToR1) return false;
    uint32_t srvIp = gPorts[gDevs[srv].ports[0]].ip;
    return srvIp != 0 && reaches(pc2, "srv1", srvIp);
}

bool checkDhcpPool() {
    int r1 = findDevice("r1");
    if (r1 < 0 || !gDevs[r1].dhcpServer) return false;
    for (int pi : gDevs[r1].ports) {
        if (!dhcpPoolHasChanges(r1, pi)) continue;
        const Port& sp = gPorts[pi];
        if (!sp.ip || !sp.mask) continue;
        const DhcpPool* pool = dhcpFindPool(r1, pi);
        if (!pool) continue;
        for (int ci = 0; ci < (int)gPorts.size(); ci++) {
            const Port& c = gPorts[ci];
            if (!c.dhcp || !c.ip || c.dev == r1) continue;
            if (!inSubnet(sp.ip, sp.mask, c.ip)) continue;
            int h = (int)(c.ip & ~sp.mask);
            if (h < pool->startHost || h > pool->endHost) continue;
            if (std::find(pool->excludedHosts.begin(), pool->excludedHosts.end(), h) != pool->excludedHosts.end()) continue;
            if (h == 100 && pool->startHost == 100 && pool->endHost == 199 && pool->gw == 0 && pool->dns == 0 && pool->leaseMin == 1440) continue;
            // шлюз и DNS из пула должны быть выданы клиенту
            if (c.gw != (pool->gw ? pool->gw : sp.ip)) continue;
            if (gDevs[c.dev].dns != (pool->dns ? pool->dns : sp.ip)) continue;
            return true;
        }
    }
    return false;
}
}  // namespace

const std::vector<TicketInfo>& ticketsAll() {
    static const std::vector<TicketInfo> list = {
        {"printer", "Принтер не печатает",
         "PRN-1 (192.168.10.20) не отвечает. Подключи принтер к SW-1 и проверь его адрес — PC-1 должен пинговать 192.168.10.20.",
         "Кабель: prn1:eth0 → любой свободный порт SW-1. Адрес принтера уже настроен (.20), но без кабеля он недоступен."},
        {"server", "Бухгалтерия не видит сервер",
         "PC-2 не может достучаться до SRV-1 (192.168.20.0/24). Подключи PC-2 и R-1 (lan1 + lan2) к SW-1 так, чтобы ping 192.168.20.10 с PC-2 прошёл.",
         "R-1.lan1 — шлюз 192.168.10.1, R-1.lan2 — шлюз 192.168.20.1. Нужны кабели: r1:lan1 → SW-1, r1:lan2 → SW-1, pc2:eth0 → SW-1."},
        {"internet", "Выход в интернет",
         "С PC-1 должен открываться внешний адрес 8.8.8.8. Добавь на R-1 маршрут по умолчанию через провайдера (10.0.0.1).",
         "R-1: enable → configure terminal → ip route 0.0.0.0 0.0.0.0 10.0.0.1. Кабель R-1.wan → ISP уже подключён."},
        {"dns", "Имена вместо адресов",
         "Настрой PC-1 на DNS-сервер (SRV-1 или R-1) и добейся, чтобы ping srv-1 и nslookup srv-1 разрешали имя в 192.168.20.10.",
         "SRV-1: ip name-server 192.168.20.10 (или получи DNS по DHCP). Проверка: nslookup srv-1 → 192.168.20.10."},
        {"dhcp", "Свой DHCP-пул",
         "Настрой на R-1 собственный DHCP-пул (например, диапазон .150–.180 или свой шлюз/DNS) и выдай с него адрес хотя бы одному клиенту в авто-режиме.",
         "R-1: configure terminal → ip dhcp pool lan1 → range 150 180 (или default-router / dns-server / lease / excluded-address). Потом на PC: ip auto eth0."},
        {"vlan", "Изолировать бухгалтерию",
         "Переведи PC-2 и SRV-1 в VLAN 20, порт SW-1 к R-1 — в trunk, на R-1 создай подинтерфейс lan1.20 (dot1Q 20) с адресом 192.168.20.1/24. PC-2 (.50/24, шлюз 192.168.20.1) должен пинговать srv-1.",
         "SW-1: vlan 20 → name buh → interface p2 и p5 → switchport mode access → switchport access vlan 20 → interface p3 → switchport mode trunk. R-1: interface lan2 → no ip address → interface lan1.20 → encapsulation dot1Q 20 → ip address 192.168.20.1 255.255.255.0. PC-2: ip set eth0 192.168.20.50/24 · ip gw eth0 192.168.20.1."},
    };
    return list;
}

bool ticketDone(const std::string& id) {
    if (id == "printer") return checkPrinter();
    if (id == "server") return checkServer();
    if (id == "internet") return checkInternet();
    if (id == "dns") return checkDns();
    if (id == "dhcp") return checkDhcpPool();
    if (id == "vlan") return checkVlan();
    return false;
}

namespace { std::vector<std::string> notified; }
bool ticketDoneCached(const std::string& id) {
    return std::find(notified.begin(), notified.end(), id) != notified.end();
}
int ticketsDoneCount() { return static_cast<int>(notified.size()); }

void ticketsRefresh() {
    std::vector<std::string> now;
    for (const TicketInfo& t : ticketsAll()) {
        if (!ticketDone(t.id)) continue;
        now.push_back(t.id);
        if (std::find(notified.begin(), notified.end(), t.id) == notified.end())
            addToast("Заявка выполнена: " + t.title, {112, 240, 152, 255});
    }
    notified = now;
}
