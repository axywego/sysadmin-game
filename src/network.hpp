// network.hpp — предметная модель сети: устройства, порты, IP-конфиг, кабели, VLAN,
// маршруты, DNS, DHCP. Здесь только объявления; реализация — в network.cpp.
#pragma once

#include "core.hpp"

// ─────────────────────────── данные сети ───────────────────────────
struct Vlan {
    int id = 1;
    std::string name = "default";
};

struct StaticRoute {
    uint32_t net = 0, mask = 0, nh = 0;
};

struct DnsRecord {
    std::string name;
    uint32_t ip = 0;
};

// Настраиваемый DHCP-пул, привязанный к интерфейсу раздающего устройства.
// Диапазон и исключения хранятся как номера хостов в подсети интерфейса (1..254),
// поэтому пул остаётся корректным при смене адреса/маски интерфейса.
struct DhcpPool {
    std::string iface;              // имя интерфейса, например "lan1"
    int startHost = 100, endHost = 199;
    uint32_t gw = 0;                // 0 = адрес интерфейса
    uint32_t dns = 0;               // 0 = адрес интерфейса
    int leaseMin = 1440;
    std::vector<int> excludedHosts;
};

struct Port {
    int dev = -1;          // индекс устройства
    std::string name;      // "eth0", "p1", "lan1.10"...
    Vector3 pos{};         // центр гнезда (мировые координаты)
    Vector3 normal{};      // куда "смотрит" порт (наружу от корпуса)
    int link = -1;         // индекс физического порта, с которым соединён (-1 = свободен)
    Color linkColor{};     // цвет кабеля
    uint32_t ip = 0, mask = 0, gw = 0;
    std::string mac;       // MAC-адрес порта
    // Runtime lease; not persisted as a permanent IP reservation.
    uint32_t leaseIp = 0, leaseDns = 0;
    double leaseUntil = 0, renewAt = 0;
    int leaseServer = -1;
    bool dhcp = false;     // true = адрес получается автоматически по DHCP
    bool enabled = true;   // административное состояние (no shutdown / shutdown)

    // L2-настройки порта коммутатора
    bool trunk = false;            // switchport mode trunk (иначе access)
    int  accessVlan = 1;           // switchport access vlan
    int  nativeVlan = 1;           // switchport trunk native vlan
    std::vector<int> trunkAllowed; // пусто = все VLAN разрешены

    // Подинтерфейс (router-on-a-stick): lan1.10 поверх физического lan1
    int  parent = -1;              // индекс физического порта-родителя (-1 = обычный порт)
    int  dot1q = 0;                // VLAN-тег подинтерфейса (encapsulation dot1Q)
};

struct DeviceInfo {
    std::string id;        // "pc1"
    std::string label;     // "PC-1"
    std::string hostname;  // "pc-1"
    std::string kind;      // pc | server | printer | switch | router | isp
    Vector3 labelPos{};    // якорь подписи над устройством
    Vector3 body{};        // центр корпуса (чтобы легче было навестись на устройство)
    Color accent{};
    std::vector<int> ports;
    bool dhcpServer = false;  // на устройстве запущен DHCP-сервер (роутер)
    bool dnsServer = false;   // на устройстве запущен DNS-сервер (R-1)
    uint32_t dns = 0;         // адрес DNS-сервера, которым пользуется устройство
    bool dnsLookup = true;    // ip domain-lookup
    std::vector<Vlan> vlans;             // таблица VLAN (у коммутатора)
    std::vector<StaticRoute> routes;     // статические маршруты (ip route)
    std::vector<DnsRecord> dnsRecords;   // локальные записи DNS (ip host)
    std::vector<DhcpPool> dhcpPools;     // настроенные DHCP-пулы (по интерфейсам)
    std::vector<std::string> leaseLog;   // журнал DHCP (клиента или сервера)
};

inline std::vector<Port> gPorts;
inline std::vector<DeviceInfo> gDevs;
inline int gNextColor = 0;      // следующий цвет нового кабеля
inline std::vector<double> gPortTrafficUntil;  // до какого времени порт «мигает» трафиком

// ─────────────────────────── топология ───────────────────────────
int         findDevice(const char* id);
int         findDeviceByName(const std::string& nameOrHost);   // id / hostname / label (без регистра)
int         addDevice(const char* id, const char* label, const char* kind, Vector3 labelPos, Color accent);
int         addPort(const char* devId, const char* name, Vector3 pos, Vector3 normal);
int         addSubif(int dev, int parentPort, const std::string& name, int dot1q);
void        removeSubif(int dev, int subPort);
int         findPort(const char* devId, const char* portName);
int         findDevPortByName(int dev, const std::string& name);
bool        connectPorts(int a, int b, int colorIdx = -1);
bool        connectByName(const char* devA, const char* portA, const char* devB, const char* portB, int colorIdx = -1);
void        disconnectPort(int a);
std::string portTitle(int i);
void        setNetCfg(const char* devId, const char* portName, const char* ip, int prefix, const char* gw = nullptr);
int         cableCount();
int         freePortCount();
void        resetTopology();

// ─────────────────────────── порты: физика и логика ───────────────────────────
int         physPort(int pi);                       // физический порт (для подинтерфейса — родитель)
bool        portConfiguredUp(int pi); // administrative setting only
bool        portAdminUp(int pi);                    // enabled у порта и его родителя
bool        portHasCable(int pi);                   // есть рабочий кабель (с учётом shutdown и подинтерфейсов)
std::string portCableText(int pi);                  // «кабель → X · port» или «кабель не подключён»
bool        devIsSwitch(int d);
bool        devIsRouter(int d);
bool        devIsEndDevice(int d);   // pc / server / printer
bool        devIsIsp(int d);
const char* devKindRu(const std::string& kind);

// ─────────────────────────── IP-адреса ───────────────────────────
uint32_t    ipMake(int a, int b, int c, int d);
uint32_t    ipMaskFromPrefix(int p);
int         ipPrefix(uint32_t mask);
std::string ipStr(uint32_t ip);
std::string ipStrCidr(uint32_t ip, uint32_t mask);
bool        inSubnet(uint32_t ip, uint32_t mask, uint32_t target);
bool        parseIpv4(const std::string& s, uint32_t& out);
bool        parseIpSpec(const std::string& spec, uint32_t& ip, uint32_t& mask);  // "ip/prefix" или "ip/маска"
bool        parseMaskSpec(const std::string& spec, uint32_t& mask);              // "24", "255.255.255.0"
bool        isUsableHost(uint32_t ip, uint32_t mask);

// ─────────────────────────── L2: пути через свитчи (с учётом VLAN/trunk) ───────────────────────────
bool              l2FindPath(int fromPort, int toPort, std::vector<int>* outPorts = nullptr);
std::vector<int>  portsToDevPath(const std::vector<int>& ports);
std::string       devPathStr(const std::vector<int>& devs);
void              l2Reachable(int fromPort, std::vector<int>& outPorts);
std::vector<int>  findPortsByIp(uint32_t ip);
bool              trunkAllowsVlan(const Port& p, int vlan);

// ─────────────────────────── настройки интерфейсов (CLI + GUI) ───────────────────────────
bool applyIp(int dev, int portIdx, const std::string& spec, std::vector<NetLine>& out);
bool applyGateway(int dev, int portIdx, const std::string& gwSpec, std::vector<NetLine>& out);
bool applyDhcp(int dev, int portIdx, bool on, std::vector<NetLine>& out);
bool setDhcpServer(int dev, bool on, std::vector<NetLine>& out);
void dhcpTick(); // periodic renewal/expiration; time is simulated gTime
void dhcpRefreshAll();   // пересчитать автоматические адреса после изменения кабелей/сервера
bool portHasDhcpLease(int portIdx);
void dhcpLogEvent(int dev, const std::string& text);
DhcpPool&   dhcpPoolFor(int dev, int ifacePort);              // настроенный пул (создаётся с умолчаниями)
DhcpPool*   dhcpFindPool(int dev, int ifacePort);             // только существующий (nullptr = пул по умолчанию)
bool        dhcpPoolHasChanges(int dev, int ifacePort);
std::string dhcpPoolSummary(const DhcpPool& pool, int dev, int ifacePort);
void        dhcpResetPool(int dev, int ifacePort);
bool dhcpRangeBounds(uint32_t ifaceIp, uint32_t ifaceMask, const DhcpPool& pool, uint32_t& first, uint32_t& last);
std::string dhcpRangeText(uint32_t ifaceIp, uint32_t ifaceMask, const DhcpPool& pool);
uint32_t    dhcpPoolEffectiveGw(uint32_t ifaceIp, const DhcpPool& pool);
uint32_t    dhcpPoolEffectiveDns(uint32_t ifaceIp, const DhcpPool& pool);

// ─────────────────────────── маршрутизация, ping, DNS ───────────────────────────
struct RouteTrace {
    bool ok = false;
    bool local = false;       // пакет адресован самому устройству
    bool internet = false;    // доставлено за пределы офиса (через ISP)
    int  routerHops = 0;      // сколько маршрутизаторов прошёл пакет
    int  ttl = 64;
    int  finalDev = -1;       // устройство-получатель (или ISP)
    uint32_t target = 0;
    uint32_t sourceIp = 0; // source address selected by the first egress
    bool returnFailed = false;
    std::vector<int> devs;    // устройства по пути (PC-1 → SW-1 → R-1 ...)
    std::vector<int> ports;   // задействованные порты (для анимации трафика)
    std::string message;      // причина неудачи (для ping)
    std::string hint;         // подсказка
};
RouteTrace ipTrace(int srcDev, uint32_t target);
bool        resolveName(int dev, const std::string& name, uint32_t& outIp, std::vector<NetLine>* trace = nullptr);
bool        dnsServerLookup(int serverDev, const std::string& name, uint32_t& outIp);
void        portTrafficKick(const std::vector<int>& ports, double duration = 2.4);

// ─────────────────────────── DHCP-сервер ───────────────────────────
std::vector<std::string> dhcpPoolLines(int dev);   // описание пулов для приложения/команды dhcp

// ─────────────────────────── VLAN-таблицы ───────────────────────────
bool        vlanEnsure(int dev, int id, const std::string& name = "");
const char* vlanName(int dev, int id);
std::string vlanListStr(int dev);

// ─────────────────────────── CLI устройства ───────────────────────────
void runCliCommand(int dev, const std::string& raw, std::vector<NetLine>& out, bool& wantClear, bool& wantClose);

bool dhcpParseHost(int pi, const std::string& input, int& host, std::string& error);
