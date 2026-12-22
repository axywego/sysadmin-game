// config.cpp — сохранение и загрузка конфигурации офиса в текстовый файл (sao.conf).
// Формат построчный, с ключевыми словами; загрузка накладывается на сцену по умолчанию.
#include "config.hpp"
#include "world.hpp"
#include "player.hpp"
#include "workshop.hpp"
#include <fstream>
#include <filesystem>
#include <chrono>
#include <sstream>

namespace {
std::string u2s(uint32_t v) { return fmt("%u", v); }
uint32_t s2u(const std::string& s) { return (uint32_t)strtoul(s.c_str(), nullptr, 10); }

int colorIndex(Color c) {
    for (int i = 0; i < 7; i++)
        if (CABLE_PALETTE[i].r == c.r && CABLE_PALETTE[i].g == c.g && CABLE_PALETTE[i].b == c.b) return i;
    return 0;
}
}  // namespace

bool configFileExists(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

bool configSave(const std::string& path, std::string* err) {
    std::string tmp = path + ".tmp";
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) { if (err) *err = "не удалось открыть файл на запись"; return false; }
    f << "# sao-config 7 — конфигурация офиса SysAdmin\n";
    workshopWrite(f); // materialize dynamic devices before applying their network records
    f << "# устройства\n";
    for (const DeviceInfo& d : gDevs) f << "hostname " << d.id << " " << d.hostname << "\n";
    f << "# физические порты: ip mask gw dhcp enabled\n";
    for (const DeviceInfo& d : gDevs)
        for (int pi : d.ports) {
            const Port& p = gPorts[pi];
            if (p.parent >= 0) continue;
            f << "net " << d.id << " " << p.name << " " << u2s(p.ip) << " " << u2s(p.mask) << " " << u2s(p.gw)
              << " " << (p.dhcp ? 1 : 0) << " " << (p.enabled ? 1 : 0) << "\n";
        }
    f << "# L2-настройки портов коммутатора\n";
    for (const DeviceInfo& d : gDevs) {
        if (!devIsSwitch(findDevice(d.id.c_str()))) continue;
        for (int pi : d.ports) {
            const Port& p = gPorts[pi];
            if (p.parent >= 0) continue;
            f << "l2 " << d.id << " " << p.name << " " << (p.trunk ? 1 : 0) << " " << p.accessVlan << " "
              << p.nativeVlan << " ";
            if (p.trunkAllowed.empty()) f << "all";
            else for (size_t i = 0; i < p.trunkAllowed.size(); i++) { if (i) f << ","; f << p.trunkAllowed[i]; }
            f << "\n";
        }
    }
    f << "# VLAN\n";
    for (const DeviceInfo& d : gDevs) {
        if (d.vlans.empty()) continue;
        f << "vlans " << d.id;
        for (const Vlan& v : d.vlans) f << " " << v.id << " " << v.name;
        f << "\n";
    }
    f << "# подинтерфейсы (router-on-a-stick)\n";
    for (const DeviceInfo& d : gDevs)
        for (int pi : d.ports) {
            const Port& p = gPorts[pi];
            if (p.parent < 0) continue;
            f << "subif " << d.id << " " << gPorts[p.parent].name << " " << p.name << " " << p.dot1q << " "
              << u2s(p.ip) << " " << u2s(p.mask) << " " << u2s(p.gw) << " " << (p.dhcp ? 1 : 0) << " "
              << (p.enabled ? 1 : 0) << "\n";
        }
    f << "# маршруты, DNS, DHCP\n";
    for (const DeviceInfo& d : gDevs) {
        for (const StaticRoute& r : d.routes)
            f << "route " << d.id << " " << u2s(r.net) << " " << u2s(r.mask) << " " << u2s(r.nh) << "\n";
        f << "dns " << d.id << " " << (d.dnsServer ? 1 : 0) << " " << u2s(d.dns) << " " << (d.dnsLookup ? 1 : 0) << "\n";
        for (const DnsRecord& r : d.dnsRecords) f << "dnshost " << d.id << " " << u2s(r.ip) << " " << r.name << "\n";
        f << "dhcpserver " << d.id << " " << (d.dhcpServer ? 1 : 0) << "\n";
        for (const DhcpPool& pool : d.dhcpPools) {
            f << "dhcppool " << d.id << " " << pool.iface << " " << pool.startHost << " " << pool.endHost << " "
              << u2s(pool.gw) << " " << u2s(pool.dns) << " " << pool.leaseMin << " ";
            if (pool.excludedHosts.empty()) f << "-";
            else for (size_t i = 0; i < pool.excludedHosts.size(); i++) { if (i) f << ","; f << pool.excludedHosts[i]; }
            f << "\n";
        }
    }
    f << "# кабели\n";
    for (int i = 0; i < (int)gPorts.size(); i++) {
        const Port& p = gPorts[i];
        if (p.parent >= 0 || p.link <= i) continue;
        const Port& q = gPorts[p.link];
        f << "cable " << gDevs[p.dev].id << " " << p.name << " " << gDevs[q.dev].id << " " << q.name << " "
          << colorIndex(p.linkColor) << "\n";
    }
    f.close();
    if (!f) { if (err) *err = "ошибка записи"; remove(tmp.c_str()); return false; }
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::rename(tmp, path, ec); // replace atomically on platforms where rename allows it
    if (ec) {
        // On Windows an existing destination may require two renames. Never unlink the
        // player's only good save; if installation fails, restore the original.
        const auto backup = path + ".previous." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        if (!fs::is_regular_file(path, ec) || fs::exists(backup, ec)) {
            if (err) *err = "не удалось заменить файл; прежнее сохранение не изменено";
            return false;
        }
        fs::rename(path, backup, ec);
        if (ec) { if (err) *err = "не удалось сохранить резервную копию"; return false; }
        fs::rename(tmp, path, ec);
        if (ec) {
            std::error_code restore;
            fs::rename(backup, path, restore);
            if (err) *err = restore ? "резервная копия: " + backup : "прежнее сохранение восстановлено";
            return false;
        }
        fs::remove(backup, ec);
    }
    return true;
}

bool configLoad(const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (err) *err = "файл не найден"; return false; }
    std::string line;
    if (!std::getline(f, line) || line.rfind("# sao-config", 0) != 0) {
        if (err) *err = "файл не является конфигурацией sao-config";
        return false;
    }
    buildScene();
    // Чистим то, что могло быть настроено до загрузки (сцена по умолчанию даёт базу).
    for (Port& p : gPorts) p.link = -1;
    gNextColor = 0;
    for (DeviceInfo& d : gDevs) {
        d.routes.clear();
        d.dhcpPools.clear();
        d.dnsRecords.clear();
        d.leaseLog.clear();
        d.dhcpServer = false;
        d.dnsServer = false;
        d.dns = 0;
        d.dnsLookup = true;
    }

    auto findPortFull = [](int dev, const std::string& name) { return findDevPortByName(dev, name); };
    while (std::getline(f, line)) {
        std::istringstream is(line);
        std::string key;
        if (!(is >> key) || key.empty() || key[0] == '#') continue;
        if (key.rfind("workshop_", 0) == 0) { workshopRead(line); continue; }
        if (key == "hostname") {
            std::string id, h; is >> id >> h;
            int d = findDevice(id.c_str());
            if (d >= 0 && !h.empty()) gDevs[d].hostname = h;
        } else if (key == "net") {
            std::string id, port; unsigned long long ip = 0, mask = 0, gw = 0; int dh = 0, en = 1;
            is >> id >> port >> ip >> mask >> gw >> dh >> en;
            int d = findDevice(id.c_str());
            int pi = d >= 0 ? findPortFull(d, port) : -1;
            if (pi >= 0) {
                Port& p = gPorts[pi];
                p.ip = (uint32_t)ip; p.mask = (uint32_t)mask; p.gw = (uint32_t)gw;
                p.dhcp = dh != 0; p.enabled = en != 0;
            }
        } else if (key == "l2") {
            std::string id, port, allowed; int tr = 0, acc = 1, nat = 1;
            is >> id >> port >> tr >> acc >> nat >> allowed;
            int d = findDevice(id.c_str());
            int pi = d >= 0 ? findPortFull(d, port) : -1;
            if (pi >= 0) {
                Port& p = gPorts[pi];
                p.trunk = tr != 0; p.accessVlan = acc; p.nativeVlan = nat;
                p.trunkAllowed.clear();
                if (allowed != "all" && !allowed.empty()) {
                    std::stringstream ss(allowed);
                    std::string part;
                    while (std::getline(ss, part, ',')) if (!part.empty()) p.trunkAllowed.push_back(atoi(part.c_str()));
                    std::sort(p.trunkAllowed.begin(), p.trunkAllowed.end());
                }
            }
        } else if (key == "vlans") {
            std::string id; is >> id;
            int d = findDevice(id.c_str());
            if (d < 0) continue;
            gDevs[d].vlans.clear();
            int vid; std::string vn;
            while (is >> vid >> vn) gDevs[d].vlans.push_back({vid, vn});
        } else if (key == "subif") {
            std::string id, parentName, full; int tag = 0; unsigned long long ip = 0, mask = 0, gw = 0; int dh = 0, en = 1;
            is >> id >> parentName >> full >> tag >> ip >> mask >> gw >> dh >> en;
            int d = findDevice(id.c_str());
            int parent = d >= 0 ? findPortFull(d, parentName) : -1;
            if (d < 0 || parent < 0) continue;
            int pi = findPortFull(d, full);
            if (pi < 0) pi = addSubif(d, parent, full, tag);
            if (pi >= 0) {
                Port& p = gPorts[pi];
                p.dot1q = tag; p.ip = (uint32_t)ip; p.mask = (uint32_t)mask; p.gw = (uint32_t)gw;
                p.dhcp = dh != 0; p.enabled = en != 0;
            }
        } else if (key == "route") {
            std::string id; unsigned long long net = 0, mask = 0, nh = 0;
            is >> id >> net >> mask >> nh;
            int d = findDevice(id.c_str());
            if (d >= 0) gDevs[d].routes.push_back({(uint32_t)net, (uint32_t)mask, (uint32_t)nh});
        } else if (key == "dns") {
            std::string id; int srv = 0, lu = 1; unsigned long long dns = 0;
            is >> id >> srv >> dns >> lu;
            int d = findDevice(id.c_str());
            if (d >= 0) { gDevs[d].dnsServer = srv != 0; gDevs[d].dns = (uint32_t)dns; gDevs[d].dnsLookup = lu != 0; }
        } else if (key == "dnshost") {
            std::string id, name; unsigned long long ip = 0;
            is >> id >> ip >> name;
            int d = findDevice(id.c_str());
            if (d >= 0 && !name.empty()) gDevs[d].dnsRecords.push_back({name, (uint32_t)ip});
        } else if (key == "dhcpserver") {
            std::string id; int on = 0; is >> id >> on;
            int d = findDevice(id.c_str());
            if (d >= 0) gDevs[d].dhcpServer = on != 0;
        } else if (key == "dhcppool") {
            std::string id, iface, excl;
            int sh = 100, eh = 199, lease = 1440;
            unsigned long long gw = 0, dns = 0;
            is >> id >> iface >> sh >> eh >> gw >> dns >> lease >> excl;
            int d = findDevice(id.c_str());
            int pi = d >= 0 ? findPortFull(d, iface) : -1;
            if (d < 0 || pi < 0) continue;
            DhcpPool pool;
            pool.iface = iface; pool.startHost = sh; pool.endHost = eh;
            pool.gw = (uint32_t)gw; pool.dns = (uint32_t)dns; pool.leaseMin = lease;
            if (excl != "-" && !excl.empty()) {
                std::stringstream ss(excl);
                std::string part;
                while (std::getline(ss, part, ',')) if (!part.empty()) pool.excludedHosts.push_back(atoi(part.c_str()));
                std::sort(pool.excludedHosts.begin(), pool.excludedHosts.end());
            }
            gDevs[d].dhcpPools.push_back(pool);
        } else if (key == "cable") {
            std::string da, pa, db, pb; int ci = 0;
            is >> da >> pa >> db >> pb >> ci;
            int a = findPort(da.c_str(), pa.c_str());
            int b = findPort(db.c_str(), pb.c_str());
            if (a >= 0 && b >= 0) connectPorts(a, b, std::max(0, std::min(6, ci)));
            else if (err) *err = "кабель ссылается на неизвестный порт: " + da + ":" + pa + " — " + db + ":" + pb;
        }
    }
    // A layout loaded from the terminal can place a desk exactly where the player is standing.
    resolveCollisions(gPlayer.feet.x, gPlayer.feet.z);
    dhcpRefreshAll();
    return true;
}
