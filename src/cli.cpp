// cli.cpp — консоль устройств в стиле Cisco IOS: enable → configure terminal →
// interface / vlan / ip route, а также привычные сокращения (ip set, ping, dhcp...).
#include "cli.hpp"
#include "config.hpp"

namespace {
struct CliSession {
    CliMode mode = CLI_USER;
    int ifPort = -1;
    int vlanId = 0;
    int dhcpPort = -1;
};
std::vector<CliSession> gSessions;

CliSession& sess(int dev) {
    if (dev >= (int)gSessions.size()) gSessions.resize(dev + 1);
    return gSessions[dev];
}

bool validHostnameToken(const std::string& n) {
    if (n.empty() || n.size() > 24) return false;
    for (char c : n)
        if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
    return true;
}

bool parseRouteMask(const std::string& s, uint32_t& mask) {
    if (s == "0" || s == "0.0.0.0") { mask = 0; return true; }
    return parseMaskSpec(s, mask);
}

std::string vlanCompact(const std::vector<int>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++) {
        if (i) s += ",";
        s += fmt("%d", v[i]);
    }
    return s;
}

// "10,20-22" → {10,20,21,22}
bool parseVlanList(const std::string& arg, std::vector<int>& out, std::string& err) {
    out.clear();
    size_t start = 0;
    while (start <= arg.size()) {
        size_t comma = arg.find(',', start);
        if (comma == std::string::npos) comma = arg.size();
        std::string part = arg.substr(start, comma - start);
        if (part.empty()) { err = "Пустой элемент в списке VLAN."; return false; }
        size_t dash = part.find('-');
        int a = 0, b = 0;
        if (dash == std::string::npos) {
            for (char c : part) if (!isdigit((unsigned char)c)) { err = fmt("Неверный номер VLAN: '%s'", part.c_str()); return false; }
            a = b = atoi(part.c_str());
        } else {
            std::string sa = part.substr(0, dash), sb = part.substr(dash + 1);
            for (char c : sa) if (!isdigit((unsigned char)c)) { err = fmt("Неверный диапазон VLAN: '%s'", part.c_str()); return false; }
            for (char c : sb) if (!isdigit((unsigned char)c)) { err = fmt("Неверный диапазон VLAN: '%s'", part.c_str()); return false; }
            a = atoi(sa.c_str()); b = atoi(sb.c_str());
        }
        if (a < 1 || b > 4094 || a > b) { err = fmt("VLAN вне диапазона 1–4094: '%s'", part.c_str()); return false; }
        for (int v = a; v <= b; v++)
            if (std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
        if (comma == arg.size()) break;
        start = comma + 1;
    }
    std::sort(out.begin(), out.end());
    return true;
}

// ─────────────────────────── справка по режимам ───────────────────────────
void pushHelpUser(std::vector<NetLine>& out) {
    out.push_back({"Режим EXEC (пользовательский). Доступные команды:", NC_CYAN});
    out.push_back({"  enable                     перейти в привилегированный режим (#)", NC_WHITE});
    out.push_back({"  show version               сведения об устройстве", NC_WHITE});
    out.push_back({"  exit                       закрыть сеанс / окно", NC_WHITE});
    out.push_back({"Подсказка: настройка выполняется в привилегированном режиме:", NC_DIM});
    out.push_back({"  enable → configure terminal → interface <if> / vlan <id> / ip route ...", NC_DIM});
}

void pushHelpPriv(int dev, std::vector<NetLine>& out) {
    out.push_back({"Привилегированный режим (hostname#). Команды:", NC_CYAN});
    out.push_back({"  configure terminal         войти в режим конфигурации (config)#", NC_WHITE});
    out.push_back({"  show running-config        текущая конфигурация устройства", NC_WHITE});
    out.push_back({"  show ip route              таблица маршрутов (connected + static)", NC_WHITE});
    out.push_back({"  show vlan brief            VLAN и порты (коммутатор)", NC_WHITE});
    out.push_back({"  show interfaces            состояние портов и IP", NC_WHITE});
    out.push_back({"  show ip arp | show ip dhcp | show ip dns", NC_WHITE});
    out.push_back({"  write memory               сохранить конфигурацию в sao.conf", NC_WHITE});
    out.push_back({"  ipconfig                   адреса, маски, шлюзы, DNS, MAC, режим", NC_WHITE});
    if (!devIsSwitch(dev)) {
        out.push_back({"  ip set <if> <ip>/<prefix>  назначить статический IP (сокращение)", NC_WHITE});
        out.push_back({"  ip gw <if> <ip|none>       шлюз по умолчанию (сокращение)", NC_WHITE});
        out.push_back({"  ip auto <if> | ip manual <if>   DHCP / ручной режим (сокращение)", NC_WHITE});
        out.push_back({"  ping <ip|имя>              проверить доступность (4 пакета)", NC_WHITE});
        out.push_back({"  nslookup <имя>             проверить разрешение имени через DNS", NC_WHITE});
        out.push_back({"  arp                        соседи в подключённых подсетях", NC_WHITE});
    }
    if (devIsRouter(dev)) out.push_back({"  dhcp [on|off|status]       DHCP-сервер и пулы адресов", NC_WHITE});
    out.push_back({"  show ports | ports         порты и куда воткнуты кабели", NC_WHITE});
    out.push_back({"  hostname [имя]             показать/сменить имя (сокращение)", NC_WHITE});
    out.push_back({"  disable                    вернуться в пользовательский режим", NC_WHITE});
    out.push_back({"  exit / clear               закрыть окно / очистить экран", NC_WHITE});
}

void pushHelpConfig(int dev, std::vector<NetLine>& out) {
    out.push_back({"Режим глобальной конфигурации (config)#:", NC_CYAN});
    out.push_back({"  hostname <имя>             имя устройства", NC_WHITE});
    out.push_back({"  interface <имя>            войти в интерфейс, например interface eth0", NC_WHITE});
    if (devIsRouter(dev)) {
        out.push_back({"  interface lan1.10          создать подинтерфейс (router-on-a-stick)", NC_WHITE});
        out.push_back({"  no interface lan1.10      удалить подинтерфейс", NC_WHITE});
    }
    if (devIsSwitch(dev)) {
        out.push_back({"  vlan <1-4094>              создать VLAN и войти в режим (config-vlan)#", NC_WHITE});
        out.push_back({"  no vlan <id>               удалить VLAN", NC_WHITE});
    }
    if (devIsRouter(dev)) {
        out.push_back({"  ip route <сеть> <маска> <шлюз>      статический маршрут", NC_WHITE});
        out.push_back({"  no ip route <сеть> <маска> [шлюз]   удалить маршрут", NC_WHITE});
        out.push_back({"  ip dns server / no ip dns server    DNS-сервер на устройстве", NC_WHITE});
        out.push_back({"  ip dhcp pool <интерфейс>            настроить DHCP-пул: range, default-router, dns-server, lease, excluded-address", NC_WHITE});
        out.push_back({"  no ip dhcp pool <интерфейс>         сбросить пул к умолчаниям (.100–.199)", NC_WHITE});
    }
    if (!devIsSwitch(dev)) {
        out.push_back({"  ip name-server <ip>        DNS-сервер, которым пользуется устройство", NC_WHITE});
        out.push_back({"  ip domain-lookup           разрешать имена через DNS (no — выключить)", NC_WHITE});
        out.push_back({"  ip host <имя> <ip>         локальная запись DNS (no ip host <имя> — удалить)", NC_WHITE});
    }
    out.push_back({"  do <команда>               выполнить команду привилегированного режима", NC_WHITE});
    out.push_back({"  end                        выйти в привилегированный режим", NC_WHITE});
    out.push_back({"  exit                       выйти на уровень выше", NC_WHITE});
}

void pushHelpIf(int dev, int pi, std::vector<NetLine>& out) {
    const Port& p = gPorts[pi];
    out.push_back({fmt("Режим интерфейса %s (config-if)#:", p.name.c_str()), NC_CYAN});
    if (devIsSwitch(dev)) {
        out.push_back({"  switchport mode access|trunk       режим порта", NC_WHITE});
        out.push_back({"  switchport access vlan <id>        VLAN для access-порта", NC_WHITE});
        out.push_back({"  switchport trunk native vlan <id>  native VLAN для trunk", NC_WHITE});
        out.push_back({"  switchport trunk allowed vlan <список|all|add ...|remove ...>", NC_WHITE});
    } else {
        out.push_back({"  ip address <ip> <маска>            статический адрес (маска: 24 или 255.255.255.0)", NC_WHITE});
        if (!devIsRouter(dev)) out.push_back({"  ip address dhcp                    получать адрес по DHCP", NC_WHITE});
        out.push_back({"  no ip address                      удалить адрес", NC_WHITE});
        if (p.parent >= 0) out.push_back({"  encapsulation dot1Q <id>           VLAN-тег подинтерфейса", NC_WHITE});
    }
    out.push_back({"  shutdown | no shutdown             выключить / включить порт", NC_WHITE});
    out.push_back({"  end | exit                         выйти из режима", NC_WHITE});
}

void pushHelpVlan(std::vector<NetLine>& out) {
    out.push_back({"Режим VLAN (config-vlan)#:", NC_CYAN});
    out.push_back({"  name <имя>                 имя VLAN", NC_WHITE});
    out.push_back({"  no name                    сбросить имя", NC_WHITE});
    out.push_back({"  end | exit                 выйти из режима", NC_WHITE});
}

// ─────────────────────────── вспомогательные команды ───────────────────────────
bool changeHostname(int dev, const std::string& n, std::vector<NetLine>& out) {
    if (n.size() > 24) { out.push_back({"Имя слишком длинное (максимум 24 символа).", NC_RED}); return false; }
    if (!validHostnameToken(n)) {
        out.push_back({"Имя может содержать только латинские буквы, цифры, '-' и '_'.", NC_RED});
        return false;
    }
    for (int d = 0; d < (int)gDevs.size(); d++)
        if (d != dev && strLower(gDevs[d].hostname) == strLower(n)) {
            out.push_back({fmt("Имя '%s' уже занято устройством %s.", n.c_str(), gDevs[d].label.c_str()), NC_RED});
            return false;
        }
    gDevs[dev].hostname = n;
    out.push_back({fmt("Имя устройства изменено на '%s'.", n.c_str()), NC_GREEN});
    return true;
}

void cmdIpconfig(int dev, std::vector<NetLine>& out) {
    const DeviceInfo& D = gDevs[dev];
    if (devIsSwitch(dev)) {
        out.push_back({fmt("%s (%s) — коммутатор L2. IP-адресация не используется.", D.label.c_str(), D.hostname.c_str()), NC_CYAN});
        out.push_back({"Он прозрачно передаёт кадры между портами с учётом VLAN. Смотри: ports, show vlan brief", NC_DIM});
        return;
    }
    out.push_back({fmt("Настройка IP для %s (%s):", D.label.c_str(), D.hostname.c_str()), NC_CYAN});
    out.push_back({"", NC_WHITE});
    for (int pi : D.ports) {
        const Port& p = gPorts[pi];
        const bool cab = portHasCable(pi);
        std::string link = portCableText(pi);
        if (p.dhcp) link += "   [авто DHCP]";
        out.push_back({fmt("  %s %s", padRight(p.name + ":", 10).c_str(), link.c_str()), cab ? NC_WHITE : NC_DIM});
        const std::string dns = D.dns ? ipStr(D.dns) : std::string("не задан");
        if (p.ip) {
            std::string gw = p.gw ? ipStr(p.gw) : std::string("не задан");
            if (cab) {
                out.push_back({fmt("             IP %s   шлюз %s   DNS %s   MAC %s   [%s]",
                                   ipStrCidr(p.ip, p.mask).c_str(), gw.c_str(), dns.c_str(), p.mac.c_str(),
                                   p.dhcp ? "авто DHCP" : "вручную"), NC_GREEN});
            } else {
                out.push_back({fmt("             IP настроен %s, но не активен — нет линка   шлюз %s   DNS %s   MAC %s",
                                   ipStrCidr(p.ip, p.mask).c_str(), gw.c_str(), dns.c_str(), p.mac.c_str()), NC_AMBER});
            }
        } else if (p.dhcp) {
            out.push_back({fmt("             IP не получен (ждём DHCP-сервер)   DNS %s   MAC %s", dns.c_str(), p.mac.c_str()), NC_AMBER});
        } else {
            out.push_back({fmt("             IP не назначен   DNS %s   MAC %s", dns.c_str(), p.mac.c_str()), NC_DIM});
        }
        out.push_back({"", NC_WHITE});
    }
    out.push_back({"Сокращения: ip set <if> <ip>/<prefix> · ip gw <if> <ip|none> · ip auto <if> · ip manual <if>", NC_DIM});
    out.push_back({"Cisco-режим: enable → configure terminal → interface <if> → ip address <ip> <маска>", NC_DIM});
}

void cmdPorts(int dev, std::vector<NetLine>& out) {
    const DeviceInfo& D = gDevs[dev];
    out.push_back({fmt("Порты %s:", D.label.c_str()), NC_CYAN});
    for (int pi : D.ports) {
        const Port& p = gPorts[pi];
        std::string extra;
        if (devIsSwitch(dev) && p.parent < 0) {
            if (p.trunk) {
                extra = fmt("  trunk native %d allowed %s", p.nativeVlan,
                            p.trunkAllowed.empty() ? "all" : vlanCompact(p.trunkAllowed).c_str());
            } else {
                extra = fmt("  access vlan %d", p.accessVlan);
            }
        }
        if (p.parent >= 0) extra += fmt("  dot1Q %d", p.dot1q);
        if (p.ip) extra += fmt("  IP %s", ipStrCidr(p.ip, p.mask).c_str());
        out.push_back({fmt("  %s %s%s", padRight(p.name, 10).c_str(), portCableText(pi).c_str(), extra.c_str()),
                       portHasCable(pi) ? NC_WHITE : NC_DIM});
    }
}

void cmdArp(int dev, std::vector<NetLine>& out) {
    if (devIsSwitch(dev)) {
        out.push_back({"Коммутатор не ведёт ARP-таблицу (он работает с MAC-адресами кадров и таблицей VLAN).", NC_AMBER});
        return;
    }
    out.push_back({fmt("ARP-таблица %s (%s):", gDevs[dev].label.c_str(), gDevs[dev].hostname.c_str()), NC_CYAN});
    bool any = false;
    for (int pi : gDevs[dev].ports) {
        const Port& ipIf = gPorts[pi];
        if (!ipIf.ip || !ipIf.mask || !portHasCable(pi)) continue;
        std::vector<int> reached;
        l2Reachable(pi, reached);
        for (int q : reached) {
            const Port& qp = gPorts[q];
            if (!qp.ip || !inSubnet(ipIf.ip, ipIf.mask, qp.ip)) continue;
            any = true;
            out.push_back({fmt("  %s  %s  %s · %s", padRight(ipStr(qp.ip), 16).c_str(), qp.mac.c_str(),
                               gDevs[qp.dev].label.c_str(), qp.name.c_str()), NC_WHITE});
        }
    }
    if (!any) out.push_back({"  (таблица пуста — в подключённых подсетях нет соседей)", NC_DIM});
}

void cmdDhcp(int dev, const std::vector<std::string>& tok, std::vector<NetLine>& out) {
    if (!devIsRouter(dev)) {
        out.push_back({"DHCP-сервер есть только на маршрутизаторе (R-1).", NC_AMBER});
        out.push_back({"На конечных устройствах: ip auto <if> — получить адрес, ip manual <if> — вручную.", NC_DIM});
        return;
    }
    std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "status";
    if (sub == "on" || sub == "enable") { setDhcpServer(dev, true, out); return; }
    if (sub == "off" || sub == "disable") { setDhcpServer(dev, false, out); return; }
    if (sub != "status" && sub != "show") {
        out.push_back({"Использование: dhcp [status | on | off]", NC_DIM});
        return;
    }
    if (!gDevs[dev].dhcpServer) {
        out.push_back({"DHCP-сервер выключен. Включить: dhcp on", NC_AMBER});
        return;
    }
    out.push_back({"DHCP-сервер включён. Пулы:", NC_GREEN});
    std::vector<std::string> lines = dhcpPoolLines(dev);
    if (lines.empty()) out.push_back({"  (нет LAN-интерфейсов с адресом)", NC_DIM});
    for (const std::string& l : lines) out.push_back({"  " + l, NC_WHITE});
    bool anyLease = false;
    for (int i = 0; i < (int)gPorts.size(); i++) {
        const Port& p = gPorts[i];
        if (!p.dhcp || p.leaseServer != dev || !p.leaseIp || p.leaseUntil <= gTime) continue;
        if (!anyLease) { out.push_back({"Аренды:", NC_CYAN}); anyLease = true; }
        out.push_back({fmt("  %s · %s  %s  %s  %s, осталось %d с",
                          gDevs[p.dev].label.c_str(), p.name.c_str(),
                          (p.ip ? ipStrCidr(p.ip,p.mask) : ipStr(p.leaseIp)).c_str(),
                          p.mac.c_str(), p.ip ? "активна" : "зарезервирована",
                          (int)std::max(0.0,p.leaseUntil-gTime)), NC_WHITE});
    }
        out.push_back({"  В глобальном режиме: ip dhcp pool <lan1|lan2|…> — настроить диапазон, шлюз, DNS, аренду и исключения пула.", NC_DIM});
    if (!anyLease) out.push_back({"Аренд пока нет.", NC_DIM});
    if (!gDevs[dev].leaseLog.empty()) {
        out.push_back({"Журнал DHCP-сервера (последние события):", NC_CYAN});
        const auto& lg = gDevs[dev].leaseLog;
        size_t from = lg.size() > 6 ? lg.size() - 6 : 0;
        for (size_t i = from; i < lg.size(); i++) out.push_back({"  " + lg[i], NC_DIM});
    }
}

void cmdIp(int dev, const std::vector<std::string>& tok, std::vector<NetLine>& out) {
    std::string sub = (tok.size() >= 2) ? strLower(tok[1]) : "";
    if (sub == "set" || sub == "addr" || sub == "add") {
        if (tok.size() < 4) {
            out.push_back({"Использование: ip set <интерфейс> <ip>/<prefix>   например: ip set eth0 192.168.10.50/24", NC_DIM});
            return;
        }
        if (devIsSwitch(dev)) { out.push_back({"Коммутатор L2 не имеет IP-интерфейсов.", NC_AMBER}); return; }
        int pi = findDevPortByName(dev, tok[2]);
        if (pi < 0) {
            std::string names;
            for (int p : gDevs[dev].ports) { if (!names.empty()) names += ", "; names += gPorts[p].name; }
            out.push_back({fmt("Нет интерфейса '%s'. Доступны: %s", tok[2].c_str(), names.c_str()), NC_RED});
            return;
        }
        applyIp(dev, pi, tok[3], out);
        return;
    }
    if (sub == "gw" || sub == "gateway") {
        if (tok.size() < 4) {
            out.push_back({"Использование: ip gw <интерфейс> <ip-шлюза|none>   например: ip gw eth0 192.168.10.1", NC_DIM});
            return;
        }
        if (devIsSwitch(dev)) { out.push_back({"Коммутатор L2 не имеет IP-интерфейсов.", NC_AMBER}); return; }
        int pi = findDevPortByName(dev, tok[2]);
        if (pi < 0) { out.push_back({fmt("Нет интерфейса '%s'.", tok[2].c_str()), NC_RED}); return; }
        applyGateway(dev, pi, tok[3], out);
        return;
    }
    if (sub == "auto" || sub == "dhcp") {
        if (tok.size() < 3) {
            out.push_back({"Использование: ip auto <интерфейс>   например: ip auto eth0", NC_DIM});
            return;
        }
        int pi = findDevPortByName(dev, tok[2]);
        if (pi < 0) { out.push_back({fmt("Нет интерфейса '%s'.", tok[2].c_str()), NC_RED}); return; }
        applyDhcp(dev, pi, true, out);
        return;
    }
    if (sub == "manual" || sub == "static") {
        if (tok.size() < 3) {
            out.push_back({"Использование: ip manual <интерфейс>   (оставляет текущий адрес статическим)", NC_DIM});
            return;
        }
        int pi = findDevPortByName(dev, tok[2]);
        if (pi < 0) { out.push_back({fmt("Нет интерфейса '%s'.", tok[2].c_str()), NC_RED}); return; }
        applyDhcp(dev, pi, false, out);
        return;
    }
    out.push_back({"Использование: ip set <if> <ip>/<prefix> | ip gw <if> <ip|none> | ip auto <if> | ip manual <if>", NC_DIM});
    out.push_back({"Cisco-стиль: configure terminal → interface <if> → ip address <ip> <маска>", NC_DIM});
}

void cmdPing(int dev, const std::string& arg, std::vector<NetLine>& out) {
    if (arg.empty()) {
        out.push_back({"Использование: ping <ip-адрес | имя устройства>", NC_DIM});
        return;
    }
    if (devIsSwitch(dev)) {
        out.push_back({"Коммутатор — устройство L2: у него нет IP-стека и он не умеет ping.", NC_AMBER});
        out.push_back({"Доступные команды: ports, show vlan brief, show interfaces, hostname, help.", NC_DIM});
        return;
    }
    uint32_t target = 0;
    if (!parseIpv4(arg, target)) {
        std::vector<NetLine> traceLines;
        if (!resolveName(dev, arg, target, &traceLines)) {
            out.insert(out.end(), traceLines.begin(), traceLines.end());
            return;
        }
        out.insert(out.end(), traceLines.begin(), traceLines.end());
    }
    RouteTrace tr = ipTrace(dev, target);
    if (!tr.ok) {
        Color mc = (tr.message.rfind("Ответ от", 0) == 0) ? NC_AMBER : NC_RED;
        out.push_back({tr.message, mc});
        if (!tr.hint.empty()) out.push_back({tr.hint, NC_DIM});
        return;
    }
    if (tr.local) {
        std::string pname = "?";
        for (int pi : gDevs[dev].ports) if (gPorts[pi].ip == target) { pname = gPorts[pi].name; break; }
        out.push_back({fmt("Обмен пакетами с %s (собственный адрес %s):", ipStr(target).c_str(), pname.c_str()), NC_WHITE});
        for (int i = 0; i < 4; i++)
            out.push_back({fmt("Ответ от %s: число байт=32 время<1 мс TTL=64", ipStr(target).c_str()), NC_GREEN});
        out.push_back({"", NC_WHITE});
        out.push_back({fmt("Статистика ping для %s:", ipStr(target).c_str()), NC_WHITE});
        out.push_back({"    Отправлено = 4, получено = 4, потеряно = 0 (0% потерь)", NC_DIM});
        out.push_back({fmt("Маршрут: localhost (%s)", gDevs[dev].label.c_str()), NC_CYAN});
        return;
    }
    out.push_back({fmt("Обмен пакетами с %s по 32 байта:", ipStr(target).c_str()), NC_WHITE});
    const char* times[4] = {"<1 мс", "1 мс", "2 мс", "1 мс"};
    for (int i = 0; i < 4; i++)
        out.push_back({fmt("Ответ от %s: число байт=32 время=%s TTL=%d", ipStr(target).c_str(), times[i], tr.ttl), NC_GREEN});
    out.push_back({"", NC_WHITE});
    out.push_back({fmt("Статистика ping для %s:", ipStr(target).c_str()), NC_WHITE});
    out.push_back({"    Отправлено = 4, получено = 4, потеряно = 0 (0% потерь)", NC_DIM});
    out.push_back({fmt("Маршрут: %s", devPathStr(tr.devs).c_str()), NC_CYAN});
    if (tr.internet) out.push_back({"Узел за пределами офиса — пакет ушёл провайдеру (ISP).", NC_DIM});
    portTrafficKick(tr.ports, 2.6);
}

void cmdNslookup(int dev, const std::string& arg, std::vector<NetLine>& out) {
    if (arg.empty()) { out.push_back({"Использование: nslookup <имя>", NC_DIM}); return; }
    if (devIsSwitch(dev)) { out.push_back({"Коммутатор не умеет работать с DNS.", NC_AMBER}); return; }
    uint32_t ip = 0;
    std::vector<NetLine> trace;
    bool ok = resolveName(dev, arg, ip, &trace);
    out.insert(out.end(), trace.begin(), trace.end());
    if (ok) {
        out.push_back({fmt("nslookup: %s → %s (DNS %s)", arg.c_str(), ipStr(ip).c_str(),
                           gDevs[dev].dns ? ipStr(gDevs[dev].dns).c_str() : "не настроен"), NC_GREEN});
    } else {
        out.push_back({fmt("nslookup: имя '%s' не разрешено.", arg.c_str()), NC_RED});
    }
}

// ─────────────────────────── show / running-config ───────────────────────────
void showRunningConfig(int dev, std::vector<NetLine>& out) {
    const DeviceInfo& D = gDevs[dev];
    out.push_back({"! running-config", NC_DIM});
    out.push_back({fmt("hostname %s", D.hostname.c_str()), NC_WHITE});
    if (devIsSwitch(dev)) {
        for (const Vlan& v : D.vlans) {
            out.push_back({fmt("vlan %d", v.id), NC_WHITE});
            out.push_back({fmt(" name %s", v.name.c_str()), NC_WHITE});
        }
    }
    for (int pi : D.ports) {
        const Port& p = gPorts[pi];
        out.push_back({"!", NC_DIM});
        out.push_back({fmt("interface %s", p.name.c_str()), NC_WHITE});
        if (p.parent >= 0) out.push_back({fmt(" encapsulation dot1Q %d", p.dot1q), NC_WHITE});
        if (p.dhcp) out.push_back({" ip address dhcp", NC_WHITE});
        else if (p.ip) out.push_back({fmt(" ip address %s %s", ipStr(p.ip).c_str(), ipStr(p.mask).c_str()), NC_WHITE});
        if (p.gw) out.push_back({fmt(" ip default-gateway %s", ipStr(p.gw).c_str()), NC_WHITE});
        if (devIsSwitch(dev) && p.parent < 0) {
            out.push_back({fmt(" switchport mode %s", p.trunk ? "trunk" : "access"), NC_WHITE});
            if (p.trunk) {
                out.push_back({fmt(" switchport trunk native vlan %d", p.nativeVlan), NC_WHITE});
                out.push_back({fmt(" switchport trunk allowed vlan %s", p.trunkAllowed.empty() ? "all" : vlanCompact(p.trunkAllowed).c_str()), NC_WHITE});
            } else {
                out.push_back({fmt(" switchport access vlan %d", p.accessVlan), NC_WHITE});
            }
        }
        if (!p.enabled) out.push_back({" shutdown", NC_WHITE});
    }
    out.push_back({"!", NC_DIM});
    for (const DhcpPool& pool : D.dhcpPools) {
        int pi = findDevPortByName(dev, pool.iface);
        if (pi < 0) continue;
        const Port& sp = gPorts[pi];
        out.push_back({fmt("ip dhcp pool %s", pool.iface.c_str()), NC_WHITE});
        if (sp.ip && sp.mask) {
            uint32_t first = 0, last = 0;
            if (dhcpRangeBounds(sp.ip,sp.mask,pool,first,last))
                out.push_back({" range " + ipStr(first) + " " + ipStr(last), NC_WHITE});
            else
                out.push_back({" ! range is invalid for interface subnet", NC_AMBER});
        }
        if (pool.gw) out.push_back({fmt(" default-router %s", ipStr(pool.gw).c_str()), NC_WHITE});
        if (pool.dns) out.push_back({fmt(" dns-server %s", ipStr(pool.dns).c_str()), NC_WHITE});
        if (pool.leaseMin != 1440) out.push_back({fmt(" lease %d", pool.leaseMin), NC_WHITE});
        if (sp.ip && sp.mask) {
            uint32_t net = sp.ip & sp.mask;
            for (int h : pool.excludedHosts)
                out.push_back({fmt(" excluded-address %s", ipStr(net | (uint32_t)h).c_str()), NC_WHITE});
        }
    }
    if (!D.dhcpPools.empty()) out.push_back({"!", NC_DIM});
    for (const StaticRoute& r : D.routes)
        out.push_back({fmt("ip route %s %s %s", ipStr(r.net).c_str(), ipStr(r.mask).c_str(), ipStr(r.nh).c_str()), NC_WHITE});
    if (D.dns) out.push_back({fmt("ip name-server %s", ipStr(D.dns).c_str()), NC_WHITE});
    if (!D.dnsLookup) out.push_back({"no ip domain-lookup", NC_WHITE});
    for (const DnsRecord& r : D.dnsRecords)
        out.push_back({fmt("ip host %s %s", r.name.c_str(), ipStr(r.ip).c_str()), NC_WHITE});
    if (D.dnsServer) out.push_back({"ip dns server", NC_WHITE});
    if (D.dhcpServer) out.push_back({"ip dhcp server", NC_WHITE});
    out.push_back({"!", NC_DIM});
    out.push_back({fmt("end  !  файл конфигурации: %s (write memory)", gConfigPath.c_str()), NC_DIM});
}

void cmdShow(int dev, const std::vector<std::string>& tok, std::vector<NetLine>& out) {
    std::string a = tok.size() >= 2 ? strLower(tok[1]) : "";
    std::string b = tok.size() >= 3 ? strLower(tok[2]) : "";
    std::string c = tok.size() >= 4 ? strLower(tok[3]) : "";

    if (a == "version") {
        out.push_back({fmt("%s (%s) · %s", gDevs[dev].label.c_str(), gDevs[dev].hostname.c_str(), devKindRu(gDevs[dev].kind)), NC_CYAN});
        out.push_back({fmt("Портов: %d, кабелей в офисе: %d", (int)gDevs[dev].ports.size(), cableCount()), NC_WHITE});
        out.push_back({"SYSADMIN-OS 0.4 · CLI в стиле Cisco IOS: enable → configure terminal", NC_DIM});
        if (gDevs[dev].dnsServer) out.push_back({"DNS-сервер: включён", NC_GREEN});
        if (gDevs[dev].dhcpServer) out.push_back({"DHCP-сервер: включён", NC_GREEN});
        return;
    }
    if (a == "running-config" || a == "run" || a == "config") { showRunningConfig(dev, out); return; }
    if (a == "startup-config" || a == "start") {
        if (configFileExists(gConfigPath)) out.push_back({fmt("Сохранённая конфигурация: %s (загружается при старте; обновить — write memory).", gConfigPath.c_str()), NC_GREEN});
        else out.push_back({fmt("Файл %s ещё не создан. Сохранить: write memory.", gConfigPath.c_str()), NC_AMBER});
        return;
    }
    if (a == "ports" || a == "port") { cmdPorts(dev, out); return; }
    if (a == "hostname") { out.push_back({fmt("hostname: %s", gDevs[dev].hostname.c_str()), NC_WHITE}); return; }
    if (a == "vlan" || (a == "vlans")) {
        if (!devIsSwitch(dev)) { out.push_back({"VLAN-таблица есть только на коммутаторе.", NC_AMBER}); return; }
        out.push_back({"VLAN  Имя                 Порты", NC_CYAN});
        for (const Vlan& v : gDevs[dev].vlans) {
            std::string ports;
            for (int pi : gDevs[dev].ports) {
                const Port& p = gPorts[pi];
                if (p.parent >= 0) continue;
                if (!p.trunk && p.accessVlan == v.id) { if (!ports.empty()) ports += ", "; ports += p.name; }
                else if (p.trunk && (p.nativeVlan == v.id || p.trunkAllowed.empty() || trunkAllowsVlan(p, v.id))) {
                    if (!ports.empty()) ports += ", "; ports += p.name + "(t)";
                }
            }
            out.push_back({fmt("%-5d %-19s %s", v.id, v.name.c_str(), ports.empty() ? "—" : ports.c_str()), NC_WHITE});
        }
        out.push_back({"Порты с (t) — trunk. Настройка: configure terminal → interface <if> → switchport ...", NC_DIM});
        return;
    }
    if (a == "interfaces" || a == "interface") {
        if (b == "trunk") {
            if (!devIsSwitch(dev)) { out.push_back({"trunk-порты есть только на коммутаторе.", NC_AMBER}); return; }
            out.push_back({"Порт   Режим   Native  Allowed VLANs", NC_CYAN});
            for (int pi : gDevs[dev].ports) {
                const Port& p = gPorts[pi];
                if (p.parent >= 0 || !p.trunk) continue;
                out.push_back({fmt("%-6s trunk   %-7d %s   %s", p.name.c_str(), p.nativeVlan,
                                   p.trunkAllowed.empty() ? "all" : vlanCompact(p.trunkAllowed).c_str(),
                                   portCableText(pi).c_str()), NC_WHITE});
            }
            return;
        }
        bool any = false;
        for (int pi : gDevs[dev].ports) {
            const Port& p = gPorts[pi];
            if (!b.empty() && p.name != b) continue;
            any = true;
            std::string state = !portAdminUp(pi) ? "administratively down" : (portHasCable(pi) ? "up" : "down");
            out.push_back({fmt("%s is %s, line protocol is %s", p.name.c_str(), state.c_str(), portHasCable(pi) ? "up" : "down"),
                           portHasCable(pi) ? NC_GREEN : NC_AMBER});
            out.push_back({fmt("  %s", portCableText(pi).c_str()), NC_WHITE});
            if (p.ip) out.push_back({fmt("  Internet address %s, gateway %s", ipStrCidr(p.ip, p.mask).c_str(), p.gw ? ipStr(p.gw).c_str() : "не задан"), NC_WHITE});
            if (devIsSwitch(dev) && p.parent < 0) {
                if (p.trunk) out.push_back({fmt("  switchport mode trunk, native vlan %d, allowed %s", p.nativeVlan, p.trunkAllowed.empty() ? "all" : vlanCompact(p.trunkAllowed).c_str()), NC_WHITE});
                else out.push_back({fmt("  switchport mode access, access vlan %d", p.accessVlan), NC_WHITE});
            }
            if (p.parent >= 0) out.push_back({fmt("  encapsulation dot1Q %d", p.dot1q), NC_WHITE});
            out.push_back({fmt("  MAC %s", p.mac.c_str()), NC_DIM});
        }
        if (!any) out.push_back({fmt("Интерфейс '%s' не найден.", b.c_str()), NC_RED});
        return;
    }
    if (a == "ip" || a == "ipv4") {
        if (b == "route" || b == "routes") {
            if (devIsSwitch(dev)) { out.push_back({"У коммутатора L2 нет таблицы маршрутов.", NC_AMBER}); return; }
            out.push_back({fmt("Таблица маршрутов %s (%s):", gDevs[dev].label.c_str(), gDevs[dev].hostname.c_str()), NC_CYAN});
            bool any = false;
            for (int pi : gDevs[dev].ports) {
                const Port& p = gPorts[pi];
                if (!p.ip || !p.mask) continue;
                any = true;
                out.push_back({fmt("C  %s is directly connected, %s%s", ipStrCidr(p.ip & p.mask, p.mask).c_str(), p.name.c_str(),
                                   p.gw ? fmt("  (шлюз по умолчанию %s)", ipStr(p.gw).c_str()).c_str() : ""), NC_GREEN});
            }
            for (const StaticRoute& r : gDevs[dev].routes) {
                any = true;
                out.push_back({fmt("S  %s/%d via %s%s", ipStr(r.net).c_str(), ipPrefix(r.mask), ipStr(r.nh).c_str(),
                                   r.mask == 0 ? "  (маршрут по умолчанию)" : ""), NC_WHITE});
            }
            if (!any) out.push_back({"таблица маршрутов пуста", NC_DIM});
            out.push_back({"S — статический маршрут (ip route), C — непосредственно подключённая сеть.", NC_DIM});
            return;
        }
        if (b == "interface" || b == "int") {
            std::string shortarg = strLower(c);
            if (shortarg == "brief") {
                out.push_back({"Interface  IP-адрес              Статус  Протокол  Метод   Шлюз", NC_CYAN});
                for (int pi : gDevs[dev].ports) {
                    const Port& p = gPorts[pi];
                    std::string ip = p.ip ? ipStrCidr(p.ip, p.mask) : (p.dhcp ? "DHCP" : "unassigned");
                    std::string st = !portAdminUp(pi) ? "admin-down" : "up";
                    std::string pr = portHasCable(pi) ? "up" : "down";
                    std::string m = p.dhcp ? "DHCP" : (p.ip ? "manual" : "unset");
                    out.push_back({fmt("%s %-21s %-7s %-9s %-7s %s", padRight(p.name, 10).c_str(), padRight(ip, 21).c_str(),
                                       st.c_str(), pr.c_str(), m.c_str(), p.gw ? ipStr(p.gw).c_str() : "—"),
                                   portHasCable(pi) ? NC_WHITE : NC_DIM});
                }
                return;
            }
            // show ip interface <name>
            std::vector<std::string> sub = {"show", "interfaces", c};
            cmdShow(dev, sub, out);
            return;
        }
        if (b == "arp") { cmdArp(dev, out); return; }
        if (b == "dhcp") { cmdDhcp(dev, {"dhcp", "status"}, out); return; }
        if (b == "dns") {
            const DeviceInfo& D = gDevs[dev];
            out.push_back({fmt("DNS на %s (%s):", D.label.c_str(), D.hostname.c_str()), NC_CYAN});
            out.push_back({fmt("  DNS-сервер на устройстве: %s", D.dnsServer ? "включён" : "выключен"), D.dnsServer ? NC_GREEN : NC_DIM});
            out.push_back({fmt("  Свой DNS-сервер (ip name-server): %s", D.dns ? ipStr(D.dns).c_str() : "не задан"), D.dns ? NC_WHITE : NC_DIM});
            out.push_back({fmt("  Разрешение имён (ip domain-lookup): %s", D.dnsLookup ? "включено" : "выключено"), D.dnsLookup ? NC_WHITE : NC_AMBER});
            if (!D.dnsRecords.empty()) {
                out.push_back({"  Локальные записи (ip host):", NC_CYAN});
                for (const DnsRecord& r : D.dnsRecords)
                    out.push_back({fmt("    %s → %s", r.name.c_str(), ipStr(r.ip).c_str()), NC_WHITE});
            }
            if (D.dnsServer) {
                out.push_back({"  Отвечает на имена устройств офиса по их hostname.", NC_DIM});
            }
            return;
        }
        if (b == "config" || b == "ifconfig") { cmdIpconfig(dev, out); return; }
        out.push_back({"Использование: show ip route | show ip interface brief | show ip arp | show ip dhcp | show ip dns", NC_DIM});
        return;
    }
    if (a == "arp") { cmdArp(dev, out); return; }
    if (a == "dhcp") { cmdDhcp(dev, tok, out); return; }
    if (a == "dns") { std::vector<std::string> sub = {"show", "ip", "dns"}; cmdShow(dev, sub, out); return; }
    if (a == "run" || a == "config" || a == "start") { std::vector<std::string> sub = {"show", a}; cmdShow(dev, sub, out); return; }
    out.push_back({"Использование: show running-config | show ip route | show ip interface brief | show vlan brief | show interfaces | show ip arp | show ip dns | show version", NC_DIM});
}

// ─────────────────────────── привилегированный режим ───────────────────────────
void execPriv(int dev, const std::vector<std::string>& tok, const std::string& raw,
              std::vector<NetLine>& out, bool& wantClear, bool& wantClose) {
    std::string cmd = strLower(tok[0]);

    if (cmd == "help" || cmd == "?") { pushHelpPriv(dev, out); return; }
    if (cmd == "clear" || cmd == "cls") { wantClear = true; return; }
    if (cmd == "exit" || cmd == "quit" || cmd == "logout") { wantClose = true; return; }
    if (cmd == "disable") {
        sess(dev).mode = CLI_USER;
        out.push_back({"Возврат в пользовательский режим (enable — снова войти).", NC_DIM});
        return;
    }
    if (cmd == "enable" || cmd == "en") { out.push_back({"Уже в привилегированном режиме.", NC_DIM}); return; }

    if (cmd == "configure" || cmd == "conf" || cmd == "config") {
        std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "terminal";
        if (sub != "terminal" && sub != "t") {
            out.push_back({"Использование: configure terminal (сокращённо conf t)", NC_DIM});
            return;
        }
        CliSession& ss = sess(dev);
        ss.mode = CLI_CONFIG; ss.ifPort = -1; ss.vlanId = 0;
        out.push_back({"Вход в режим конфигурации. Изменения применяются сразу; end — в привилегированный режим, exit — уровнем выше.", NC_CYAN});
        out.push_back({"Подсказка: help — команды; сохранить: write memory.", NC_DIM});
        return;
    }
    if (cmd == "write" || cmd == "wr") {
        std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "memory";
        if (sub == "terminal" || sub == "term") { showRunningConfig(dev, out); return; }
        std::string err;
        if (configSave(gConfigPath, &err)) {
            out.push_back({fmt("Сохранено: %s (%d устройств, %d кабелей).", gConfigPath.c_str(), (int)gDevs.size(), cableCount()), NC_GREEN});
        } else {
            out.push_back({fmt("Не удалось сохранить %s: %s", gConfigPath.c_str(), err.c_str()), NC_RED});
        }
        return;
    }
    if (cmd == "copy") {
        std::string a = tok.size() >= 2 ? strLower(tok[1]) : "";
        std::string b = tok.size() >= 3 ? strLower(tok[2]) : "";
        if ((a == "running-config" || a == "run") && (b == "startup-config" || b == "start")) {
            std::string err;
            if (configSave(gConfigPath, &err)) out.push_back({fmt("Сохранено: %s (%d устройств, %d кабелей).", gConfigPath.c_str(), (int)gDevs.size(), cableCount()), NC_GREEN});
            else out.push_back({fmt("Не удалось сохранить %s: %s", gConfigPath.c_str(), err.c_str()), NC_RED});
            return;
        }
        out.push_back({"Использование: copy running-config startup-config (или write memory)", NC_DIM});
        return;
    }
    if (cmd == "show" || cmd == "sh") { cmdShow(dev, tok, out); return; }
    if (cmd == "ipconfig" || cmd == "ifconfig") { cmdIpconfig(dev, out); return; }
    if (cmd == "ip") { cmdIp(dev, tok, out); return; }
    if (cmd == "dhcp") { cmdDhcp(dev, tok, out); return; }
    if (cmd == "arp") { cmdArp(dev, out); return; }
    if (cmd == "ports" || cmd == "port") { cmdPorts(dev, out); return; }
    if (cmd == "hostname") {
        if (tok.size() < 2) { out.push_back({fmt("hostname: %s", gDevs[dev].hostname.c_str()), NC_WHITE}); return; }
        changeHostname(dev, tok[1], out);
        return;
    }
    if (cmd == "ping") {
        std::string arg = tok.size() >= 2 ? tok[1] : "";
        if (tok.size() > 2) arg = tok.back();
        cmdPing(dev, arg, out);
        return;
    }
    if (cmd == "nslookup" || cmd == "dns") {
        cmdNslookup(dev, tok.size() >= 2 ? tok[1] : "", out);
        return;
    }
    if (cmd == "traceroute" || cmd == "tracert") {
        if (tok.size() < 2 || devIsSwitch(dev)) { out.push_back({"Использование: traceroute <ip|имя>", NC_DIM}); return; }
        uint32_t target = 0;
        std::vector<NetLine> traceLines;
        if (!parseIpv4(tok[1], target) && !resolveName(dev, tok[1], target, &traceLines)) {
            out.insert(out.end(), traceLines.begin(), traceLines.end());
            return;
        }
        out.insert(out.end(), traceLines.begin(), traceLines.end());
        RouteTrace tr = ipTrace(dev, target);
        if (!tr.ok) { out.push_back({tr.message, NC_RED}); if (!tr.hint.empty()) out.push_back({tr.hint, NC_DIM}); return; }
        out.push_back({fmt("traceroute до %s (TTL=%d):", ipStr(target).c_str(), tr.ttl), NC_CYAN});
        out.push_back({fmt("  %s", devPathStr(tr.devs).c_str()), NC_GREEN});
        portTrafficKick(tr.ports, 2.6);
        return;
    }
    out.push_back({fmt("Неизвестная команда: %s. Введи 'help' для списка команд.", tok[0].c_str()), NC_RED});
}

// ─────────────────────────── режим DHCP-пула (dhcp-config)# ───────────────────────────
int poolIfacePort(int dev, const CliSession& ss) {
    if (ss.dhcpPort < 0 || ss.dhcpPort >= (int)gPorts.size()) return -1;
    if (gPorts[ss.dhcpPort].dev != dev) return -1;
    return ss.dhcpPort;
}

bool poolParseHost(int pi, const std::string& tok, int& host, std::string& err) {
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

void execDhcpPool(int dev, const std::vector<std::string>& tok,
                  std::vector<NetLine>& out, bool& wantClear, bool& wantClose) {
    CliSession& ss = sess(dev);
    const int pi = poolIfacePort(dev, ss);
    if (pi < 0) { ss.mode = CLI_CONFIG; return; }
    std::string cmd = strLower(tok[0]);

    if (cmd == "help" || cmd == "?") {
        const Port& sp = gPorts[pi];
        out.push_back({fmt("Настройка DHCP-пула для %s (dhcp-config)#:", sp.name.c_str()), NC_CYAN});
        out.push_back({"  range <начало> <конец>            диапазон адресов: номера хостов (150 180) или IP", NC_WHITE});
        out.push_back({"  default-router <ip|none>          шлюз по умолчанию для клиентов (по умолчанию — адрес интерфейса)", NC_WHITE});
        out.push_back({"  dns-server <ip|none>              DNS-сервер для клиентов (по умолчанию — адрес интерфейса)", NC_WHITE});
        out.push_back({"  lease <минуты>                    время аренды в минутах (по умолчанию 1440)", NC_WHITE});
        out.push_back({"  excluded-address <a> [<b>]        исключить адрес или диапазон из раздачи", NC_WHITE});
        out.push_back({"  no excluded-address [<a> [<b>]]   вернуть адреса в пул", NC_WHITE});
        out.push_back({"  exit                              выйти в глобальный режим (end — в привилегированный)", NC_WHITE});
        return;
    }
    if (cmd == "end") { ss.mode = CLI_PRIV; ss.dhcpPort = -1; return; }
    if (cmd == "exit") { ss.mode = CLI_CONFIG; ss.dhcpPort = -1; return; }
    if (cmd == "clear" || cmd == "cls") { wantClear = true; return; }
    if (cmd == "do") {
        if (tok.size() < 2) { out.push_back({"Использование: do <команда>", NC_DIM}); return; }
        std::vector<std::string> sub(tok.begin() + 1, tok.end());
        execPriv(dev, sub, sub[0], out, wantClear, wantClose);
        return;
    }
    const Port& sp = gPorts[pi];
    DhcpPool& pool = dhcpPoolFor(dev, pi);

    auto changed = [&](const std::string& msg) {
        out.push_back({msg, NC_GREEN});
        out.push_back({"  " + dhcpPoolSummary(pool, dev, pi), NC_DIM});
        dhcpRefreshAll();
    };

    if (cmd == "range") {
        if (tok.size() < 3) { out.push_back({"Использование: range <начало> <конец>   например: range 150 180", NC_DIM}); return; }
        int a = 0, b = 0; std::string err;
        if (!poolParseHost(pi, tok[1], a, err) || !poolParseHost(pi, tok[2], b, err)) { out.push_back({err, NC_RED}); return; }
        if (a > b) { out.push_back({"Начало диапазона больше конца.", NC_RED}); return; }
        pool.startHost = a; pool.endHost = b;
        changed(fmt("Пул %s: диапазон %s–%s.", sp.name.c_str(), std::to_string(a).c_str(), std::to_string(b).c_str()));
        return;
    }
    if (cmd == "default-router" || (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "default-router")) {
        bool neg = (cmd == "no");
        if (neg) {
            pool.gw = 0;
            changed(fmt("Пул %s: шлюз по умолчанию — адрес интерфейса (%s).", sp.name.c_str(), ipStr(sp.ip).c_str()));
            return;
        }
        if (tok.size() < 2) { out.push_back({"Использование: default-router <ip|none>", NC_DIM}); return; }
        if (strLower(tok[1]) == "none") { pool.gw = 0; changed("Шлюз по умолчанию сброшен на адрес интерфейса."); return; }
        uint32_t gw = 0;
        if (!parseIpv4(tok[1], gw) || gw == 0) { out.push_back({fmt("Неверный IP шлюза '%s'.", tok[1].c_str()), NC_RED}); return; }
        if (!sp.ip || !sp.mask || !inSubnet(sp.ip, sp.mask, gw) || !isUsableHost(gw,sp.mask)) {
            out.push_back({fmt("Шлюз %s вне подсети интерфейса %s.", ipStr(gw).c_str(), sp.name.c_str()), NC_RED});
            return;
        }
        pool.gw = gw;
        changed(fmt("Пул %s: шлюз по умолчанию для клиентов %s.", sp.name.c_str(), ipStr(gw).c_str()));
        return;
    }
    if (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "dns-server") {
        pool.dns = 0;
        changed(fmt("Пул %s: DNS для клиентов — адрес интерфейса.", sp.name.c_str()));
        return;
    }
    if (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "lease") {
        pool.leaseMin = 1440;
        changed(fmt("Пул %s: время аренды по умолчанию — 1440 мин.", sp.name.c_str()));
        return;
    }
    if (cmd == "dns-server") {
        if (tok.size() < 2) { out.push_back({"Использование: dns-server <ip|none>", NC_DIM}); return; }
        if (strLower(tok[1]) == "none") { pool.dns = 0; changed("DNS для клиентов — адрес интерфейса."); return; }
        uint32_t d = 0;
        if (!parseIpv4(tok[1], d) || (d >> 24) == 0 || (d >> 24) == 127 || (d >> 24) >= 224) { out.push_back({fmt("Неверный IP DNS-сервера '%s'.", tok[1].c_str()), NC_RED}); return; }
        pool.dns = d;
        changed(fmt("Пул %s: DNS-сервер для клиентов %s.", sp.name.c_str(), ipStr(d).c_str()));
        return;
    }
    if (cmd == "lease") {
        if (tok.size() < 2) { out.push_back({"Использование: lease <минуты>   например: lease 720", NC_DIM}); return; }
        if (tok[1].size() > 6) { out.push_back({"Срок аренды слишком велик.", NC_RED}); return; }
        for (char c : tok[1]) if (!isdigit((unsigned char)c)) { out.push_back({"Время аренды задаётся целым числом минут.", NC_RED}); return; }
        int m = atoi(tok[1].c_str());
        if (m < 1 || m > 525600) { out.push_back({"Аренда: от 1 до 525600 минут (1 год).", NC_RED}); return; }
        pool.leaseMin = m;
        changed(fmt("Пул %s: время аренды %d мин.", sp.name.c_str(), m));
        return;
    }
    if (cmd == "excluded-address" || (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "excluded-address")) {
        bool neg = (cmd == "no");
        size_t base = neg ? 2 : 1;
        if (tok.size() <= base) {
            if (!neg) { out.push_back({"Использование: excluded-address <ip|номер> [<конец диапазона>]", NC_DIM}); return; }
            pool.excludedHosts.clear();
            changed(fmt("Пул %s: список исключений очищен.", sp.name.c_str()));
            return;
        }
        int a = 0, b = 0; std::string err;
        if (!poolParseHost(pi, tok[base], a, err)) { out.push_back({err, NC_RED}); return; }
        b = a;
        if (tok.size() > base + 1 && !poolParseHost(pi, tok[base + 1], b, err)) { out.push_back({err, NC_RED}); return; }
        if (a > b) std::swap(a, b);
        if (neg) {
            pool.excludedHosts.erase(std::remove_if(pool.excludedHosts.begin(), pool.excludedHosts.end(),
                                                    [&](int h) { return h >= a && h <= b; }), pool.excludedHosts.end());
            changed(fmt("Пул %s: исключения %d–%d убраны.", sp.name.c_str(), a, b));
        } else {
            for (int h = a; h <= b; h++)
                if (std::find(pool.excludedHosts.begin(), pool.excludedHosts.end(), h) == pool.excludedHosts.end())
                    pool.excludedHosts.push_back(h);
            std::sort(pool.excludedHosts.begin(), pool.excludedHosts.end());
            changed(fmt("Пул %s: исключены адреса .%d–.%d.", sp.name.c_str(), a, b));
        }
        return;
    }
    if (cmd == "no") { out.push_back({"Использование: no default-router | no dns-server | no lease | no excluded-address", NC_DIM}); return; }
    out.push_back({fmt("Неизвестная команда: %s. Введи 'help' для команд DHCP-пула.", tok[0].c_str()), NC_RED});
}

// ─────────────────────────── глобальный режим конфигурации ───────────────────────────
void execConfig(int dev, const std::vector<std::string>& tok, const std::string& raw,
                std::vector<NetLine>& out, bool& wantClear, bool& wantClose) {
    std::string cmd = strLower(tok[0]);

    if (cmd == "help" || cmd == "?") { pushHelpConfig(dev, out); return; }
    if (cmd == "end") { sess(dev).mode = CLI_PRIV; return; }
    if (cmd == "exit") { sess(dev).mode = CLI_PRIV; return; }
    if (cmd == "clear" || cmd == "cls") { wantClear = true; return; }
    if (cmd == "do") {
        if (tok.size() < 2) { out.push_back({"Использование: do <команда>   например: do show ip route", NC_DIM}); return; }
        std::vector<std::string> sub(tok.begin() + 1, tok.end());
        execPriv(dev, sub, sub[0], out, wantClear, wantClose);
        return;
    }
    if (cmd == "hostname") {
        if (tok.size() < 2) { out.push_back({fmt("hostname: %s", gDevs[dev].hostname.c_str()), NC_WHITE}); return; }
        changeHostname(dev, tok[1], out);
        return;
    }
    if (cmd == "interface" || cmd == "int") {
        if (tok.size() < 2) { out.push_back({"Использование: interface <имя>   например: interface eth0, interface lan1.10", NC_DIM}); return; }
        std::string name = tok[1];
        int pi = findDevPortByName(dev, name);
        if (pi < 0 && devIsRouter(dev)) {
            size_t dot = name.find('.');
            if (dot != std::string::npos) {
                std::string pn = name.substr(0, dot), sn = name.substr(dot + 1);
                bool digits = !sn.empty();
                for (char c : sn) if (!isdigit((unsigned char)c)) digits = false;
                int tag = digits ? atoi(sn.c_str()) : -1;
                int parent = findDevPortByName(dev, pn);
                if (parent >= 0 && gPorts[parent].parent < 0 && tag >= 1 && tag <= 4094) {
                    std::string full = fmt("%s.%d", gPorts[parent].name.c_str(), tag);
                    pi = addSubif(dev, parent, full, tag);
                    if (pi >= 0) out.push_back({fmt("Создан подинтерфейс %s (dot1Q %d).", full.c_str(), tag), NC_CYAN});
                }
            }
        }
        if (pi < 0) {
            std::string names;
            for (int p : gDevs[dev].ports) { if (!names.empty()) names += ", "; names += gPorts[p].name; }
            out.push_back({fmt("Нет интерфейса '%s'. Доступны: %s", name.c_str(), names.c_str()), NC_RED});
            if (devIsRouter(dev)) out.push_back({"Подинтерфейс создаётся именем interface <порт>.<vlan>, например interface lan1.10", NC_DIM});
            return;
        }
        CliSession& ss = sess(dev);
        ss.mode = CLI_CONFIG_IF; ss.ifPort = pi;
        out.push_back({fmt("Интерфейс %s. Команды: ip address, shutdown/no shutdown%s%s", gPorts[pi].name.c_str(),
                           gPorts[pi].parent >= 0 ? ", encapsulation dot1Q" : "",
                           devIsSwitch(dev) ? ", switchport ..." : ""), NC_DIM});
        return;
    }
    if (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "interface") {
        if (tok.size() < 3) { out.push_back({"Использование: no interface <подинтерфейс>", NC_DIM}); return; }
        int pi = findDevPortByName(dev, tok[2]);
        if (pi < 0 || gPorts[pi].parent < 0) { out.push_back({fmt("Подинтерфейс '%s' не найден (физические порты не удаляются).", tok[2].c_str()), NC_RED}); return; }
        std::string nm = gPorts[pi].name;
        removeSubif(dev, pi);
        out.push_back({fmt("Подинтерфейс %s удалён.", nm.c_str()), NC_GREEN});
        return;
    }
    if (cmd == "vlan" && devIsSwitch(dev)) {
        if (tok.size() < 2) { out.push_back({"Использование: vlan <1-4094>", NC_DIM}); return; }
        int id = atoi(tok[1].c_str());
        bool digits = !tok[1].empty();
        if (tok[1].size() > 6) { out.push_back({"Срок аренды слишком велик.", NC_RED}); return; }
        for (char c : tok[1]) if (!isdigit((unsigned char)c)) digits = false;
        if (!digits || id < 1 || id > 4094) { out.push_back({"VLAN вне диапазона 1–4094.", NC_RED}); return; }
        bool created = false;
        for (const Vlan& v : gDevs[dev].vlans) if (v.id == id) created = true;
        vlanEnsure(dev, id);
        CliSession& ss = sess(dev);
        ss.mode = CLI_CONFIG_VLAN; ss.vlanId = id;
        out.push_back({fmt("VLAN %d (%s) — %s. Команда: name <имя>", id, vlanName(dev, id), created ? "выбран" : "создан"), NC_CYAN});
        return;
    }
    if (cmd == "no" && tok.size() >= 3 && strLower(tok[1]) == "vlan" && devIsSwitch(dev)) {
        int id = atoi(tok[2].c_str());
        if (id == 1) { out.push_back({"VLAN 1 (default) удалить нельзя.", NC_AMBER}); return; }
        bool used = false;
        for (int pi : gDevs[dev].ports) {
            const Port& p = gPorts[pi];
            if (p.parent >= 0) continue;
            if ((!p.trunk && p.accessVlan == id) || (p.trunk && (p.nativeVlan == id || std::find(p.trunkAllowed.begin(), p.trunkAllowed.end(), id) != p.trunkAllowed.end()))) used = true;
        }
        if (used) { out.push_back({fmt("VLAN %d используется портами — сначала убери его с портов.", id), NC_RED}); return; }
        auto& v = gDevs[dev].vlans;
        size_t before = v.size();
        v.erase(std::remove_if(v.begin(), v.end(), [&](const Vlan& x) { return x.id == id; }), v.end());
        if (v.size() == before) out.push_back({fmt("VLAN %d не найден.", id), NC_AMBER});
        else out.push_back({fmt("VLAN %d удалён.", id), NC_GREEN});
        return;
    }
    if (cmd == "ip") {
        std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "";
        if (sub == "dhcp" && tok.size() >= 4 && strLower(tok[2]) == "pool") {
            if (!devIsRouter(dev)) { out.push_back({"DHCP-сервер можно настроить только на маршрутизаторе (R-1).", NC_AMBER}); return; }
            int pi = findDevPortByName(dev, tok[3]);
            if (pi < 0) {
                std::string names;
                for (int p : gDevs[dev].ports) { if (!names.empty()) names += ", "; names += gPorts[p].name; }
                out.push_back({fmt("Нет интерфейса '%s'. Доступны: %s", tok[3].c_str(), names.c_str()), NC_RED});
                return;
            }
            const Port& sp = gPorts[pi];
            if (sp.parent >= 0 || sp.gw || sp.dhcp) {
                out.push_back({"DHCP-пул настраивается для LAN-интерфейса без шлюза по умолчанию (lan1, lan2, lan3 или подинтерфейс).", NC_AMBER});
                return;
            }
            if (!sp.ip || !sp.mask) {
                out.push_back({fmt("Сначала назначь адрес интерфейсу %s: interface %s → ip address <ip> <маска>.", sp.name.c_str(), sp.name.c_str()), NC_RED});
                return;
            }
            CliSession& ss = sess(dev);
            ss.mode = CLI_CONFIG_DHCP; ss.dhcpPort = pi;
            DhcpPool& pool = dhcpPoolFor(dev, pi);
            out.push_back({fmt("Пул DHCP для интерфейса %s (dhcp-config)#.", sp.name.c_str()), NC_CYAN});
            out.push_back({"  " + dhcpPoolSummary(pool, dev, pi), NC_WHITE});
            out.push_back({"Команды: range <a> <b> · default-router <ip> · dns-server <ip> · lease <мин> · excluded-address <ip> · exit · help", NC_DIM});
            return;
        }
        if (sub == "route" || sub == "routes") {
            if (!devIsRouter(dev)) { out.push_back({"Статические маршруты настраиваются на маршрутизаторе (R-1).", NC_AMBER}); return; }
            if (tok.size() < 5) { out.push_back({"Использование: ip route <сеть> <маска> <шлюз>   например: ip route 0.0.0.0 0.0.0.0 10.0.0.1", NC_DIM}); return; }
            uint32_t net = 0, mask = 0, nh = 0;
            if (!parseIpv4(tok[2], net)) { out.push_back({fmt("Неверный адрес сети '%s'.", tok[2].c_str()), NC_RED}); return; }
            if (!parseRouteMask(tok[3], mask)) { out.push_back({fmt("Неверная маска '%s'. Нужно 0..32 или 255.255.255.0.", tok[3].c_str()), NC_RED}); return; }
            if (!parseIpv4(tok[4], nh) || nh == 0) { out.push_back({fmt("Неверный адрес шлюза '%s'.", tok[4].c_str()), NC_RED}); return; }
            if ((net & mask) != net) {
                out.push_back({fmt("Адрес %s не является адресом сети для /%d. Укажи адрес сети, например %s.", ipStr(net).c_str(), ipPrefix(mask), ipStr(net & mask).c_str()), NC_RED});
                return;
            }
            if (mask != 0 && inSubnet(nh, mask, net)) {
                out.push_back({"Шлюз находится в той же подсети, что и маршрут — маршрут не нужен (connected).", NC_AMBER});
                return;
            }
            bool updated = false;
            for (StaticRoute& r : gDevs[dev].routes)
                if (r.net == net && r.mask == mask) { r.nh = nh; updated = true; break; }
            if (!updated) gDevs[dev].routes.push_back({net, mask, nh});
            out.push_back({fmt("%s: маршрут %s/%d через %s %s.", gDevs[dev].label.c_str(), ipStr(net).c_str(), ipPrefix(mask), ipStr(nh).c_str(), updated ? "обновлён" : "добавлен"), NC_GREEN});
            return;
        }
        if (sub == "name-server" || sub == "nameserver") {
            if (devIsSwitch(dev)) { out.push_back({"Коммутатор не пользуется DNS.", NC_AMBER}); return; }
            if (tok.size() < 3) { out.push_back({"Использование: ip name-server <ip>", NC_DIM}); return; }
            uint32_t ip = 0;
            if (!parseIpv4(tok[2], ip) || ip == 0) { out.push_back({fmt("Неверный IP DNS-сервера '%s'.", tok[2].c_str()), NC_RED}); return; }
            gDevs[dev].dns = ip;
            out.push_back({fmt("DNS-сервер для %s: %s.", gDevs[dev].label.c_str(), ipStr(ip).c_str()), NC_GREEN});
            return;
        }
        if (sub == "domain-lookup") {
            gDevs[dev].dnsLookup = true;
            out.push_back({"Разрешение имён через DNS включено (ip domain-lookup).", NC_GREEN});
            return;
        }
        if (sub == "host") {
            if (tok.size() < 4) { out.push_back({"Использование: ip host <имя> <ip>", NC_DIM}); return; }
            std::string name = tok[2];
            uint32_t ip = 0;
            if (!parseIpv4(tok[3], ip) || ip == 0) { out.push_back({fmt("Неверный IP в записи '%s'.", tok[3].c_str()), NC_RED}); return; }
            bool updated = false;
            for (DnsRecord& r : gDevs[dev].dnsRecords)
                if (strLower(r.name) == strLower(name)) { r.name = name; r.ip = ip; updated = true; break; }
            if (!updated) gDevs[dev].dnsRecords.push_back({name, ip});
            out.push_back({fmt("DNS-запись на %s: %s → %s (%s).", gDevs[dev].label.c_str(), name.c_str(), ipStr(ip).c_str(), updated ? "обновлена" : "добавлена"), NC_GREEN});
            if (!gDevs[dev].dnsServer) out.push_back({"Устройство не отвечает на DNS-запросы. Включи: ip dns server", NC_DIM});
            return;
        }
        if (sub == "dns") {
            std::string what = tok.size() >= 3 ? strLower(tok[2]) : "";
            if (what != "server") { out.push_back({"Использование: ip dns server   (включить DNS-сервер на устройстве)", NC_DIM}); return; }
            if (devIsSwitch(dev)) { out.push_back({"Коммутатор не может быть DNS-сервером.", NC_AMBER}); return; }
            if (!devIsRouter(dev) && gDevs[dev].kind != "server") { out.push_back({"DNS-сервер можно включить на маршрутизаторе или сервере.", NC_AMBER}); return; }
            gDevs[dev].dnsServer = true;
            out.push_back({fmt("DNS-сервер на %s включён.", gDevs[dev].label.c_str()), NC_GREEN});
            return;
        }
        out.push_back({"Использование: ip route ... | ip name-server <ip> | ip host <имя> <ip> | ip dns server | ip domain-lookup", NC_DIM});
        return;
    }
    if (cmd == "no") {
        std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "";
        if (sub == "ip" && tok.size() >= 3) {
            std::string what = strLower(tok[2]);
            if (what == "dhcp" && tok.size() >= 5 && strLower(tok[3]) == "pool") {
                if (!devIsRouter(dev)) { out.push_back({"DHCP-сервер есть только на маршрутизаторе.", NC_AMBER}); return; }
                int pi = findDevPortByName(dev, tok[4]);
                if (pi < 0) { out.push_back({fmt("Нет интерфейса '%s'.", tok[4].c_str()), NC_RED}); return; }
                if (!dhcpFindPool(dev, pi)) { out.push_back({fmt("Пул для %s не настроен — используется пул по умолчанию (.100–.199).", gPorts[pi].name.c_str()), NC_AMBER}); return; }
                dhcpResetPool(dev, pi);
                dhcpRefreshAll();
                out.push_back({fmt("Пул %s сброшен к умолчанию (.100–.199, шлюз и DNS — адрес интерфейса, аренда 1440 мин).", gPorts[pi].name.c_str()), NC_GREEN});
                return;
            }
            if (what == "route" && devIsRouter(dev)) {
                if (tok.size() < 5) { out.push_back({"Использование: no ip route <сеть> <маска> [шлюз]", NC_DIM}); return; }
                uint32_t net = 0, mask = 0, nh = 0;
                if (!parseIpv4(tok[3], net) || !parseRouteMask(tok[4], mask)) { out.push_back({"Неверный адрес сети или маска.", NC_RED}); return; }
                bool hasNh = tok.size() >= 6 && parseIpv4(tok[5], nh);
                auto& rs = gDevs[dev].routes;
                size_t before = rs.size();
                rs.erase(std::remove_if(rs.begin(), rs.end(), [&](const StaticRoute& r) {
                    return r.net == net && r.mask == mask && (!hasNh || r.nh == nh);
                }), rs.end());
                if (rs.size() == before) out.push_back({"Маршрут не найден.", NC_AMBER});
                else out.push_back({fmt("Маршрут %s/%d удалён.", ipStr(net).c_str(), ipPrefix(mask)), NC_GREEN});
                return;
            }
            if (what == "name-server" || what == "nameserver") {
                gDevs[dev].dns = 0;
                out.push_back({"DNS-сервер для устройства очищен.", NC_GREEN});
                return;
            }
            if (what == "domain-lookup") {
                gDevs[dev].dnsLookup = false;
                out.push_back({"Разрешение имён через DNS выключено (no ip domain-lookup).", NC_AMBER});
                return;
            }
            if (what == "host" && tok.size() >= 4) {
                auto& rs = gDevs[dev].dnsRecords;
                std::string lo = strLower(tok[3]);
                size_t before = rs.size();
                rs.erase(std::remove_if(rs.begin(), rs.end(), [&](const DnsRecord& r) { return strLower(r.name) == lo; }), rs.end());
                if (rs.size() == before) out.push_back({fmt("Запись '%s' не найдена.", tok[3].c_str()), NC_AMBER});
                else out.push_back({fmt("DNS-запись '%s' удалена.", tok[3].c_str()), NC_GREEN});
                return;
            }
            if (what == "dns" && tok.size() >= 4 && strLower(tok[3]) == "server") {
                gDevs[dev].dnsServer = false;
                out.push_back({fmt("DNS-сервер на %s выключен.", gDevs[dev].label.c_str()), NC_AMBER});
                return;
            }
        }
        out.push_back({"Использование: no ip route ... | no ip name-server | no ip host <имя> | no ip dns server | no ip domain-lookup", NC_DIM});
        return;
    }
    if (cmd == "shutdown" || (cmd == "switchport") || (cmd == "encapsulation") || (cmd == "ipconfig")) {
        out.push_back({"Команда доступна в режиме интерфейса: сначала interface <имя>.", NC_AMBER});
        return;
    }
    out.push_back({fmt("Неизвестная команда: %s. Введи 'help' для списка команд режима конфигурации.", tok[0].c_str()), NC_RED});
}

// ─────────────────────────── режим интерфейса ───────────────────────────
void execIf(int dev, const std::vector<std::string>& tok, const std::string& raw,
            std::vector<NetLine>& out, bool& wantClear, bool& wantClose) {
    CliSession& ss = sess(dev);
    if (ss.ifPort < 0 || ss.ifPort >= (int)gPorts.size()) { ss.mode = CLI_CONFIG; return; }
    const int pi = ss.ifPort;
    Port& p = gPorts[pi];
    std::string cmd = strLower(tok[0]);

    if (cmd == "help" || cmd == "?") { pushHelpIf(dev, pi, out); return; }
    if (cmd == "end") { ss.mode = CLI_PRIV; return; }
    if (cmd == "exit") { ss.mode = CLI_CONFIG; ss.ifPort = -1; return; }
    if (cmd == "clear" || cmd == "cls") { wantClear = true; return; }
    if (cmd == "do") {
        if (tok.size() < 2) { out.push_back({"Использование: do <команда>", NC_DIM}); return; }
        std::vector<std::string> sub(tok.begin() + 1, tok.end());
        execPriv(dev, sub, sub[0], out, wantClear, wantClose);
        return;
    }

    if (cmd == "shutdown") {
        p.enabled = false;
        dhcpRefreshAll();
        out.push_back({fmt("Интерфейс %s административно выключен (shutdown).", p.name.c_str()), NC_AMBER});
        return;
    }
    if (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "shutdown") {
        p.enabled = true;
        dhcpRefreshAll();
        out.push_back({fmt("Интерфейс %s включён (no shutdown).", p.name.c_str()), NC_GREEN});
        return;
    }
    if (cmd == "ip" || (cmd == "no" && tok.size() >= 3 && strLower(tok[1]) == "ip" && strLower(tok[2]) == "address")) {
        bool neg = (cmd == "no");
        std::string sub = neg ? strLower(tok[2]) : (tok.size() >= 2 ? strLower(tok[1]) : "");
        if (sub != "address" && sub != "addr") {
            out.push_back({"В режиме интерфейса: ip address <ip> <маска> | ip address dhcp | no ip address", NC_DIM});
            return;
        }
        if (devIsSwitch(dev)) { out.push_back({"Коммутатор L2 не имеет IP-интерфейсов.", NC_AMBER}); return; }
        if (neg) {
            p.ip = 0; p.mask = 0; p.gw = 0; p.dhcp = false;
            out.push_back({fmt("IP-адрес удалён с интерфейса %s.", p.name.c_str()), NC_AMBER});
            return;
        }
        if (tok.size() >= 3 && strLower(tok[2]) == "dhcp") {
            applyDhcp(dev, pi, true, out);
            return;
        }
        if (tok.size() == 3 && tok[2].find('/') != std::string::npos) { applyIp(dev, pi, tok[2], out); return; }
        if (tok.size() < 4) { out.push_back({"Использование: ip address <ip> <маска>   например: ip address 192.168.10.50 255.255.255.0 (или 24)", NC_DIM}); return; }
        if (tok[2].find('/') != std::string::npos) applyIp(dev, pi, tok[2], out);
        else applyIp(dev, pi, tok[2] + "/" + tok[3], out);
        return;
    }
    if (cmd == "encapsulation") {
        if (p.parent < 0) { out.push_back({"encapsulation dot1Q доступна только на подинтерфейсе (interface lan1.10).", NC_AMBER}); return; }
        if (tok.size() < 3) { out.push_back({"Использование: encapsulation dot1Q <1-4094>", NC_DIM}); return; }
        if (strLower(tok[1]) != "dot1q") { out.push_back({"Поддерживается только encapsulation dot1Q <vlan>.", NC_AMBER}); return; }
        int id = atoi(tok[2].c_str());
        bool digits = !tok[2].empty();
        for (char c : tok[2]) if (!isdigit((unsigned char)c)) digits = false;
        if (!digits || id < 1 || id > 4094) { out.push_back({"VLAN вне диапазона 1–4094.", NC_RED}); return; }
        for (int sp : gDevs[dev].ports) {
            if (sp == pi) continue;
            if (gPorts[sp].parent == p.parent && gPorts[sp].dot1q == id) {
                out.push_back({fmt("VLAN %d уже используется подинтерфейсом %s.", id, gPorts[sp].name.c_str()), NC_RED});
                return;
            }
        }
        p.dot1q = id;
        out.push_back({fmt("%s: инкапсуляция dot1Q, VLAN %d.", p.name.c_str(), id), NC_GREEN});
        return;
    }
    if (cmd == "switchport") {
        if (!devIsSwitch(dev) || p.parent >= 0) {
            out.push_back({"Команда switchport доступна только на физических портах коммутатора.", NC_AMBER});
            return;
        }
        std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "";
        if (sub == "mode") {
            if (tok.size() < 3) { out.push_back({"Использование: switchport mode access|trunk", NC_DIM}); return; }
            std::string m = strLower(tok[2]);
            if (m != "access" && m != "trunk") { out.push_back({"Режим порта: access или trunk.", NC_RED}); return; }
            p.trunk = (m == "trunk");
            out.push_back({fmt("%s: режим %s%s.", p.name.c_str(), m.c_str(),
                               p.trunk ? fmt(" (native VLAN %d, allowed %s)", p.nativeVlan, p.trunkAllowed.empty() ? "all" : vlanCompact(p.trunkAllowed).c_str()).c_str() : ""), NC_GREEN});
            return;
        }
        if (sub == "access") {
            if (tok.size() < 4 || strLower(tok[2]) != "vlan") { out.push_back({"Использование: switchport access vlan <id>", NC_DIM}); return; }
            int id = atoi(tok[3].c_str());
            bool exists = false;
            for (const Vlan& v : gDevs[dev].vlans) if (v.id == id) exists = true;
            if (!exists) { out.push_back({fmt("VLAN %d не создан. Сначала выполни: vlan %d", id, id), NC_RED}); return; }
            if (p.trunk) out.push_back({"Внимание: порт в режиме trunk — access VLAN подействует после switchport mode access.", NC_AMBER});
            p.accessVlan = id;
            out.push_back({fmt("%s: access VLAN %d (%s).", p.name.c_str(), id, vlanName(dev, id)), NC_GREEN});
            return;
        }
        if (sub == "trunk") {
            if (tok.size() >= 4 && strLower(tok[2]) == "native" && strLower(tok[3]) == "vlan") {
                if (tok.size() < 5) { out.push_back({"Использование: switchport trunk native vlan <id>", NC_DIM}); return; }
                int id = atoi(tok[4].c_str());
                bool exists = false;
                for (const Vlan& v : gDevs[dev].vlans) if (v.id == id) exists = true;
                if (!exists) { out.push_back({fmt("VLAN %d не создан. Сначала выполни: vlan %d", id, id), NC_RED}); return; }
                p.nativeVlan = id;
                out.push_back({fmt("%s: trunk native VLAN %d (%s).", p.name.c_str(), id, vlanName(dev, id)), NC_GREEN});
                return;
            }
            if (tok.size() >= 4 && strLower(tok[2]) == "allowed" && strLower(tok[3]) == "vlan") {
                if (tok.size() < 5) { out.push_back({"Использование: switchport trunk allowed vlan <all|список|add ...|remove ...>", NC_DIM}); return; }
                if (!p.trunk) { out.push_back({fmt("Порт %s не в режиме trunk. Сначала: switchport mode trunk", p.name.c_str()), NC_AMBER}); return; }
                std::string arg = strLower(tok[4]);
                if (arg == "all") {
                    p.trunkAllowed.clear();
                    out.push_back({fmt("%s: разрешены все VLAN (trunk).", p.name.c_str()), NC_GREEN});
                    return;
                }
                std::string action = "set";
                if (arg == "add" || arg == "remove") {
                    action = arg;
                    if (tok.size() < 6) { out.push_back({"Укажи список VLAN: switchport trunk allowed vlan add 10,20", NC_DIM}); return; }
                    arg = strLower(tok[5]);
                } else {
                    // склеиваем оставшиеся токены через запятую (на случай пробелов)
                    arg.clear();
                    for (size_t i = 4; i < tok.size(); i++) { if (i > 4) arg += ","; arg += strLower(tok[i]); }
                }
                std::vector<int> list;
                std::string err;
                if (!parseVlanList(arg, list, err)) { out.push_back({err, NC_RED}); return; }
                for (int id : list) {
                    bool exists = false;
                    for (const Vlan& v : gDevs[dev].vlans) if (v.id == id) exists = true;
                    if (!exists) { out.push_back({fmt("VLAN %d не создан. Сначала выполни: vlan %d", id, id), NC_RED}); return; }
                }
                if (action == "set") {
                    p.trunkAllowed = list;
                } else {
                    if (p.trunkAllowed.empty()) {
                        // «all» превращаем в явный список 1..4094, затем правим
                        for (int id = 1; id <= 4094; id++) p.trunkAllowed.push_back(id);
                    }
                    if (action == "add") {
                        for (int id : list)
                            if (std::find(p.trunkAllowed.begin(), p.trunkAllowed.end(), id) == p.trunkAllowed.end()) p.trunkAllowed.push_back(id);
                        std::sort(p.trunkAllowed.begin(), p.trunkAllowed.end());
                    } else {
                        p.trunkAllowed.erase(std::remove_if(p.trunkAllowed.begin(), p.trunkAllowed.end(),
                                                            [&](int id) { return std::find(list.begin(), list.end(), id) != list.end(); }),
                                             p.trunkAllowed.end());
                        if (p.trunkAllowed.empty()) {
                            p.trunkAllowed.assign(1, 0);
                            p.trunkAllowed.clear();
                        }
                    }
                }
                out.push_back({fmt("%s: trunk allowed VLAN %s.", p.name.c_str(), p.trunkAllowed.empty() ? "all" : vlanCompact(p.trunkAllowed).c_str()), NC_GREEN});
                return;
            }
        }
        out.push_back({"Использование: switchport mode access|trunk | switchport access vlan <id> | switchport trunk native vlan <id> | switchport trunk allowed vlan <...>", NC_DIM});
        return;
    }
    out.push_back({fmt("Неизвестная команда: %s. Введи 'help' для команд интерфейса.", tok[0].c_str()), NC_RED});
}

// ─────────────────────────── режим VLAN ───────────────────────────
void execVlan(int dev, const std::vector<std::string>& tok, std::vector<NetLine>& out, bool& wantClear) {
    CliSession& ss = sess(dev);
    std::string cmd = strLower(tok[0]);
    if (cmd == "help" || cmd == "?") { pushHelpVlan(out); return; }
    if (cmd == "end") { ss.mode = CLI_PRIV; ss.vlanId = 0; return; }
    if (cmd == "exit") { ss.mode = CLI_CONFIG; ss.vlanId = 0; return; }
    if (cmd == "clear" || cmd == "cls") { wantClear = true; return; }
    if (cmd == "name") {
        if (tok.size() < 2) { out.push_back({fmt("VLAN %d: name %s", ss.vlanId, vlanName(dev, ss.vlanId)), NC_WHITE}); return; }
        std::string n = tok[1];
        if (n.size() > 24) { out.push_back({"Имя VLAN слишком длинное (максимум 24 символа).", NC_RED}); return; }
        vlanEnsure(dev, ss.vlanId, n);
        out.push_back({fmt("VLAN %d: имя '%s'.", ss.vlanId, n.c_str()), NC_GREEN});
        return;
    }
    if (cmd == "no" && tok.size() >= 2 && strLower(tok[1]) == "name") {
        vlanEnsure(dev, ss.vlanId, fmt("vlan%d", ss.vlanId));
        out.push_back({fmt("VLAN %d: имя сброшено на 'vlan%d'.", ss.vlanId, ss.vlanId), NC_GREEN});
        return;
    }
    out.push_back({fmt("Неизвестная команда: %s. В режиме VLAN доступно: name <имя>, end, exit.", tok[0].c_str()), NC_RED});
}
}  // namespace

// ═══════════════════════════ ПУБЛИЧНЫЕ ФУНКЦИИ ═══════════════════════════
void cliResetAll() { gSessions.clear(); }

std::string cliPrompt(int dev) {
    if (dev < 0 || dev >= (int)gDevs.size()) return "> ";
    const CliSession& ss = sess(dev);
    const std::string& h = gDevs[dev].hostname;
    switch (ss.mode) {
        case CLI_PRIV: return h + "# ";
        case CLI_CONFIG: return h + "(config)# ";
        case CLI_CONFIG_IF: return h + "(config-if)# ";
        case CLI_CONFIG_VLAN: return h + "(config-vlan)# ";
        case CLI_CONFIG_DHCP: return h + "(dhcp-config)# ";
        default: return h + "> ";
    }
}

const char* cliModeName(int dev) {
    if (dev < 0 || dev >= (int)gDevs.size()) return "EXEC";
    switch (sess(dev).mode) {
        case CLI_PRIV: return "PRIV";
        case CLI_CONFIG: return "CONFIG";
        case CLI_CONFIG_IF: return "CONFIG-IF";
        case CLI_CONFIG_VLAN: return "CONFIG-VLAN";
        case CLI_CONFIG_DHCP: return "CONFIG-DHCP";
        default: return "EXEC";
    }
}

bool cliInConfig(int dev) {
    if (dev < 0 || dev >= (int)gDevs.size()) return false;
    CliMode m = sess(dev).mode;
    return m == CLI_CONFIG || m == CLI_CONFIG_IF || m == CLI_CONFIG_VLAN || m == CLI_CONFIG_DHCP;
}

void runCliCommand(int dev, const std::string& raw, std::vector<NetLine>& out, bool& wantClear, bool& wantClose) {
    wantClear = false; wantClose = false;
    if (dev < 0 || dev >= (int)gDevs.size()) return;
    std::string line = strTrim(raw);
    if (line.empty()) return;
    std::vector<std::string> tok = splitWs(line);
    if (tok.empty()) return;
    CliSession& ss = sess(dev);
    const std::string cmd = strLower(tok[0]);

    // Общие для всех режимов команды
    if (ss.mode == CLI_USER && (cmd == "?" || cmd == "help")) { pushHelpUser(out); return; }

    switch (ss.mode) {
        case CLI_USER:
            if (cmd == "enable" || cmd == "en") {
                ss.mode = CLI_PRIV;
                out.push_back({"Привилегированный режим включён (enable). Доступно: configure terminal, show, ping, write memory.", NC_GREEN});
                return;
            }
            if (cmd == "exit" || cmd == "quit" || cmd == "logout") { wantClose = true; return; }
            if (cmd == "clear" || cmd == "cls") { wantClear = true; return; }
            if (cmd == "show") {
                std::string sub = tok.size() >= 2 ? strLower(tok[1]) : "";
                if (sub == "version") { cmdShow(dev, tok, out); return; }
                out.push_back({"В пользовательском режиме доступно только show version. Для остального: enable", NC_AMBER});
                return;
            }
            if (cmd == "configure" || cmd == "config" || cmd == "conf" || cmd == "ip" || cmd == "ping" || cmd == "ipconfig" ||
                cmd == "dhcp" || cmd == "hostname" || cmd == "write" || cmd == "interface" || cmd == "vlan") {
                out.push_back({fmt("Команда '%s' недоступна в пользовательском режиме. Сначала: enable", tok[0].c_str()), NC_AMBER});
                return;
            }
            out.push_back({fmt("Неизвестная команда: %s. Введи 'help' для списка команд.", tok[0].c_str()), NC_RED});
            return;
        case CLI_PRIV:
            execPriv(dev, tok, line, out, wantClear, wantClose);
            return;
        case CLI_CONFIG:
            execConfig(dev, tok, line, out, wantClear, wantClose);
            return;
        case CLI_CONFIG_IF:
            execIf(dev, tok, line, out, wantClear, wantClose);
            return;
        case CLI_CONFIG_VLAN:
            execVlan(dev, tok, out, wantClear);
            return;
        case CLI_CONFIG_DHCP:
            execDhcpPool(dev, tok, out, wantClear, wantClose);
            return;
    }
}
