// network.cpp — ядро сетевой логики: топология, VLAN/trunk L2, IP-конфиг,
// DHCP, статические маршруты, ping-трассировка и DNS.
// Пользовательские команды (CLI) живут в cli.cpp, сохранение конфига — в config.cpp.
#include "network.hpp"
#include "workshop.hpp"
#include <unordered_map>
#include <unordered_set>

// ═══════════════════════════ ТОПОЛОГИЯ ═══════════════════════════
int findDevice(const char* id) {
    for (int i = 0; i < (int)gDevs.size(); i++)
        if (gDevs[i].id == id) return i;
    return -1;
}

int findDeviceByName(const std::string& nameOrHost) {
    std::string lo = strLower(nameOrHost);
    for (int i = 0; i < (int)gDevs.size(); i++)
        if (strLower(gDevs[i].id) == lo || strLower(gDevs[i].hostname) == lo || strLower(gDevs[i].label) == lo)
            return i;
    return -1;
}

int addDevice(const char* id, const char* label, const char* kind, Vector3 labelPos, Color accent) {
    DeviceInfo d;
    d.id = id; d.label = label; d.hostname = id; d.kind = kind; d.labelPos = labelPos; d.accent = accent;
    if (d.kind == "switch") d.vlans.push_back({1, "default"});
    gDevs.push_back(d);
    return (int)gDevs.size() - 1;
}

int addPort(const char* devId, const char* name, Vector3 pos, Vector3 normal) {
    int d = findDevice(devId);
    if (d < 0) return -1;
    Port p;
    p.dev = d; p.name = name; p.pos = pos; p.normal = normal;
    int seq = (int)gDevs[d].ports.size() + 1;
    p.mac = fmt("02:1A:%02X:%02X:00:%02X", d + 1, seq, 0x10 + d * 7);
    gPorts.push_back(p);
    gPortTrafficUntil.push_back(0.0);
    int idx = (int)gPorts.size() - 1;
    gDevs[d].ports.push_back(idx);
    return idx;
}

int addSubif(int dev, int parentPort, const std::string& name, int dot1q) {
    if (dev < 0 || dev >= (int)gDevs.size()) return -1;
    if (parentPort < 0 || parentPort >= (int)gPorts.size() || gPorts[parentPort].dev != dev || dot1q < 1 || dot1q > 4094) return -1;
    if (gPorts[parentPort].parent >= 0) return -1;         // только поверх физического
    int dup = findDevPortByName(dev, name);
    if (dup >= 0) return dup;
    Port p;
    p.dev = dev; p.name = name; p.parent = parentPort; p.dot1q = dot1q;
    p.pos = gPorts[parentPort].pos; p.normal = gPorts[parentPort].normal;
    int seq = (int)gDevs[dev].ports.size() + 1;
    p.mac = fmt("02:1A:%02X:%02X:00:%02X", dev + 1, seq, 0x10 + dev * 7);
    gPorts.push_back(p);
    gPortTrafficUntil.push_back(0.0);
    int idx = (int)gPorts.size() - 1;
    gDevs[dev].ports.push_back(idx);
    return idx;
}

void removeSubif(int dev, int portIdx) {
    if (dev < 0 || dev >= (int)gDevs.size() || portIdx < 0 || portIdx >= (int)gPorts.size() || gPorts[portIdx].dev != dev) return;
    if (gPorts[portIdx].parent < 0) return;
    gDevs[dev].ports.erase(std::remove(gDevs[dev].ports.begin(), gDevs[dev].ports.end(), portIdx), gDevs[dev].ports.end());
    gPorts.erase(gPorts.begin() + portIdx);
    if (portIdx < (int)gPortTrafficUntil.size()) gPortTrafficUntil.erase(gPortTrafficUntil.begin() + portIdx);
    for (Port& p : gPorts) {
        if (p.parent > portIdx) p.parent--;
        if (p.link > portIdx) p.link--;
        else if (p.link == portIdx) p.link = -1;
    }
    for (DeviceInfo& d : gDevs)
        for (int& pi : d.ports) if (pi > portIdx) pi--;
}

int findPort(const char* devId, const char* portName) {
    int d = findDevice(devId);
    if (d < 0) return -1;
    return findDevPortByName(d, portName);
}

int findDevPortByName(int dev, const std::string& name) {
    if (dev < 0 || dev >= (int)gDevs.size()) return -1;
    for (int pi : gDevs[dev].ports)
        if (gPorts[pi].name == name) return pi;
    return -1;
}

bool connectPorts(int a, int b, int colorIdx) {
    if (a < 0 || b < 0 || a >= (int)gPorts.size() || b >= (int)gPorts.size() || a == b) return false;
    if (gPorts[a].parent >= 0 || gPorts[b].parent >= 0) return false;
    if (gPorts[a].link >= 0 || gPorts[b].link >= 0) return false;
    int ci = (colorIdx >= 0) ? colorIdx : gNextColor++;
    Color col = CABLE_PALETTE[ci % 7];
    gPorts[a].link = b;  gPorts[a].linkColor = col;
    gPorts[b].link = a;  gPorts[b].linkColor = col;
    dhcpRefreshAll();
    return true;
}

bool connectByName(const char* devA, const char* portA, const char* devB, const char* portB, int colorIdx) {
    return connectPorts(findPort(devA, portA), findPort(devB, portB), colorIdx);
}

void disconnectPort(int a) {
    if (a < 0 || a >= (int)gPorts.size()) return;
    int b = gPorts[a].link;
    if (b < 0) return;
    gPorts[a].link = -1;
    gPorts[b].link = -1;
    dhcpRefreshAll();
}

std::string portTitle(int i) {
    if (i < 0 || i >= (int)gPorts.size()) return "?";
    return gDevs[gPorts[i].dev].label + " · " + gPorts[i].name;
}

void setNetCfg(const char* devId, const char* portName, const char* ip, int prefix, const char* gw) {
    int pi = findPort(devId, portName);
    if (pi < 0) { TraceLog(LOG_WARNING, "setNetCfg: port %s:%s not found", devId, portName); return; }
    uint32_t a = 0, g = 0;
    parseIpv4(ip ? ip : "", a);
    if (gw) parseIpv4(gw, g);
    gPorts[pi].ip = a;
    gPorts[pi].mask = ipMaskFromPrefix(prefix);
    gPorts[pi].gw = g;
    gPorts[pi].dhcp = false;
    gPorts[pi].leaseIp = gPorts[pi].leaseDns = 0;
    gPorts[pi].leaseUntil = gPorts[pi].renewAt = 0;
    gPorts[pi].leaseServer = -1;
}

int cableCount() {
    int n = 0;
    for (int i = 0; i < (int)gPorts.size(); i++)
        if (gPorts[i].parent < 0 && gPorts[i].link > i) n++;
    return n;
}

int freePortCount() {
    int n = 0;
    for (const Port& p : gPorts) if (p.parent < 0 && p.link < 0) n++;
    return n;
}

void resetTopology() {
    gPorts.clear();
    gDevs.clear();
    gPortTrafficUntil.clear();
    gNextColor = 0;
}

// ═══════════════════════════ ПОРТЫ: ФИЗИКА И ЛОГИКА ═══════════════════════════
int physPort(int pi) {
    int p = pi;
    int guard = 0;
    while (p >= 0 && p < (int)gPorts.size() && gPorts[p].parent >= 0 && guard++ < 8) p = gPorts[p].parent;
    return p;
}

bool portConfiguredUp(int pi) {
    if (pi < 0 || pi >= (int)gPorts.size()) return false;
    const Port& p = gPorts[pi];
    if (!p.enabled) return false;
    return p.parent < 0 ? true : portConfiguredUp(p.parent);
}
bool portAdminUp(int pi) {
    return portConfiguredUp(pi) && workshopOnline(gPorts[pi].dev);
}

bool portHasCable(int pi) {
    if (!portAdminUp(pi)) return false;
    int ph = physPort(pi);
    if (ph < 0 || ph >= (int)gPorts.size()) return false;
    int l = gPorts[ph].link;
    if (l < 0 || l >= (int)gPorts.size()) return false;
    return portAdminUp(l);
}

std::string portCableText(int pi) {
    if (pi < 0 || pi >= (int)gPorts.size()) return "?";
    const Port& p = gPorts[pi];
    if (!portConfiguredUp(pi)) return "административно выключен (shutdown)";
    if (!workshopOnline(p.dev)) return "нет питания или сетевой адаптер не готов";
    int ph = physPort(pi);
    if (ph < 0 || ph >= (int)gPorts.size()) return "?";
    int l = gPorts[ph].link;
    if (l < 0 || l >= (int)gPorts.size()) return "кабель не подключён";
    std::string s = fmt("кабель → %s · %s", gDevs[gPorts[l].dev].label.c_str(), gPorts[l].name.c_str());
    if (!portAdminUp(l)) s += " · нет линка (питание / shutdown на другом конце)";
    if (p.dot1q > 0) s += fmt(" · dot1Q %d", p.dot1q);
    return s;
}

// ═══════════════════════════ ТИПЫ УСТРОЙСТВ ═══════════════════════════
bool devIsSwitch(int d) { return d >= 0 && d < (int)gDevs.size() && gDevs[d].kind == "switch"; }
bool devIsRouter(int d) { return d >= 0 && d < (int)gDevs.size() && gDevs[d].kind == "router"; }
bool devIsIsp(int d) { return d >= 0 && d < (int)gDevs.size() && gDevs[d].kind == "isp"; }
bool devIsEndDevice(int d) {
    return d >= 0 && d < (int)gDevs.size() && (gDevs[d].kind == "pc" || gDevs[d].kind == "server" || gDevs[d].kind == "printer");
}
const char* devKindRu(const std::string& kind) {
    if (kind == "pc") return "рабочая станция";
    if (kind == "switch") return "коммутатор L2";
    if (kind == "router") return "маршрутизатор";
    if (kind == "server") return "сервер";
    if (kind == "printer") return "сетевой принтер";
    if (kind == "isp") return "шлюз провайдера";
    return "устройство";
}

// ═══════════════════════════ VLAN ═══════════════════════════
bool vlanEnsure(int dev, int id, const std::string& name) {
    if (dev < 0 || id < 1 || id > 4094) return false;
    for (Vlan& v : gDevs[dev].vlans) {
        if (v.id == id) { if (!name.empty()) v.name = name; return false; }
    }
    Vlan v; v.id = id; v.name = name.empty() ? fmt("vlan%d", id) : name;
    gDevs[dev].vlans.push_back(v);
    return true;
}

const char* vlanName(int dev, int id) {
    if (dev >= 0 && dev < (int)gDevs.size())
        for (const Vlan& v : gDevs[dev].vlans)
            if (v.id == id) return v.name.c_str();
    return "—";
}

std::string vlanListStr(int dev) {
    if (dev < 0 || dev >= (int)gDevs.size()) return "";
    std::string s;
    for (const Vlan& v : gDevs[dev].vlans) {
        if (!s.empty()) s += " ";
        s += fmt("%d(%s)", v.id, v.name.c_str());
    }
    return s;
}

bool trunkAllowsVlan(const Port& p, int vlan) {
    if (vlan < 1 || vlan > 4094) return false;
    if (p.trunkAllowed.empty()) return true;
    return std::find(p.trunkAllowed.begin(), p.trunkAllowed.end(), vlan) != p.trunkAllowed.end();
}

// ═══════════════════════════ IP-АДРЕСА ═══════════════════════════
uint32_t ipMake(int a, int b, int c, int d) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | (uint32_t)d;
}
uint32_t ipMaskFromPrefix(int p) {
    if (p <= 0) return 0u;
    if (p >= 32) return 0xFFFFFFFFu;
    return 0xFFFFFFFFu << (32 - p);
}
int ipPrefix(uint32_t mask) {
    int n = 0;
    for (int i = 31; i >= 0; i--) { if (mask & (1u << i)) n++; else break; }
    return n;
}
std::string ipStr(uint32_t ip) {
    return fmt("%u.%u.%u.%u", (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
}
std::string ipStrCidr(uint32_t ip, uint32_t mask) {
    return ipStr(ip) + fmt("/%d", ipPrefix(mask));
}
bool inSubnet(uint32_t ip, uint32_t mask, uint32_t target) {
    return (ip & mask) == (target & mask);
}
bool parseIpv4(const std::string& s, uint32_t& out) {
    int parts[4]; int pi = 0; size_t i = 0;
    while (pi < 4) {
        if (i >= s.size() || !isdigit((unsigned char)s[i])) return false;
        int v = 0, digits = 0;
        while (i < s.size() && isdigit((unsigned char)s[i])) {
            v = v * 10 + (s[i] - '0'); i++;
            if (++digits > 3) return false;
        }
        if (v > 255) return false;
        parts[pi++] = v;
        if (pi < 4) { if (i >= s.size() || s[i] != '.') return false; i++; }
    }
    if (i != s.size()) return false;
    out = ipMake(parts[0], parts[1], parts[2], parts[3]);
    return true;
}
// "192.168.10.5/24" или "192.168.10.5/255.255.255.0"
bool parseIpSpec(const std::string& spec, uint32_t& ip, uint32_t& mask) {
    size_t slash = spec.find('/');
    if (slash == std::string::npos) return false;
    if (!parseIpv4(spec.substr(0, slash), ip)) return false;
    return parseMaskSpec(spec.substr(slash + 1), mask);
}
bool parseMaskSpec(const std::string& spec, uint32_t& mask) {
    if (spec.empty()) return false;
    if (spec.find('.') != std::string::npos) {
        if (!parseIpv4(spec, mask)) return false;
        int pref = ipPrefix(mask);
        if (ipMaskFromPrefix(pref) != mask) return false;
        if (pref < 1 || pref > 30) return false;
        return true;
    }
    if (spec.size() > 2) return false;
    for (char c : spec) if (!isdigit((unsigned char)c)) return false;
    int pref = atoi(spec.c_str());
    if (pref < 1 || pref > 30) return false;
    mask = ipMaskFromPrefix(pref);
    return true;
}
bool dhcpParseHost(int pi, const std::string& tok, int& host, std::string& err) {
    if (pi < 0 || pi >= (int)gPorts.size()) { err = "Нет интерфейса."; return false; }
    const Port& sp = gPorts[pi];
    if (!sp.ip || !sp.mask || ~sp.mask <= 1u) {
        err = "Сначала настройте пригодную IPv4-подсеть интерфейса.";
        return false;
    }
    const uint32_t limit = std::min(254u, ~sp.mask - 1u);
    uint32_t ip = 0, value = 0;
    if (parseIpv4(tok, ip)) {
        if (!inSubnet(sp.ip, sp.mask, ip) || !isUsableHost(ip,sp.mask)) {
            err = fmt("Адрес %s не входит в диапазон хостов %s.",tok.c_str(),ipStrCidr(sp.ip,sp.mask).c_str());
            return false;
        }
        value = ip & ~sp.mask;
    } else {
        if (tok.empty() || tok.size() > 3) { err = "Неверный номер хоста."; return false; }
        for (char c : tok)
            if (!isdigit((unsigned char)c)) { err = "Неверный номер хоста."; return false; }
        value = (uint32_t)atoi(tok.c_str());
    }
    if (value < 1u || value > limit) {
        err = fmt("Номер хоста в данном учебном пуле: от 1 до %u.",limit);
        return false;
    }
    host = (int)value;
    return true;
}

bool isUsableHost(uint32_t ip, uint32_t mask) {
    uint32_t net = ip & mask;
    uint32_t bcast = net | ~mask;
    const uint32_t first = ip >> 24;
    return first > 0 && first != 127 && first < 224 && ip != net && ip != bcast;
}

// ═══════════════════════════ L2: ПУТИ ЧЕРЕЗ СВИТЧИ (VLAN / TRUNK) ═══════════════════════════
namespace {
const int VLAN_TAGS = 4096;
inline int l2Key(int port, int tag) { return port * VLAN_TAGS + tag; }

// Кадр с тегом inTag пришёл в порт коммутатора: какой VLAN внутри свитча?
bool swClassify(const Port& in, int inTag, int& vlan) {
    if (in.trunk) {
        if (inTag == 0) { vlan = in.nativeVlan; return true; }
        if (!trunkAllowsVlan(in, inTag)) return false;
        vlan = inTag;
        return true;
    }
    if (inTag != 0) return false;         // access-порт не принимает тегированные кадры
    vlan = in.accessVlan;
    return true;
}

// Каким тегом (0 = untagged) кадр VLAN выйдет из порта коммутатора?
bool swEmit(const Port& out, int vlan, int& outTag) {
    if (out.trunk) {
        if (vlan == out.nativeVlan) { outTag = 0; return true; }
        if (!trunkAllowsVlan(out, vlan)) return false;
        outTag = vlan;
        return true;
    }
    if (out.accessVlan != vlan) return false;
    outTag = 0;
    return true;
}
}  // namespace

// Ищем путь кадра от порта fromPort до порта toPort с учётом access/trunk VLAN и
// подинтерфейсов dot1Q. Состояние поиска: (порт выхода в кабель, тег кадра).
bool l2FindPath(int fromPort, int toPort, std::vector<int>* outPorts) {
    if (fromPort < 0 || toPort < 0 || fromPort == toPort) return false;
    if (fromPort >= (int)gPorts.size() || toPort >= (int)gPorts.size()) return false;
    if (!portHasCable(fromPort) || !portHasCable(toPort)) return false;
    const int pf = physPort(fromPort), pt = physPort(toPort);
    if (pf == pt) return false;
    const int startTag = gPorts[fromPort].dot1q;
    const int dstTag   = gPorts[toPort].dot1q;
    const int n = (int)gPorts.size();

    std::unordered_map<int,int> prev;
    prev.reserve(n * 2);
    std::vector<int> q;
    q.reserve(n * 4);
    const int startKey = l2Key(pf, startTag);
    prev[startKey] = -1;
    q.push_back(startKey);
    int found = -1;

    for (size_t qi = 0; qi < q.size() && found < 0; qi++) {
        const int key = q[qi];
        const int p = key / VLAN_TAGS, tag = key % VLAN_TAGS;
        const Port& pp = gPorts[p];
        if (!portHasCable(p)) continue;
        const int v = pp.link;
        if (!portAdminUp(v)) continue;
        // кадр дошёл по кабелю до порта v
        if (v == pt && tag == dstTag) { found = key; break; }
        const int dv = gPorts[v].dev;
        if (!devIsSwitch(dv)) continue;             // не-свитчи кадр дальше L2 не передают
        int vlan = 0;
        if (!swClassify(gPorts[v], tag, vlan)) continue;
        for (int r : gDevs[dv].ports) {
            const Port& rp = gPorts[r];
            if (r == v || rp.parent >= 0 || !portHasCable(r)) continue;
            int outTag = 0;
            if (!swEmit(rp, vlan, outTag)) continue;
            int nk = l2Key(r, outTag);
            if (!prev.emplace(nk, key).second) continue;
            q.push_back(nk);
        }
    }
    if (found < 0) return false;
    if (outPorts) {
        std::vector<int> rev;
        for (int k = found; k >= 0; k = prev[k]) rev.push_back(k / VLAN_TAGS);
        std::reverse(rev.begin(), rev.end());
        rev.push_back(pt);
        *outPorts = rev;
    }
    return true;
}

std::vector<int> portsToDevPath(const std::vector<int>& ports) {
    std::vector<int> devs;
    for (int p : ports) {
        int d = gPorts[p].dev;
        if (devs.empty() || devs.back() != d) devs.push_back(d);
    }
    return devs;
}

std::string devPathStr(const std::vector<int>& devs) {
    std::string s;
    for (size_t i = 0; i < devs.size(); i++) {
        if (i) s += " → ";
        s += gDevs[devs[i]].label;
    }
    return s;
}

// Все порты чужих устройств, достижимые по L2 из fromPort (через свитчи, с учётом VLAN).
void l2Reachable(int fromPort, std::vector<int>& outPorts) {
    outPorts.clear();
    if (fromPort < 0 || fromPort >= (int)gPorts.size()) return;
    if (!portHasCable(fromPort)) return;
    const int pf = physPort(fromPort);
    const int startTag = gPorts[fromPort].dot1q;
    const int srcDev = gPorts[fromPort].dev;
    const int n = (int)gPorts.size();
    std::unordered_set<int> seen;
    seen.reserve(n * 2);
    std::vector<int> q;
    const int startKey = l2Key(pf, startTag);
    seen.insert(startKey);
    q.push_back(startKey);

    for (size_t qi = 0; qi < q.size(); qi++) {
        const int key = q[qi];
        const int p = key / VLAN_TAGS, tag = key % VLAN_TAGS;
        const Port& pp = gPorts[p];
        if (!portHasCable(p)) continue;
        const int v = pp.link;
        if (!portAdminUp(v)) continue;
        const int dv = gPorts[v].dev;
        if (devIsSwitch(dv)) {
            int vlan = 0;
            if (!swClassify(gPorts[v], tag, vlan)) continue;
            for (int r : gDevs[dv].ports) {
                const Port& rp = gPorts[r];
                if (r == v || rp.parent >= 0 || !portHasCable(r)) continue;
                int outTag = 0;
                if (!swEmit(rp, vlan, outTag)) continue;
                int nk = l2Key(r, outTag);
                if (!seen.insert(nk).second) continue;
                q.push_back(nk);
            }
            continue;
        }
        if (dv == srcDev) continue;
        if (tag == 0) {
            if (gPorts[v].enabled) outPorts.push_back(v);
        } else {
            for (int sp : gDevs[dv].ports) {
                const Port& sp2 = gPorts[sp];
                if (sp2.parent == v && sp2.dot1q == tag && portAdminUp(sp)) outPorts.push_back(sp);
            }
        }
    }
    std::sort(outPorts.begin(), outPorts.end());
    outPorts.erase(std::unique(outPorts.begin(), outPorts.end()), outPorts.end());
}

std::vector<int> findPortsByIp(uint32_t ip) {
    std::vector<int> r;
    for (int i = 0; i < (int)gPorts.size(); i++)
        if (gPorts[i].ip == ip && portAdminUp(i)) r.push_back(i);
    return r;
}

// ═══════════════════════════ DHCP ═══════════════════════════
namespace {
struct DhcpOffer {
    bool ok = false;
    uint32_t ip = 0, mask = 0, gw = 0, dns = 0;
    int serverDev = -1, serverPort = -1;
    int leaseMin = 1440;
};

int poolLastHost(uint32_t mask) {
    const uint32_t hosts = ~mask;
    return hosts > 1 ? (int)std::min(254u, hosts - 1) : 0;
}

DhcpPool defaultPool(const std::string& iface) {
    DhcpPool p;
    p.iface = iface;
    return p;
}

// Предложение адреса для клиентского порта: ищем по L2 достижимый порт устройства
// с включённым DHCP-сервером, у которого есть статический адрес без шлюза (LAN-интерфейс).
// Диапазон, шлюз, DNS, аренда и исключения берутся из настроенного пула интерфейса.
DhcpOffer dhcpFindOffer(int clientPort, uint32_t preferIp) {
    DhcpOffer o;
    if (clientPort < 0 || !portHasCable(clientPort)) return o;
    std::vector<int> reached;
    l2Reachable(clientPort, reached);
    for (int s : reached) {
        const Port& sp = gPorts[s];
        int sd = sp.dev;
        if (!gDevs[sd].dhcpServer) continue;
        if (!portAdminUp(s) || !sp.ip || !sp.mask || sp.gw || sp.dhcp) continue;
        uint32_t net = sp.ip & sp.mask;

        DhcpPool poolStored;
        const DhcpPool* pp = dhcpFindPool(sd, s);
        const DhcpPool& pool = pp ? *pp : (poolStored = defaultPool(sp.name));
        const uint32_t gateway = pool.gw ? pool.gw : sp.ip;
        const uint32_t dns = pool.dns ? pool.dns : sp.ip;
        if (!inSubnet(sp.ip, sp.mask, gateway) || !isUsableHost(gateway,sp.mask) ||
            (dns >> 24) == 0 || (dns >> 24) == 127 || (dns >> 24) >= 224) continue;
        // Numeric limits are shared with displayed and saved CLI range.
        uint32_t first = 0, last = 0;
        if (!dhcpRangeBounds(sp.ip, sp.mask, pool, first, last)) continue;
        const int hs = (int)(first & ~sp.mask), he = (int)(last & ~sp.mask);

        auto excluded = [&](int host) {
            return std::find(pool.excludedHosts.begin(), pool.excludedHosts.end(), host) != pool.excludedHosts.end();
        };
        auto freeOn = [&](uint32_t cand, int host) {
            if (host < hs || host > he || excluded(host)) return false;
            if (!inSubnet(cand, sp.mask, sp.ip) || cand == sp.ip || !isUsableHost(cand, sp.mask)) return false;
            if (cand == gateway || cand == pool.dns) return false;
            for (int i = 0; i < (int)gPorts.size(); i++) {
                if (i == clientPort) continue;
                const Port& other = gPorts[i];
                if (other.ip == cand ||
                    (other.dhcp && other.leaseIp == cand && other.leaseUntil > gTime)) return false;
            }
            return true;
        };
        // при обновлении старая аренда сохраняется, если она всё ещё в этом пуле и свободна
        if (preferIp && inSubnet(preferIp, sp.mask, sp.ip)) {
            int ph = (int)(preferIp & ~sp.mask);
            if (freeOn(preferIp, ph)) {
                o = {true, preferIp, sp.mask, pool.gw ? pool.gw : sp.ip, pool.dns ? pool.dns : sp.ip, sd, s, pool.leaseMin};
                return o;
            }
        }
        for (int h = hs; h <= he; h++) {
            uint32_t cand = net | (uint32_t)h;
            if (freeOn(cand, h)) {
                o = {true, cand, sp.mask, pool.gw ? pool.gw : sp.ip, pool.dns ? pool.dns : sp.ip, sd, s, pool.leaseMin};
                return o;
            }
        }
    }
    return o;
}
}  // namespace

void dhcpLogEvent(int dev, const std::string& text) {
    if (dev < 0 || dev >= (int)gDevs.size()) return;
    int m = (int)(gTime / 60.0) % 100, s = (int)gTime % 60;
    std::vector<std::string>& log = gDevs[dev].leaseLog;
    log.push_back(fmt("[%02d:%02d] %s", m, s, text.c_str()));
    if (log.size() > 40) log.erase(log.begin());
}

namespace {
void applyOffer(int i, const DhcpOffer& o) {
    Port& p = gPorts[i];
    const uint32_t previous = p.ip;
    p.ip = o.ip; p.mask = o.mask; p.gw = o.gw;
    p.leaseIp = o.ip; p.leaseDns = o.dns; p.leaseServer = o.serverDev;
    const double duration = std::max(1, o.leaseMin) * 60.0;
    p.leaseUntil = gTime + duration;
    p.renewAt = gTime + duration * 0.5;
    gDevs[p.dev].dns = o.dns;
    if (previous != o.ip) {
        dhcpLogEvent(p.dev, fmt("%s: получен %s от %s (шлюз %s, DNS %s, аренда %d мин)",
                               p.name.c_str(), ipStrCidr(o.ip,o.mask).c_str(), gDevs[o.serverDev].label.c_str(),
                               ipStr(o.gw).c_str(), ipStr(o.dns).c_str(), o.leaseMin));
        dhcpLogEvent(o.serverDev, fmt("%s · %s ← выдан %s (пул %s, аренда %d мин, шлюз %s, DNS %s)",
                                     gDevs[p.dev].label.c_str(), p.name.c_str(), ipStrCidr(o.ip,o.mask).c_str(),
                                     gPorts[o.serverPort].name.c_str(), o.leaseMin, ipStr(o.gw).c_str(), ipStr(o.dns).c_str()));
    }
}
void clearActiveLease(Port& p) {
    if (gDevs[p.dev].dns == p.leaseDns) gDevs[p.dev].dns = 0;
    p.ip = p.mask = p.gw = 0;
}
void releaseLease(Port& p) {
    p.leaseIp = p.leaseDns = 0;
    p.leaseUntil = p.renewAt = 0;
    p.leaseServer = -1;
}
}
static void refreshLeases(bool force) {
    // Reservations are held until expiration, including while a client is
    // unplugged. A DHCP server outage does not invalidate a live lease.
    for (Port& p : gPorts) {
        if (!p.dhcp) continue;
        if (p.leaseUntil <= gTime) {
            clearActiveLease(p);
            releaseLease(p);
        }
        if (!portHasCable((int)(&p - gPorts.data()))) clearActiveLease(p);
    }
    for (int i = 0; i < (int)gPorts.size(); ++i) {
        Port& p = gPorts[i];
        if (!p.dhcp || (!force && p.renewAt > gTime)) continue;
        DhcpOffer o = dhcpFindOffer(i, p.leaseIp);
        if (o.ok) {
            applyOffer(i, o);
        } else {
            // Failed renewal: retain valid parameters while attached.
            // DHCP discovery/renewal retried at most once per 5 seconds.
            p.renewAt = gTime + 5.0;
        }
    }
}

void dhcpRefreshAll() { refreshLeases(true); }

void dhcpTick() {
    static double lastCheck = -1;
    if (gTime >= lastCheck && gTime - lastCheck < 1.0) return;
    lastCheck = gTime;
    for (const Port& p : gPorts) {
        if (p.dhcp && (p.renewAt <= gTime ||
                      (p.leaseUntil > 0 && p.leaseUntil <= gTime))) {
            refreshLeases(false);
            return;
        }
    }
}

bool portHasDhcpLease(int portIdx) {
    return portIdx >= 0 && portIdx < (int)gPorts.size() && gPorts[portIdx].dhcp && gPorts[portIdx].ip != 0 && gPorts[portIdx].leaseUntil > gTime;
}

// ─────────────────────────── настраиваемые DHCP-пулы ───────────────────────────
uint32_t dhcpPoolEffectiveGw(uint32_t ifaceIp, const DhcpPool& pool) {
    return pool.gw ? pool.gw : ifaceIp;
}
uint32_t dhcpPoolEffectiveDns(uint32_t ifaceIp, const DhcpPool& pool) {
    return pool.dns ? pool.dns : ifaceIp;
}

bool dhcpRangeBounds(uint32_t ifaceIp, uint32_t ifaceMask, const DhcpPool& pool,
                     uint32_t& first, uint32_t& last) {
    const uint32_t net = ifaceIp & ifaceMask;
    const int limit = poolLastHost(ifaceMask);
    const bool defaultRange = pool.startHost == 100 && pool.endHost == 199;
    const int hs = defaultRange ? std::min(100,limit) : std::max(1,pool.startHost);
    const int he = std::min(pool.endHost,limit);
    if (!ifaceIp || !ifaceMask || limit == 0 || hs > he) return false;
    first = net | (uint32_t)hs;
    last = net | (uint32_t)he;
    return true;
}

std::string dhcpRangeText(uint32_t ifaceIp, uint32_t ifaceMask, const DhcpPool& pool) {
    uint32_t first = 0, last = 0;
    return dhcpRangeBounds(ifaceIp,ifaceMask,pool,first,last)
        ? ipStr(first) + "–" + ipStr(last) : "-";
}

DhcpPool* dhcpFindPool(int dev, int ifacePort) {
    if (dev < 0 || dev >= (int)gDevs.size() || ifacePort < 0 || ifacePort >= (int)gPorts.size()) return nullptr;
    if (gPorts[ifacePort].dev != dev) return nullptr;
    const std::string& ifn = gPorts[ifacePort].name;
    for (DhcpPool& p : gDevs[dev].dhcpPools)
        if (p.iface == ifn) return &p;
    return nullptr;
}

DhcpPool& dhcpPoolFor(int dev, int ifacePort) {
    DhcpPool* p = dhcpFindPool(dev, ifacePort);
    if (p) return *p;
    DhcpPool np = defaultPool(gPorts[ifacePort].name);
    gDevs[dev].dhcpPools.push_back(np);
    return gDevs[dev].dhcpPools.back();
}

bool dhcpPoolHasChanges(int dev, int ifacePort) {
    DhcpPool* p = dhcpFindPool(dev, ifacePort);
    if (!p) return false;
    return p->startHost != 100 || p->endHost != 199 || p->gw != 0 || p->dns != 0 ||
           p->leaseMin != 1440 || !p->excludedHosts.empty();
}

void dhcpResetPool(int dev, int ifacePort) {
    if (dev < 0 || ifacePort < 0) return;
    const std::string& ifn = gPorts[ifacePort].name;
    auto& v = gDevs[dev].dhcpPools;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const DhcpPool& p) { return p.iface == ifn; }), v.end());
}

std::string dhcpPoolSummary(const DhcpPool& pool, int dev, int ifacePort) {
    const Port& sp = gPorts[ifacePort];
    (void)dev;
    std::string s = fmt("%s · пул %s · шлюз %s · DNS %s · аренда %d мин",
                        padRight(sp.name, 9).c_str(),
                        sp.ip && sp.mask ? dhcpRangeText(sp.ip, sp.mask, pool).c_str() : "—",
                        sp.ip ? ipStr(dhcpPoolEffectiveGw(sp.ip, pool)).c_str() : "—",
                        sp.ip ? ipStr(dhcpPoolEffectiveDns(sp.ip, pool)).c_str() : "—",
                        pool.leaseMin);
    if (!pool.excludedHosts.empty()) {
        s += " · исключены:";
        uint32_t net = sp.ip & sp.mask;
        for (size_t i = 0; i < pool.excludedHosts.size(); i++) {
            if (i) s += ",";
            s += sp.ip ? ipStr(net | (uint32_t)pool.excludedHosts[i]) : fmt("%d", pool.excludedHosts[i]);
        }
    }
    return s;
}

std::vector<std::string> dhcpPoolLines(int dev) {
    std::vector<std::string> out;
    if (dev < 0) return out;
    for (int pi : gDevs[dev].ports) {
        const Port& p = gPorts[pi];
        if (!p.ip || !p.mask || p.gw || p.dhcp) continue;
        if (ipPrefix(p.mask) > 30) continue;
        DhcpPool def = defaultPool(p.name);
        const DhcpPool* pp = dhcpFindPool(dev, pi);
        const DhcpPool& pool = pp ? *pp : def;
        out.push_back(dhcpPoolSummary(pool, dev, pi));
    }
    return out;
}

// ═══════════════════════════ НАСТРОЙКА ИНТЕРФЕЙСОВ ═══════════════════════════
bool applyIp(int dev, int portIdx, const std::string& spec, std::vector<NetLine>& out) {
    if (dev < 0 || dev >= (int)gDevs.size() || portIdx < 0 || portIdx >= (int)gPorts.size() || gPorts[portIdx].dev != dev) return false;
    if (devIsSwitch(dev)) {
        out.push_back({"Коммутатор L2 не имеет IP-интерфейсов.", NC_AMBER});
        return false;
    }
    uint32_t ip = 0, mask = 0;
    if (!parseIpSpec(spec, ip, mask)) {
        out.push_back({fmt("Неверный формат адреса '%s'. Нужно: <ip>/<prefix>, например 192.168.10.50/24", spec.c_str()), NC_RED});
        return false;
    }
    if (!isUsableHost(ip, mask)) {
        out.push_back({fmt("%s — адрес сети или широковещательный для /%d. Возьми адрес хоста (например, .10 или .50).", ipStr(ip).c_str(), ipPrefix(mask)), NC_RED});
        return false;
    }
    int pi = portIdx;
    for (int oi = 0; oi < (int)gPorts.size(); oi++) {
        if (oi != pi && (gPorts[oi].ip == ip || (gPorts[oi].dhcp && gPorts[oi].leaseIp == ip && gPorts[oi].leaseUntil > gTime))) {
            out.push_back({fmt("Адрес %s уже занят: %s · %s", ipStr(ip).c_str(), gDevs[gPorts[oi].dev].label.c_str(), gPorts[oi].name.c_str()), NC_RED});
            out.push_back({"Выбери другой адрес в подсети.", NC_DIM});
            return false;
        }
    }
    Port& p = gPorts[pi];
    bool wasDhcp = p.dhcp;
    p.dhcp = false;
    releaseLease(p);
    p.ip = ip; p.mask = mask;
    out.push_back({fmt("%s: назначен IP %s (маска %s%s)", p.name.c_str(), ipStrCidr(ip, mask).c_str(), ipStr(mask).c_str(),
                       wasDhcp ? ", режим: вручную" : ""), NC_GREEN});
    if (p.gw && !inSubnet(ip, mask, p.gw)) {
        out.push_back({fmt("Внимание: старый шлюз %s вне новой подсети. Поправь: ip gw %s <новый-шлюз|none>", ipStr(p.gw).c_str(), p.name.c_str()), NC_AMBER});
    }
    return true;
}

bool applyGateway(int dev, int portIdx, const std::string& gwSpec, std::vector<NetLine>& out) {
    if (dev < 0 || dev >= (int)gDevs.size() || portIdx < 0 || portIdx >= (int)gPorts.size() || gPorts[portIdx].dev != dev) return false;
    if (devIsSwitch(dev)) {
        out.push_back({"Коммутатор L2 не имеет IP-интерфейсов.", NC_AMBER});
        return false;
    }
    Port& p = gPorts[portIdx];
    if (p.dhcp) {
        out.push_back({fmt("Интерфейс %s в режиме авто (DHCP). Сначала переключи на «вручную»: ip manual %s", p.name.c_str(), p.name.c_str()), NC_AMBER});
        return false;
    }
    if (strLower(gwSpec) == "none" || gwSpec == "0") {
        p.gw = 0;
        out.push_back({fmt("%s: шлюз по умолчанию удалён.", p.name.c_str()), NC_GREEN});
        return true;
    }
    uint32_t gw = 0;
    if (!parseIpv4(gwSpec, gw)) {
        out.push_back({fmt("Неверный IP шлюза '%s'.", gwSpec.c_str()), NC_RED});
        return false;
    }
    if (!p.ip) {
        out.push_back({fmt("Сначала назначь IP интерфейсу %s: ip set %s <ip>/<prefix>", p.name.c_str(), p.name.c_str()), NC_RED});
        return false;
    }
    if (!isUsableHost(gw, p.mask)) {
        out.push_back({"Шлюз должен быть допустимым адресом узла.", NC_RED});
        return false;
    }
    if (gw == p.ip) {
        out.push_back({"Шлюз не может совпадать с собственным IP интерфейса.", NC_RED});
        return false;
    }
    if (!inSubnet(p.ip, p.mask, gw)) {
        out.push_back({fmt("Шлюз %s вне подсети %s. Нужен адрес из %s/%d.", ipStr(gw).c_str(), ipStrCidr(p.ip, p.mask).c_str(), ipStr(p.ip & p.mask).c_str(), ipPrefix(p.mask)), NC_RED});
        return false;
    }
    p.gw = gw;
    out.push_back({fmt("%s: шлюз по умолчанию %s", p.name.c_str(), ipStr(gw).c_str()), NC_GREEN});
    return true;
}

bool applyDhcp(int dev, int portIdx, bool on, std::vector<NetLine>& out) {
    if (dev < 0 || dev >= (int)gDevs.size() || portIdx < 0 || portIdx >= (int)gPorts.size() || gPorts[portIdx].dev != dev) return false;
    if (devIsSwitch(dev)) {
        out.push_back({"Коммутатор L2 не имеет IP-интерфейсов.", NC_AMBER});
        return false;
    }
    if (devIsRouter(dev)) {
        out.push_back({"Маршрутизатор раздаёт адреса сам — его интерфейсы настраиваются вручную.", NC_AMBER});
        return false;
    }
    Port& p = gPorts[portIdx];
    if (!on) {
        p.dhcp = false;
        releaseLease(p);
        if (p.ip) {
            out.push_back({fmt("%s: режим «вручную», адрес %s сохранён как статический.", p.name.c_str(), ipStrCidr(p.ip, p.mask).c_str()), NC_GREEN});
            dhcpLogEvent(dev, fmt("%s: авто-режим выключен, адрес %s закреплён вручную", p.name.c_str(), ipStrCidr(p.ip, p.mask).c_str()));
        } else {
            out.push_back({fmt("%s: режим «вручную», IP не назначен. Задай: ip set %s <ip>/<prefix>", p.name.c_str(), p.name.c_str()), NC_AMBER});
        }
        return true;
    }
    p.dhcp = true;
    // Explicit "ip auto" is a fresh discovery, unlike a periodic renewal:
    // release the old local lease so the exercise can request current pool
    // options and the first available address.
    clearActiveLease(p);
    releaseLease(p);
    dhcpLogEvent(dev, fmt("%s: включён авто-режим (DHCP), ищем сервер…", p.name.c_str()));
    DhcpOffer o = dhcpFindOffer(portIdx, 0);
    p.renewAt = gTime + 5.0;
    if (o.ok) {
        p.ip = o.ip; p.mask = o.mask; p.gw = o.gw;
        p.leaseIp = o.ip; p.leaseDns = o.dns; p.leaseServer = o.serverDev;
        p.leaseUntil = gTime + std::max(1, o.leaseMin) * 60.0;
        p.renewAt = gTime + std::max(1, o.leaseMin) * 30.0;
        gDevs[dev].dns = o.dns;
        dhcpLogEvent(dev, fmt("%s: получен %s от %s, шлюз %s, DNS %s, аренда %d мин", p.name.c_str(),
                              ipStrCidr(o.ip, o.mask).c_str(), gDevs[o.serverDev].label.c_str(),
                              ipStr(o.gw).c_str(), ipStr(o.dns).c_str(), o.leaseMin));
        if (o.serverPort >= 0)
            dhcpLogEvent(o.serverDev, fmt("%s · %s ← выдан %s (пул %s, аренда %d мин, шлюз %s, DNS %s)",
                                          gDevs[dev].label.c_str(), p.name.c_str(), ipStrCidr(o.ip, o.mask).c_str(),
                                          gPorts[o.serverPort].name.c_str(), o.leaseMin, ipStr(o.gw).c_str(), ipStr(o.dns).c_str()));
        out.push_back({fmt("%s: режим «автоматически (DHCP)» — получен %s, шлюз %s, DNS %s от %s.",
                           p.name.c_str(), ipStrCidr(o.ip, o.mask).c_str(), ipStr(o.gw).c_str(), ipStr(o.dns).c_str(),
                           gDevs[o.serverDev].label.c_str()), NC_GREEN});
    } else {
        dhcpLogEvent(dev, fmt("%s: адрес не получен — DHCP-сервер не найден", p.name.c_str()));
        out.push_back({fmt("%s: режим «автоматически (DHCP)», но адрес не получен.", p.name.c_str()), NC_AMBER});
        out.push_back({"DHCP-сервер не найден: проверь кабель до свитча и что R-1 подключён к сети.", NC_DIM});
    }
    return true;
}

bool setDhcpServer(int dev, bool on, std::vector<NetLine>& out) {
    if (!devIsRouter(dev)) {
        out.push_back({"DHCP-сервер есть только на маршрутизаторе (R-1).", NC_AMBER});
        return false;
    }
    gDevs[dev].dhcpServer = on;
    dhcpRefreshAll();
    if (on) {
        out.push_back({fmt("DHCP-сервер на %s включён.", gDevs[dev].label.c_str()), NC_GREEN});
        for (const std::string& l : dhcpPoolLines(dev)) out.push_back({"  " + l, NC_WHITE});
    } else {
        out.push_back({fmt("DHCP-сервер на %s выключен. Действующие аренды сохраняются до истечения срока; новые адреса не выдаются.", gDevs[dev].label.c_str()), NC_AMBER});
    }
    return true;
}

// ═══════════════════════════ МАРШРУТИЗАЦИЯ И ТРАССИРОВКА ═══════════════════════════
namespace {
// Ищем исходящий порт по connected-подсетям (самый длинный префикс).
int connectedRoute(int dev, uint32_t target) {
    int best = -1, bestPref = -1;
    for (int pi : gDevs[dev].ports) {
        const Port& p = gPorts[pi];
        if (!portAdminUp(pi) || !p.ip || !p.mask) continue;
        if (!inSubnet(p.ip, p.mask, target)) continue;
        int pref = ipPrefix(p.mask);
        if (pref > bestPref) { bestPref = pref; best = pi; }
    }
    return best;
}

// Разрешение next-hop статического маршрута: connected или другой (не default) статический маршрут.
int resolveNextHop(int dev, uint32_t nh, int depth, uint32_t& outNextHop) {
    if (depth > 4) return -1;
    int cp = connectedRoute(dev, nh);
    if (cp >= 0) { outNextHop = nh; return cp; }
    int best = -1, bestPref = -1;
    uint32_t bestNh = 0;
    for (const StaticRoute& r : gDevs[dev].routes) {
        if (r.mask == 0) continue;                 // default не используем для разрешения next-hop
        if ((nh & r.mask) != (r.net & r.mask)) continue;
        int pref = ipPrefix(r.mask);
        if (pref > bestPref) { bestPref = pref; best = -2; bestNh = r.nh; }
    }
    if (best == -2) {
        int op = resolveNextHop(dev, bestNh, depth + 1, outNextHop);
        if (op >= 0) return op;
    }
    return -1;
}

struct RouteDecision {
    bool found = false;
    int  outPort = -1;
    uint32_t nextHop = 0;
    bool connected = false;
};

// Выбор маршрута на устройстве: connected-подсети, затем статические маршруты (длиннейший префикс).
RouteDecision routeLookup(int dev, uint32_t target) {
    RouteDecision d;
    int bestPref = -1;
    for (int pi : gDevs[dev].ports) {
        const Port& p = gPorts[pi];
        if (!portAdminUp(pi) || !p.ip || !p.mask) continue;
        if (!inSubnet(p.ip, p.mask, target)) continue;
        int pref = ipPrefix(p.mask);
        if (pref > bestPref) { bestPref = pref; d.found = true; d.outPort = pi; d.nextHop = target; d.connected = true; }
    }
    int sBest = -1, sPref = -1;
    uint32_t sNh = 0;
    for (const StaticRoute& r : gDevs[dev].routes) {
        if ((target & r.mask) != (r.net & r.mask)) continue;
        int pref = (r.mask == 0) ? 0 : ipPrefix(r.mask);
        if (pref > sPref) { sPref = pref; sBest = 0; sNh = r.nh; }
    }
    if (sBest == 0 && sPref > bestPref) {
        d.found = true;
        d.connected = false;
        uint32_t resolved = 0;
        d.outPort = resolveNextHop(dev, sNh, 0, resolved);
        d.nextHop = resolved ? resolved : sNh;
    }
    return d;
}

void appendDevs(std::vector<int>& dst, const std::vector<int>& seg) {
    for (int d : seg) {
        if (d < 0) continue;
        if (dst.empty() || dst.back() != d) dst.push_back(d);
    }
}
void appendPorts(std::vector<int>& dst, const std::vector<int>& seg) {
    for (int p : seg) if (p >= 0) dst.push_back(p);
}
}  // namespace

static RouteTrace ipTraceForward(int srcDev, uint32_t target) {
    RouteTrace tr;
    tr.target = target;
    if (target == 0 || (target >> 24) >= 224) {
        tr.message = "Недопустимый IPv4-адрес назначения."; return tr;
    }
    if (srcDev < 0 || srcDev >= (int)gDevs.size()) { tr.message = "Устройство не найдено."; return tr; }
    if (!workshopOnline(srcDev)) { tr.message = "Устройство обесточено или неисправно."; return tr; }
    const DeviceInfo& S = gDevs[srcDev];

    // 0) собственный адрес
    for (int pi : S.ports) {
        if (gPorts[pi].ip == target && portAdminUp(pi)) {
            tr.ok = true; tr.local = true; tr.ttl = 64; tr.finalDev = srcDev; tr.sourceIp = target;
            tr.devs.push_back(srcDev);
            return tr;
        }
    }

    // есть ли вообще IP у отправителя
    bool anyIp = false, anyGw = false, anyDhcpWait = false;
    for (int pi : S.ports) {
        const Port& p = gPorts[pi];
        if (!portAdminUp(pi)) continue;
        if (p.ip) anyIp = true;
        if (p.gw) anyGw = true;
        if (p.dhcp && !p.ip) anyDhcpWait = true;
    }
    if (!anyIp) {
        if (anyDhcpWait) {
            tr.message = "Нет IP-адреса: интерфейс в режиме DHCP не получил адрес (сервер недоступен).";
            tr.hint = "Проверь кабель до свитча и DHCP-сервер на R-1 или задай адрес вручную.";
        } else {
            tr.message = "Нет IP-адреса ни на одном интерфейсе.";
            tr.hint = "Настрой вручную: ip set <интерфейс> <ip>/<prefix>  и  ip gw <интерфейс> <шлюз>";
        }
        return tr;
    }

    int curDev = srcDev;
    int routerHops = 0;
    uint32_t routerEntryIp = 0;       // IP интерфейса роутера, куда пришёл пакет («Ответ от ...»)
    const bool srcIsRouter = devIsRouter(srcDev);
    (void)srcIsRouter;

    for (int step = 0; step < 12; step++) {
        const DeviceInfo& D = gDevs[curDev];
        const bool isRouter = devIsRouter(curDev);
        const bool atSource = (curDev == srcDev);
        const std::string fromIp = (routerEntryIp ? ipStr(routerEntryIp) : std::string("?"));

        // A routed packet addressed to any local interface of the receiving
        // router is delivered locally instead of forwarded back out.
        if (!atSource) {
            for (int pi : D.ports) {
                if (gPorts[pi].ip == target && portAdminUp(pi)) {
                    tr.ok = true; tr.finalDev = curDev; tr.ttl = 64 - routerHops;
                    return tr;
                }
            }
        }

        int egress = -1;
        uint32_t nextHop = 0;
        bool connected = false;

        if (isRouter) {
            RouteDecision d = routeLookup(curDev, target);
            if (!d.found) {
                if (atSource)
                    tr.message = fmt("Нет маршрута до %s: сеть %s недоступна.", ipStr(target).c_str(), ipStr(target).c_str());
                else
                    tr.message = fmt("Ответ от %s: сеть %s недоступна (на %s нет маршрута в эту подсеть).",
                                     fromIp.c_str(), ipStr(target).c_str(), D.label.c_str());
                tr.hint = "Добавь маршрут на роутере: ip route <сеть> <маска> <шлюз>.";
                return tr;
            }
            egress = d.outPort; nextHop = d.nextHop; connected = d.connected;
            if (egress < 0) {
                if (atSource) tr.message = fmt("сеть %s недоступна: следующий узел %s не найден в подключённых подсетях.", ipStr(target).c_str(), ipStr(nextHop).c_str());
                else tr.message = fmt("Ответ от %s: сеть %s недоступна — следующий узел %s не найден в подключённых подсетях %s.", fromIp.c_str(), ipStr(target).c_str(), ipStr(nextHop).c_str(), D.label.c_str());
                tr.hint = "Проверь ip route и адреса интерфейсов роутера.";
                return tr;
            }
        } else {
            // оконечное устройство (или ISP): своя подсеть, затем шлюз по умолчанию
            int bestPref = -1;
            for (int pi : D.ports) {
                const Port& p = gPorts[pi];
                if (!portAdminUp(pi) || !p.ip || !p.mask) continue;
                if (!inSubnet(p.ip, p.mask, target)) continue;
                int pref = ipPrefix(p.mask);
                if (pref > bestPref) { bestPref = pref; egress = pi; }
            }
            if (egress >= 0) {
                connected = true; nextHop = target;
            } else {
                for (int pi : D.ports) {
                    const Port& p = gPorts[pi];
                    if (portAdminUp(pi) && p.ip && p.mask && p.gw) { egress = pi; break; }
                }
                if (egress >= 0) {
                    connected = false; nextHop = gPorts[egress].gw;
                } else {
                    if (atSource) {
                        tr.message = fmt("Нет маршрута до %s: адрес вне всех локальных подсетей, а шлюз по умолчанию не задан.", ipStr(target).c_str());
                        if (!anyGw) tr.hint = "Задай шлюз: ip gw <интерфейс> <ip-роутера>";
                    } else {
                        tr.message = fmt("Ответ от %s: сеть %s недоступна.", fromIp.c_str(), ipStr(target).c_str());
                    }
                    return tr;
                }
            }
        }

        const Port& ep = gPorts[egress];
        if (atSource) tr.sourceIp = ep.ip;
        // проверка шлюза у оконечного устройства
        if (!isRouter && !connected && !inSubnet(ep.ip, ep.mask, ep.gw)) {
            tr.message = fmt("Шлюз %s не входит в подсеть интерфейса %s (%s).", ipStr(ep.gw).c_str(), ep.name.c_str(), ipStrCidr(ep.ip, ep.mask).c_str());
            tr.hint = fmt("Поправь: ip gw %s <ip-шлюза-из-этой-подсети>", ep.name.c_str());
            return tr;
        }
        if (!ep.enabled) {
            if (atSource) tr.message = fmt("Нет связи: интерфейс %s административно выключен (shutdown).", ep.name.c_str());
            else tr.message = fmt("Ответ от %s: сеть %s недоступна — интерфейс %s на %s административно выключен (shutdown).", fromIp.c_str(), ipStr(target).c_str(), ep.name.c_str(), D.label.c_str());
            tr.hint = fmt("Включи порт: interface %s → no shutdown", ep.name.c_str());
            return tr;
        }
        if (!portHasCable(egress)) {
            if (atSource) {
                tr.message = fmt("Нет связи: интерфейс %s не подключён кабелем.", ep.name.c_str());
                tr.hint = fmt("Проверь кабель от %s (%s) до свитча.", D.label.c_str(), ep.name.c_str());
            } else {
                tr.message = fmt("Ответ от %s: сеть %s недоступна — интерфейс %s на %s не подключён кабелем.", fromIp.c_str(), ipStr(target).c_str(), ep.name.c_str(), D.label.c_str());
            }
            return tr;
        }

        if (connected) {
            // доставка в непосредственно подключённую подсеть
            std::vector<int> targets = findPortsByIp(target);
            std::vector<int> path;
            int dst = -1;
            for (int t : targets) {
                if (t == egress) continue;
                if (l2FindPath(egress, t, &path)) { dst = t; break; }
            }
            if (dst >= 0) {
                appendDevs(tr.devs, portsToDevPath(path));
                appendPorts(tr.ports, path);
                tr.ok = true; tr.finalDev = gPorts[dst].dev; tr.ttl = 64 - routerHops;
                return tr;
            }
            if (targets.empty()) {
                if (atSource) {
                    tr.message = fmt("Запрос завершён: %s недоступен — такой IP-адрес никому не назначен.", ipStr(target).c_str());
                    tr.hint = "Проверь настройки адреса на целевом устройстве (F → Обзор).";
                } else {
                    tr.message = fmt("Ответ от %s: узел %s недоступен (такой IP-адрес никому не назначен).", fromIp.c_str(), ipStr(target).c_str());
                }
            } else {
                if (atSource) {
                    tr.message = fmt("Запрос завершён: %s недоступен — нет пути по кабелям от %s до %s.", ipStr(target).c_str(), D.label.c_str(), gDevs[gPorts[targets[0]].dev].label.c_str());
                    tr.hint = "Проверь кабели, VLAN/trunk на свитче и что порты не в shutdown.";
                } else {
                    tr.message = fmt("Ответ от %s: узел %s недоступен — нет связи от %s до %s.", fromIp.c_str(), ipStr(target).c_str(), D.label.c_str(), gDevs[gPorts[targets[0]].dev].label.c_str());
                }
            }
            return tr;
        }

        // пакет уходит на next-hop (шлюз или следующий маршрутизатор)
        std::vector<int> gwPorts = findPortsByIp(nextHop);
        int gwPort = -1;
        std::vector<int> pathToGw;
        for (int g : gwPorts) {
            if (l2FindPath(egress, g, &pathToGw)) { gwPort = g; break; }
        }
        if (gwPort < 0) {
            if (atSource && !isRouter) {
                if (gwPorts.empty()) tr.message = fmt("Шлюз %s недоступен: в сети нет устройства с таким адресом.", ipStr(nextHop).c_str());
                else tr.message = fmt("Шлюз %s недоступен: от %s нет связи до %s.", ipStr(nextHop).c_str(), D.label.c_str(), gDevs[gPorts[gwPorts[0]].dev].label.c_str());
                tr.hint = "Проверь VLAN/trunk и кабели до шлюза.";
            } else if (atSource && isRouter) {
                tr.message = fmt("сеть %s недоступна: следующий узел %s недоступен (нет L2-связи с %s).", ipStr(target).c_str(), ipStr(nextHop).c_str(), gwPorts.empty() ? "ним" : gDevs[gPorts[gwPorts[0]].dev].label.c_str());
                tr.hint = "Проверь кабель и VLAN до следующего маршрутизатора.";
            } else {
                if (gwPorts.empty()) tr.message = fmt("Ответ от %s: сеть %s недоступна — следующий узел %s не найден.", fromIp.c_str(), ipStr(target).c_str(), ipStr(nextHop).c_str());
                else tr.message = fmt("Ответ от %s: сеть %s недоступна — от %s нет связи до %s (next-hop %s).", fromIp.c_str(), ipStr(target).c_str(), D.label.c_str(), gDevs[gPorts[gwPorts[0]].dev].label.c_str(), ipStr(nextHop).c_str());
            }
            return tr;
        }
        const int gwDev = gPorts[gwPort].dev;

        if (gwDev == curDev) {
            tr.message = fmt("Петля маршрутизации: %s указывает сам на себя как шлюз.", D.label.c_str());
            return tr;
        }

        appendDevs(tr.devs, portsToDevPath(pathToGw));
        appendPorts(tr.ports, pathToGw);

        // цель — адрес самого шлюза/роутера?
        if (nextHop == target) {
            tr.ok = true; tr.finalDev = gwDev; tr.ttl = 64 - routerHops;
            return tr;
        }
        if (devIsIsp(gwDev)) {
            // пакет дошёл до шлюза провайдера: внутренние адреса он не обслуживает, внешние — да
            // The ISP is an abstract public Internet endpoint. Do not treat
            // an unreachable lab/private address as an Internet host.
            const uint32_t a = target >> 24, b = (target >> 16) & 255u;
            bool internal = a == 0 || a == 10 || a == 127 || a >= 224 ||
                            (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) ||
                            (a == 169 && b == 254) || (a == 100 && b >= 64 && b <= 127);
            for (const Port& p : gPorts) {
                if (p.ip == target || (p.dhcp && p.leaseIp == target && p.leaseUntil > gTime)) {
                    internal = true; break;
                }
            }
            if (!internal) {
                tr.ok = true; tr.internet = true; tr.finalDev = gwDev; tr.ttl = 64 - routerHops;
                return tr;
            }
            tr.message = "ISP не может доставить пакет к внутреннему или зарезервированному адресу.";
            tr.hint = "Проверь локальный маршрут, VLAN, питание и адрес назначения.";
            return tr;
        }
        if (!devIsRouter(gwDev)) {
            if (!isRouter)
                tr.message = fmt("Шлюз %s (%s) не является маршрутизатором и не умеет пересылать пакеты.", ipStr(nextHop).c_str(), gDevs[gwDev].label.c_str());
            else
                tr.message = fmt("сеть %s недоступна: следующий узел %s (%s) не умеет маршрутизировать пакеты.", ipStr(target).c_str(), ipStr(nextHop).c_str(), gDevs[gwDev].label.c_str());
            return tr;
        }
        routerHops++;
        if (routerHops > 8) {
            tr.message = fmt("Превышен лимит маршрутизаторов (петля маршрутизации) при доставке до %s.", ipStr(target).c_str());
            return tr;
        }
        curDev = gwDev;
        routerEntryIp = gPorts[gwPort].ip;
    }
    tr.message = fmt("Не удалось построить маршрут до %s.", ipStr(target).c_str());
    return tr;
}

RouteTrace ipTrace(int srcDev, uint32_t target) {
    RouteTrace forward = ipTraceForward(srcDev,target);
    // Internet service is abstracted by the ISP: return delivery is a
    // scenario assumption, not an actual route to an external server.
    if (!forward.ok || forward.local || forward.internet) return forward;
    RouteTrace reply = ipTraceForward(forward.finalDev,forward.sourceIp);
    if (!reply.ok || reply.finalDev != srcDev || reply.internet) {
        forward.ok = false;
        forward.returnFailed = true;
        forward.message = "Запрос доставлен, но ответ не вернулся: " +
                          (reply.message.empty() ? std::string("нет обратного маршрута.") : reply.message);
        forward.hint = reply.hint.empty() ? "Проверь шлюз назначения и обратный маршрут." : reply.hint;
        return forward;
    }
    forward.ttl = reply.ttl;
    appendPorts(forward.ports,reply.ports);
    return forward;
}

void portTrafficKick(const std::vector<int>& ports, double duration) {
    for (int pi : ports) {
        if (pi < 0 || pi >= (int)gPortTrafficUntil.size()) continue;
        int ph = physPort(pi);
        if (ph >= 0 && ph < (int)gPortTrafficUntil.size())
            gPortTrafficUntil[ph] = std::max(gPortTrafficUntil[ph], gTime + duration);
    }
}

// ═══════════════════════════ DNS ═══════════════════════════
bool dnsServerLookup(int serverDev, const std::string& name, uint32_t& outIp) {
    if (serverDev < 0 || serverDev >= (int)gDevs.size() || !workshopOnline(serverDev)) return false;
    std::string lo = strLower(name);
    for (const DnsRecord& r : gDevs[serverDev].dnsRecords)
        if (strLower(r.name) == lo) { outIp = r.ip; return true; }
    // собственное имя сервера
    const DeviceInfo& S = gDevs[serverDev];
    if (strLower(S.hostname) == lo || strLower(S.id) == lo || strLower(S.label) == lo) {
        for (int pi : S.ports) if (gPorts[pi].ip && portAdminUp(pi)) { outIp = gPorts[pi].ip; return true; }
    }
    // динамические записи: имена всех устройств офиса → их адрес
    for (int d = 0; d < (int)gDevs.size(); d++) {
        const DeviceInfo& D = gDevs[d];
        if (strLower(D.hostname) != lo && strLower(D.id) != lo && strLower(D.label) != lo) continue;
        for (int pi : D.ports) if (gPorts[pi].ip && portAdminUp(pi)) { outIp = gPorts[pi].ip; return true; }
    }
    return false;
}

bool resolveName(int dev, const std::string& name, uint32_t& outIp, std::vector<NetLine>* trace) {
    auto fail = [&](const std::string& a, const std::string& b = "", Color c = NC_RED) {
        if (trace) {
            trace->push_back({a, c});
            if (!b.empty()) trace->push_back({b, NC_DIM});
        }
        return false;
    };
    if (parseIpv4(name, outIp)) return true;
    if (dev < 0 || dev >= (int)gDevs.size()) { outIp = 0; return false; }
    std::string lo = strLower(name);
    const DeviceInfo& D = gDevs[dev];

    // собственное имя
    if (strLower(D.hostname) == lo || strLower(D.id) == lo || strLower(D.label) == lo) {
        for (int pi : D.ports) if (gPorts[pi].ip && portAdminUp(pi)) { outIp = gPorts[pi].ip; return true; }
    }

    if (D.dnsLookup && D.dns != 0) {
        RouteTrace tr = ipTrace(dev, D.dns);
        if (!tr.ok) {
            std::string msg = fmt("DNS-сервер %s недоступен: %s", ipStr(D.dns).c_str(), tr.message.c_str());
            return fail(msg, tr.hint);
        }
        int dnsDev = tr.finalDev;
        if (dnsDev < 0 || !gDevs[dnsDev].dnsServer) {
            return fail(fmt("На %s DNS-сервер выключен.", dnsDev >= 0 ? gDevs[dnsDev].label.c_str() : "?"),
                        "Включи DNS-сервер на R-1: ip dns server (в режиме configure terminal).");
        }
        if (dnsServerLookup(dnsDev, name, outIp)) {
            if (trace) trace->push_back({fmt("DNS: %s → %s (сервер %s)", name.c_str(), ipStr(outIp).c_str(), gDevs[dnsDev].label.c_str()), NC_DIM});
            return true;
        }
        return fail(fmt("DNS-сервер %s не знает имени '%s'.", gDevs[dnsDev].label.c_str(), name.c_str()),
                    "Проверь hostname устройства или добавь запись: ip host <имя> <ip>.");
    }

    // DNS не настроен / выключен — локальная таблица имён (как /etc/hosts)
    int foundDev = findDeviceByName(name);
    if (foundDev >= 0) {
        for (int pi : gDevs[foundDev].ports)
            if (gPorts[pi].ip && portAdminUp(pi)) {
                outIp = gPorts[pi].ip;
                if (trace) trace->push_back({fmt("%s → %s (локальная таблица имён, DNS не настроен)", name.c_str(), ipStr(outIp).c_str()), NC_DIM});
                return true;
            }
        return fail(fmt("У устройства %s не настроен IP-адрес.", gDevs[foundDev].label.c_str()));
    }
    return fail(fmt("Не удалось разрешить имя '%s': DNS не настроен, а в локальной таблице такого имени нет.", name.c_str()),
                "Задай DNS: ip name-server <ip> или обратись по IP-адресу.");
}
