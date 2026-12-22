// main.cpp — точка входа: разбор аргументов, самопроверка сетевой логики и главный цикл.
// Вся игровая логика разнесена по модулям в src/ (см. README.md).
#include "core.hpp"
#include "network.hpp"
#include "world.hpp"
#include "app.hpp"
#include "player.hpp"
#include "ui.hpp"
#include "ui_draw.hpp"
#include "cli.hpp"
#include "config.hpp"
#include "tickets.hpp"

namespace {
void applyLinks(const std::vector<std::pair<std::string, std::string>>& links) {
    auto splitSpec = [](const std::string& spec, std::string& d, std::string& p) {
        size_t pos = spec.find(':');
        if (pos == std::string::npos) { d = spec; p = ""; }
        else { d = spec.substr(0, pos); p = spec.substr(pos + 1); }
    };
    for (const auto& l : links) {
        std::string da, pa, db, pb;
        splitSpec(l.first, da, pa);
        splitSpec(l.second, db, pb);
        if (!connectByName(da.c_str(), pa.c_str(), db.c_str(), pb.c_str()))
            TraceLog(LOG_WARNING, "cannot link %s <-> %s", l.first.c_str(), l.second.c_str());
    }
}

void runSelfTest() {
    buildScene();
    cliResetAll();
    auto linesOf = [](const std::vector<NetLine>& out) {
        std::string all;
        for (const NetLine& l : out) { all += l.text; all += "\n"; }
        return all;
    };
    // выполнить одну команду в привилегированном режиме (enable → команда)
    auto run1 = [&](const char* devId, const std::string& cmd, bool enable = true) {
        int d = findDevice(devId);
        cliResetAll();
        std::vector<NetLine> out;
        bool cl = false, ex = false;
        if (enable) runCliCommand(d, "enable", out, cl, ex);
        runCliCommand(d, cmd, out, cl, ex);
        return linesOf(out);
    };
    // выполнить последовательность команд в одном сеансе (начиная с enable)
    auto runSeq = [&](const char* devId, std::initializer_list<const char*> cmds) {
        int d = findDevice(devId);
        cliResetAll();
        std::vector<NetLine> out;
        bool cl = false, ex = false;
        runCliCommand(d, "enable", out, cl, ex);
        for (const char* c : cmds) runCliCommand(d, c, out, cl, ex);
        return linesOf(out);
    };
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok, const std::string& out) {
        if (ok) { passed++; printf("[ OK ] %s\n", name); }
        else { failed++; printf("[FAIL] %s\n%s\n", name, out.c_str()); }
    };
    auto has = [](const std::string& s, const char* sub) { return s.find(sub) != std::string::npos; };

    std::string o;

    // ── режимы CLI в стиле Cisco IOS ──
    {
        int d = findDevice("pc1");
        std::vector<NetLine> tmp; bool cl = false, ex = false;
        cliResetAll();
        check("приглашение user EXEC", cliPrompt(d) == "pc-1> ", cliPrompt(d));
        runCliCommand(d, "enable", tmp, cl, ex);
        check("приглашение privileged EXEC", cliPrompt(d) == "pc-1# ", cliPrompt(d));
        tmp.clear();
        runCliCommand(d, "configure terminal", tmp, cl, ex);
        check("приглашение config", cliPrompt(d) == "pc-1(config)# ", cliPrompt(d));
        tmp.clear();
        runCliCommand(d, "interface eth0", tmp, cl, ex);
        check("приглашение config-if", cliPrompt(d) == "pc-1(config-if)# ", cliPrompt(d));
        tmp.clear();
        runCliCommand(d, "exit", tmp, cl, ex);
        check("exit из config-if → config", cliPrompt(d) == "pc-1(config)# ", cliPrompt(d));
        runCliCommand(d, "end", tmp, cl, ex);
        check("end → privileged", cliPrompt(d) == "pc-1# ", cliPrompt(d));
        runCliCommand(d, "disable", tmp, cl, ex);
        check("disable → user", cliPrompt(d) == "pc-1> ", cliPrompt(d));
    }
    o = run1("pc1", "ping 192.168.10.11", false);
    check("без enable команды недоступны", has(o, "недоступна в пользовательском режиме"), o);
    cliResetAll();
    {
        std::vector<NetLine> out; bool cl = false, ex = false;
        runCliCommand(findDevice("pc1"), "help", out, cl, ex);
        o = linesOf(out);
    }
    check("help в user EXEC", has(o, "Доступные команды") && has(o, "enable"), o);

    // ── базовая связность и маршрутизация ──
    o = run1("pc1", "ping 192.168.10.11");
    check("ping своего IP", has(o, "TTL=64") && has(o, "localhost"), o);
    o = run1("pc1", "ping 192.168.20.10");
    check("нет шлюза: SRV недоступен", has(o, "Шлюз 192.168.10.1 недоступен"), o);
    o = run1("pc1", "ping 192.168.10.12");
    check("PC-2 не подключён кабелем", has(o, "нет пути по кабелям"), o);
    o = run1("pc1", "ping 192.168.10.99");
    check("несуществующий IP", has(o, "никому не назначен"), o);

    // подключаем R-1 (lan1, lan2) и PC-2 к SW-1
    connectByName("r1", "lan1", "sw1", "p3");
    connectByName("r1", "lan2", "sw1", "p4");
    connectByName("pc2", "eth0", "sw1", "p5");

    o = run1("pc1", "ping 192.168.20.10");
    check("PC-1 → SRV-1 через роутер", has(o, "TTL=63") && has(o, "PC-1 → SW-1 → R-1 → SW-1 → SRV-1"), o);
    check("заявка «Бухгалтерия не видит сервер» выполнена", ticketDone("server"), "");
    o = run1("pc1", "ping 192.168.10.1");
    check("ping шлюза (R-1.lan1)", has(o, "TTL=64") && has(o, "PC-1 → SW-1 → R-1"), o);
    o = run1("pc1", "ping 8.8.8.8");
    check("нет маршрута в интернет", has(o, "сеть 8.8.8.8 недоступна"), o);
    o = run1("r1", "ping 192.168.20.10");
    check("роутер пингует SRV-1", has(o, "TTL=64") && has(o, "R-1 → SW-1 → SRV-1"), o);
    o = run1("pc1", "ping 192.168.10.12");
    check("PC-1 пингует PC-2", has(o, "TTL=64") && has(o, "PC-1 → SW-1 → PC-2"), o);
    o = run1("pc1", "ping pc-2");
    check("ping по имени pc-2", has(o, "TTL=64"), o);
    o = run1("r1", "arp");
    check("ARP роутера видит LAN и SRV", has(o, "192.168.10.11") && has(o, "192.168.20.10"), o);
    o = run1("r1", "show ip route");
    check("show ip route: connected-сети R-1", has(o, "C  192.168.10.0/24") && has(o, "C  192.168.20.0/24") && has(o, "lan1"), o);

    // ── ручная настройка интерфейсов ──
    o = run1("pc2", "ip set eth0 192.168.20.50/24");
    check("смена IP на PC-2 + предупреждение о шлюзе", has(o, "назначен IP 192.168.20.50/24") && has(o, "Внимание"), o);
    o = run1("pc1", "ping 192.168.20.50");
    check("PC-1 пингует PC-2 после смены IP", has(o, "TTL=63") && has(o, "R-1 → SW-1 → PC-2"), o);
    o = run1("pc2", "ping 192.168.10.11");
    check("старый шлюз вне подсети", has(o, "не входит в подсеть"), o);
    o = run1("pc2", "ip gw eth0 192.168.20.1");
    check("смена шлюза на PC-2", has(o, "шлюз по умолчанию 192.168.20.1"), o);
    o = run1("pc2", "ping 192.168.10.11");
    check("PC-2 пингует PC-1 через роутер", has(o, "TTL=63") && has(o, "PC-2 → SW-1 → R-1 → SW-1 → PC-1"), o);

    o = run1("prn1", "ip set eth0 192.168.10.1/24");
    check("занятый IP отклонён", has(o, "уже занят"), o);
    o = run1("prn1", "ip set eth0 192.168.20.0/24");
    check("адрес сети отклонён", has(o, "адрес сети"), o);
    o = run1("prn1", "ip set eth0 192.168.10.33/24");
    check("настройка IP на PC-принтере", has(o, "назначен IP 192.168.10.33/24"), o);
    o = run1("prn1", "ip gw eth0 192.168.10.1");
    check("шлюз для интерфейса принтера", has(o, "шлюз по умолчанию 192.168.10.1"), o);
    o = run1("pc1", "ipconfig");
    check("ipconfig показывает IP, MAC и только eth0", has(o, "192.168.10.11/24") && has(o, "MAC 02:1A:") && !has(o, "eth1"), o);
    o = run1("prn1", "ipconfig");
    check("ipconfig: нет кабеля → адрес не активен", has(o, "но не активен — нет линка"), o);

    // ── один Ethernet-порт у каждого PC ──
    int pc1Dev = findDevice("pc1"), pc2Dev = findDevice("pc2");
    bool onePort = pc1Dev >= 0 && pc2Dev >= 0
        && gDevs[pc1Dev].ports.size() == 1 && gPorts[gDevs[pc1Dev].ports[0]].name == "eth0"
        && gDevs[pc2Dev].ports.size() == 1 && gPorts[gDevs[pc2Dev].ports[0]].name == "eth0"
        && findPort("pc1", "eth1") < 0 && findPort("pc2", "eth1") < 0;
    check("у PC-1 и PC-2 ровно один порт eth0", onePort, "");

    o = run1("sw1", "ping 192.168.10.11");
    check("свитч не умеет ping", has(o, "нет IP-стека"), o);
    o = run1("sw1", "ip set p1 10.0.0.1/24");
    check("свитч не умеет ip set", has(o, "не имеет IP-интерфейсов"), o);
    o = run1("pc1", "hostname boss-pc");
    check("смена hostname", has(o, "изменено на 'boss-pc'"), o);
    o = run1("pc2", "hostname boss-pc");
    check("дубликат hostname отклонён", has(o, "уже занято"), o);
    o = run1("pc1", "hostname");
    check("hostname показывает новое имя", has(o, "boss-pc"), o);
    o = run1("pc1", "blabla");
    check("неизвестная команда", has(o, "Неизвестная команда"), o);

    // ── DHCP: автоматическое получение адреса (пул по умолчанию) ──
    o = run1("pc2", "ip auto eth0");
    check("PC-2 получает адрес по DHCP от R-1",
          has(o, "192.168.10.100/24") && has(o, "от R-1") && has(o, "автоматически"), o);
    o = run1("pc1", "ping 192.168.10.100");
    check("PC-1 пингует PC-2 с арендованным адресом", has(o, "TTL=64") && has(o, "PC-1 → SW-1 → PC-2"), o);
    o = run1("pc2", "ipconfig");
    check("ipconfig показывает авто-режим и аренду", has(o, "авто DHCP") && has(o, "192.168.10.100/24"), o);
    o = run1("r1", "dhcp status");
    check("R-1 показывает аренду PC-2", has(o, "Аренды") && has(o, "PC-2") && has(o, "192.168.10.100/24"), o);
    o = run1("r1", "dhcp off");
    check("DHCP-сервер выключается", has(o, "выключен"), o);
    o = run1("pc2", "ping 192.168.10.11");
    check("без DHCP клиент теряет адрес", has(o, "Нет IP-адреса"), o);
    o = run1("r1", "dhcp on");
    check("DHCP-сервер включается обратно", has(o, "включён"), o);
    o = run1("pc2", "ping 192.168.10.11");
    check("после включения DHCP адрес возвращается", has(o, "TTL=64") && has(o, "PC-2 → SW-1 → PC-1"), o);
    o = run1("pc2", "ip manual eth0");
    check("переключение на «вручную» сохраняет адрес", has(o, "режим «вручную»") && has(o, "192.168.10.100/24"), o);
    o = run1("prn1", "ip auto eth0");
    check("DHCP без кабеля: адрес не получен", has(o, "адрес не получен") && has(o, "DHCP-сервер не найден"), o);
    o = run1("prn1", "ipconfig");
    check("ipconfig: авто-режим без адреса", has(o, "авто DHCP") && has(o, "IP не получен"), o);
    o = run1("prn1", "ip manual eth0");
    check("возврат принтера в ручной режим", has(o, "режим «вручную»"), o);
    o = run1("r1", "ip auto lan1");
    check("роутер не клиент DHCP", has(o, "раздаёт адреса сам"), o);
    o = run1("pc2", "ipconfig");
    check("ipconfig: DNS от DHCP", has(o, "DNS 192.168.10.1"), o);

    // ── настраиваемый DHCP-пул ──
    o = runSeq("r1", {"configure terminal", "ip dhcp pool lan1", "range 150 160", "excluded-address 150 151",
                      "default-router 192.168.10.254", "dns-server 192.168.20.10", "lease 720", "exit", "end"});
    check("CLI: настраиваемый DHCP-пул (range/gw/dns/lease/excluded)",
          has(o, "диапазон 150–160") && has(o, "192.168.10.254") && has(o, "192.168.20.10") && has(o, "исключены адреса .150–.151"), o);
    o = runSeq("r1", {"configure terminal", "ip dhcp pool lan1"});
    check("приглашение dhcp-config", cliPrompt(findDevice("r1")) == "r-1(dhcp-config)# ", cliPrompt(findDevice("r1")));
    o = run1("r1", "show running-config");
    check("running-config содержит DHCP-пул",
          has(o, "ip dhcp pool lan1") && has(o, "range 192.168.10.150 192.168.10.160") &&
          has(o, "default-router 192.168.10.254") && has(o, "dns-server 192.168.20.10") && has(o, "lease 720"), o);
    o = run1("r1", "dhcp status");
    check("dhcp status: пул с исключениями и арендой", has(o, "аренда 720") && has(o, "исключены") && has(o, ".150"), o);
    o = run1("pc2", "ip auto eth0");
    check("клиент получает адрес из своего пула (.152, свои шлюз и DNS)",
          has(o, "192.168.10.152/24") && has(o, "шлюз 192.168.10.254") && has(o, "DNS 192.168.20.10"), o);
    o = run1("pc2", "ipconfig");
    check("ipconfig: шлюз и DNS из пула", has(o, "192.168.10.152/24") && has(o, "шлюз 192.168.10.254") && has(o, "DNS 192.168.20.10"), o);
    check("заявка «Свой DHCP-пул» выполнена", ticketDone("dhcp"), "");
    o = run1("r1", "dhcp status");
    check("журнал DHCP-сервера видит выдачу", has(o, "выдан 192.168.10.152/24") && has(o, "пул lan1"), o);
    o = runSeq("r1", {"configure terminal", "no ip dhcp pool lan1", "end"});
    check("сброс DHCP-пула к умолчанию", has(o, "сброшен к умолчанию"), o);
    o = run1("pc2", "ip auto eth0");
    check("после сброса пула снова выдаётся .100", has(o, "192.168.10.100/24") && has(o, "шлюз 192.168.10.1"), o);
    o = runSeq("r1", {"configure terminal", "ip dhcp pool lan1", "range 160 150", "exit", "end"});
    check("range: начало больше конца отклонено", has(o, "Начало диапазона больше конца"), o);

    // ── VLAN, trunk и router-on-a-stick ──
    o = runSeq("sw1", {"configure terminal", "vlan 10", "name office", "exit", "vlan 20", "name buh", "exit",
                       "interface p2", "switchport mode access", "switchport access vlan 20", "exit",
                       "interface p5", "switchport mode access", "switchport access vlan 20", "exit",
                       "interface p3", "switchport mode trunk", "switchport trunk allowed vlan 10,20", "exit", "end"});
    check("SW-1: VLAN 10/20, access и trunk", has(o, "access VLAN 20") && has(o, "режим trunk") && has(o, "trunk allowed VLAN 10,20"), o);
    o = run1("sw1", "show vlan brief");
    check("show vlan brief: buh, access-порты и trunk", has(o, "buh") && has(o, "p3(t)") && has(o, "p5") && has(o, "p2"), o);
    o = run1("sw1", "show interfaces trunk");
    check("show interfaces trunk", has(o, "p3") && has(o, "trunk") && has(o, "10,20"), o);
    o = runSeq("r1", {"configure terminal", "interface lan2", "no ip address", "exit",
                      "interface lan1.20", "encapsulation dot1Q 20", "ip address 192.168.20.1 255.255.255.0", "exit", "end"});
    check("R-1: подинтерфейс lan1.20 с dot1Q 20", has(o, "Создан подинтерфейс lan1.20") && has(o, "VLAN 20") && has(o, "назначен IP 192.168.20.1/24"), o);
    o = run1("pc2", "ip set eth0 192.168.20.50/24");
    o = run1("pc2", "ip gw eth0 192.168.20.1");
    check("PC-2 в VLAN 20 настроен", has(o, "шлюз по умолчанию 192.168.20.1"), o);
    o = run1("pc2", "ping 192.168.20.10");
    check("PC-2 (VLAN 20) пингует SRV-1", has(o, "TTL=64") && has(o, "PC-2 → SW-1 → SRV-1"), o);
    check("заявка «Изолировать бухгалтерию» выполнена", ticketDone("vlan"), "");
    o = run1("r1", "show ip route");
    check("show ip route: connected через lan1.20", has(o, "C  192.168.20.0/24") && has(o, "lan1.20"), o);
    o = run1("r1", "show running-config");
    check("running-config: encapsulation dot1Q 20", has(o, "interface lan1.20") && has(o, "encapsulation dot1Q 20"), o);
    o = run1("pc2", "ping 192.168.10.11");
    check("маршрутизация между VLAN 20 и VLAN 1 через R-1", has(o, "TTL=63") && has(o, "R-1"), o);
    o = runSeq("r1", {"configure terminal", "interface lan1", "shutdown", "exit", "end"});
    check("shutdown интерфейса", has(o, "административно выключен"), o);
    o = run1("r1", "show ip interface brief");
    check("show ip interface brief: admin-down", has(o, "lan1") && has(o, "admin-down"), o);
    runSeq("r1", {"configure terminal", "interface lan1", "no shutdown", "exit", "end"});
    o = run1("pc2", "ping 192.168.10.11");
    check("после no shutdown связь восстановлена", has(o, "TTL=63"), o);

    // ── маршруты по умолчанию и выход в интернет ──
    o = runSeq("r1", {"configure terminal", "ip route 0.0.0.0 0.0.0.0 10.0.0.1", "end"});
    check("статический маршрут по умолчанию добавлен", has(o, "маршрут 0.0.0.0/0 через 10.0.0.1 добавлен"), o);
    o = run1("r1", "show ip route");
    check("show ip route: маршрут по умолчанию S*", has(o, "S  0.0.0.0/0 via 10.0.0.1") && has(o, "по умолчанию"), o);
    o = run1("pc1", "ping 8.8.8.8");
    check("PC-1 выходит в интернет через ISP", has(o, "TTL=63") && has(o, "ISP") && has(o, "пределами офиса"), o);
    check("заявка «Выход в интернет» выполнена", ticketDone("internet"), "");
    o = runSeq("r1", {"configure terminal", "no ip route 0.0.0.0 0.0.0.0 10.0.0.1", "end"});
    check("удаление маршрута по умолчанию", has(o, "Маршрут 0.0.0.0/0 удалён"), o);
    o = run1("pc1", "ping 8.8.8.8");
    check("без маршрута интернет недоступен", has(o, "сеть 8.8.8.8 недоступна"), o);
    runSeq("r1", {"configure terminal", "ip route 0.0.0.0 0.0.0.0 10.0.0.1", "end"});

    // ── DNS и nslookup ──
    o = runSeq("pc1", {"configure terminal", "ip name-server 192.168.20.10", "end"});
    check("CLI: ip name-server на PC-1", has(o, "DNS-сервер для PC-1: 192.168.20.10"), o);
    o = run1("pc1", "nslookup srv-1");
    check("nslookup srv-1 через SRV-1", has(o, "DNS: srv-1 → 192.168.20.10") && has(o, "nslookup: srv-1 → 192.168.20.10"), o);
    o = run1("pc1", "ping srv-1");
    check("ping по имени srv-1 через DNS", has(o, "TTL=63") && has(o, "SRV-1"), o);
    check("заявка «Имена вместо адресов» выполнена", ticketDone("dns"), "");
    o = run1("pc1", "nslookup nope.office");
    check("nslookup неизвестного имени", has(o, "не знает имени"), o);
    o = runSeq("srv1", {"configure terminal", "ip host printer.office 192.168.10.20", "end"});
    check("CLI: ip host на SRV-1", has(o, "DNS-запись на SRV-1: printer.office → 192.168.10.20"), o);
    o = run1("pc1", "nslookup printer.office");
    check("nslookup по записи ip host", has(o, "printer.office → 192.168.10.20"), o);
    o = run1("pc1", "show ip dns");
    check("show ip dns на PC-1", has(o, "DNS-сервер на устройстве: выключен") && has(o, "192.168.20.10"), o);

    // ── заявка «Принтер не печатает» ──
    runSeq("prn1", {"configure terminal", "interface eth0", "ip address 192.168.10.20 255.255.255.0", "end"});
    o = run1("prn1", "ip gw eth0 192.168.10.1");
    check("принтер: адрес .20 и шлюз настроены", has(o, "шлюз по умолчанию 192.168.10.1"), o);
    connectByName("prn1", "eth0", "sw1", "p6");
    o = run1("pc1", "ping 192.168.10.20");
    check("PC-1 пингует PRN-1 после подключения кабеля", has(o, "TTL=64") && has(o, "PRN-1"), o);
    check("заявка «Принтер не печатает» выполнена", ticketDone("printer"), "");

    // ── журнал DHCP-клиента ──
    o = run1("pc2", "ipconfig");
    check("журнал DHCP-клиента заполняется", !gDevs[findDevice("pc2")].leaseLog.empty(), o);
    {
        const auto& lg = gDevs[findDevice("pc2")].leaseLog;
        bool gotLease = false;
        for (const std::string& l : lg) if (l.find("получен 192.168.10.100/24") != std::string::npos) gotLease = true;
        check("журнал клиента хранит получение аренды", gotLease, lg.empty() ? "" : lg.back());
    }

    // ── сохранение и загрузка конфигурации ──
    runSeq("r1", {"configure terminal", "ip dhcp pool lan1", "range 180 190", "lease 360", "exit", "end"});
    o = run1("r1", "write memory");
    check("write memory сохраняет конфигурацию", has(o, "Сохранено:") && configFileExists(gConfigPath), o);
    o = run1("pc1", "copy running-config startup-config");
    check("copy running-config startup-config", has(o, "Сохранено:"), o);
    buildScene();
    check("после сброса сцена по умолчанию", gDevs[findDevice("pc1")].hostname == "pc-1" && findDevPortByName(findDevice("r1"), "lan1.20") < 0, gDevs[findDevice("pc1")].hostname);
    std::string err;
    bool loaded = configLoad(gConfigPath, &err);
    check("configLoad загружает файл", loaded, err);
    check("после загрузки CLI-сессии сброшены в user EXEC", cliPrompt(findDevice("r1")) == "r-1> ", cliPrompt(findDevice("r1")));
    check("конфигурация: hostname PC-1 сохранён", gDevs[findDevice("pc1")].hostname == "boss-pc", gDevs[findDevice("pc1")].hostname);
    int subPi = findDevPortByName(findDevice("r1"), "lan1.20");
    check("конфигурация: подинтерфейс lan1.20 сохранён", subPi >= 0 && gPorts[subPi].ip == ipMake(192, 168, 20, 1) && gPorts[subPi].dot1q == 20, "");
    bool hasVlan20 = false, swP5Vlan20 = false;
    for (const Vlan& v : gDevs[findDevice("sw1")].vlans) if (v.id == 20 && v.name == "buh") hasVlan20 = true;
    int swP5 = findPort("sw1", "p5");
    if (swP5 >= 0) swP5Vlan20 = !gPorts[swP5].trunk && gPorts[swP5].accessVlan == 20;
    check("конфигурация: VLAN 20 и access-порт SW-1 сохранены", hasVlan20 && swP5Vlan20, "");
    const DhcpPool* pool = dhcpFindPool(findDevice("r1"), findDevPortByName(findDevice("r1"), "lan1"));
    check("конфигурация: DHCP-пул сохранён", pool && pool->startHost == 180 && pool->endHost == 190 && pool->leaseMin == 360, "");
    o = run1("r1", "show running-config");
    check("после загрузки running-config содержит пул и маршрут",
          has(o, "ip dhcp pool lan1") && has(o, "range 192.168.10.180 192.168.10.190") && has(o, "ip route 0.0.0.0 0.0.0.0 10.0.0.1"), o);
    o = run1("pc1", "ping 192.168.20.10");
    check("после загрузки PC-1 пингует SRV-1 через VLAN/trunk", has(o, "TTL=63") && has(o, "SRV-1"), o);
    o = run1("pc1", "ping 8.8.8.8");
    check("после загрузки работает маршрут по умолчанию", has(o, "TTL=63") && has(o, "ISP"), o);
    o = run1("pc1", "ping 192.168.10.20");
    check("после загрузки кабель принтера сохранён", has(o, "TTL=64") && has(o, "PRN-1"), o);

    // ── носимый ноутбук-консоль ──
    gShotMode = true;
    uiOpenLaptop();
    check("ноутбук открывается без подключения", uiLaptopOpen() && !uiLaptopConnected(), uiLaptopLogText());
    uiLaptopExecute("devices");
    o = uiLaptopLogText();
    check("ноутбук: список устройств", has(o, "SW-1") && has(o, "R-1") && has(o, "PC-1"), o);
    uiLaptopExecute("connect sw1");
    check("ноутбук: connect sw1", uiLaptopConnected() && gDevs[uiLaptopDev()].id == "sw1", uiLaptopLogText());
    uiLaptopExecute("help");
    check("ноутбук: help в user EXEC устройства", has(uiLaptopLogText(), "Доступные команды"), uiLaptopLogText());
    uiLaptopExecute("enable");
    uiLaptopExecute("hostname sw-core2");
    check("ноутбук: enable → команда уходит в CLI устройства",
          has(uiLaptopLogText(), "изменено на 'sw-core2'") && gDevs[findDevice("sw1")].hostname == "sw-core2", uiLaptopLogText());
    uiLaptopExecute("disconnect");
    check("ноутбук: disconnect", !uiLaptopConnected(), uiLaptopLogText());
    uiLaptopExecute("ping 192.168.10.11");
    check("ноутбук: без подключения команда отклонена", has(uiLaptopLogText(), "не подключён к устройству"), uiLaptopLogText());
    uiLaptopExecute("connect r1");
    uiLaptopExecute("enable");
    uiLaptopExecute("dhcp status");
    check("ноутбук: подключение к роутеру и его команды",
          uiLaptopConnected() && gDevs[uiLaptopDev()].id == "r1" && has(uiLaptopLogText(), "DHCP-сервер включён"), uiLaptopLogText());
    uiLaptopExecute("connect nope");
    check("ноутбук: неизвестное устройство отклонено",
          uiLaptopConnected() && gDevs[uiLaptopDev()].id == "r1" && has(uiLaptopLogText(), "не найдено"), uiLaptopLogText());
    uiLaptopExecute("exit");
    check("ноутбук: exit отключает от устройства", uiLaptopOpen() && !uiLaptopConnected(), uiLaptopLogText());
    uiLaptopExecute("exit");
    check("ноутбук: повторный exit закрывает ноутбук", !uiLaptopOpen(), uiLaptopLogText());
    gShotMode = false;

    printf("\nИтого: %d passed, %d failed\n", passed, failed);
    if (failed) exit(1);
}

void printUsage() {
    printf("Usage: sao [--no-help] [--link dev:port dev:port ...] [--pending dev:port]\n"
           "           [--panel dev[:overview|apps|term]] [--cmd \"ipconfig\" ...]\n"
           "           [--laptop] [--lcmd \"connect sw1\" ...]\n"
           "           [--pos x z] [--look x y z] [--shot out.png] [--frames N]\n"
           "           [--config sao.conf] [--noconfig] [--selftest]\n"
           "  --config FILE     файл конфигурации (по умолчанию sao.conf, загружается при старте)\n"
           "  --noconfig        не загружать сохранённую конфигурацию\n"
           "  --panel dev:apps  открыть устройство на вкладке «Приложения» (pc1 — сетевые настройки, r1 — DHCP)\n"
           "  --panel dev:term  вкладка «Терминал»; --cmd выполняет команды по очереди\n"
           "  --laptop          открыть носимый ноутбук; --lcmd выполняет его команды (connect, devices, ...)\n");
}
}  // namespace

int main(int argc, char** argv) {
    std::string shotPath, pendingSpec, panelSpec;
    bool helpOff = false, hasPos = false, hasLook = false, selfTest = false, laptopFlag = false, noConfig = false;
    float px = 0, pz = 3.9f, lx = 0, ly = 0, lz = 0;
    int shotFrames = 12;
    std::vector<std::pair<std::string, std::string>> extraLinks;
    std::vector<std::string> scriptCmds, laptopCmds;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--shot" && i + 1 < argc) shotPath = argv[++i];
        else if (a == "--pos" && i + 2 < argc) { px = (float)atof(argv[++i]); pz = (float)atof(argv[++i]); hasPos = true; }
        else if (a == "--look" && i + 3 < argc) { lx = (float)atof(argv[++i]); ly = (float)atof(argv[++i]); lz = (float)atof(argv[++i]); hasLook = true; }
        else if (a == "--pending" && i + 1 < argc) pendingSpec = argv[++i];
        else if (a == "--link" && i + 2 < argc) { std::string x = argv[++i]; extraLinks.push_back({x, argv[++i]}); }
        else if (a == "--panel" && i + 1 < argc) panelSpec = argv[++i];
        else if (a == "--cmd" && i + 1 < argc) scriptCmds.push_back(argv[++i]);
        else if (a == "--laptop") laptopFlag = true;
        else if (a == "--lcmd" && i + 1 < argc) laptopCmds.push_back(argv[++i]);
        else if (a == "--frames" && i + 1 < argc) shotFrames = atoi(argv[++i]);
        else if (a == "--no-help") helpOff = true;
        else if (a == "--noconfig") noConfig = true;
        else if (a == "--config" && i + 1 < argc) gConfigPath = argv[++i];
        else if (a == "--selftest") selfTest = true;
        else if (a == "--help") { printUsage(); return 0; }
    }

    if (selfTest) { gConfigPath = "/tmp/opencode/sao_selftest.conf"; runSelfTest(); return 0; }

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_FULLSCREEN_MODE | FLAG_VSYNC_HINT);
    InitWindow(1920, 1080, "SysAdmin");
    SetWindowMinSize(960, 540);
    SetExitKey(KEY_NULL);          // Esc обрабатываем сами: он не должен закрывать окно raylib
    // SetTargetFPS(120);


    uiLoadFonts();
    buildScene();
    uiSetHelp(!helpOff);
    gShotMode = !shotPath.empty();

    if (!noConfig && configFileExists(gConfigPath) && configLoad(gConfigPath)) cliResetAll();
    applyLinks(extraLinks);

    if (!pendingSpec.empty()) {
        size_t pos = pendingSpec.find(':');
        std::string d = (pos == std::string::npos) ? pendingSpec : pendingSpec.substr(0, pos);
        std::string p = (pos == std::string::npos) ? "" : pendingSpec.substr(pos + 1);
        gPending = findPort(d.c_str(), p.c_str());
    }
    if (hasPos) {
        gPlayer.feet.x = px;
        gPlayer.feet.z = pz;
        resolveCollisions(gPlayer.feet.x, gPlayer.feet.z);
    }
    if (hasLook) {
        float dx = lx - gPlayer.feet.x, dz = lz - gPlayer.feet.z, dy = ly - EYE;
        gPlayer.yaw = atan2f(dx, -dz);
        gPlayer.pitch = atan2f(dy, sqrtf(dx * dx + dz * dz));
    }

    // Автооткрытие окна устройства для скриншотов/тестов: --panel pc1[:tab] --cmd "..."
    if (!panelSpec.empty()) {
        std::string devId = panelSpec, tabName;
        size_t colon = panelSpec.find(':');
        if (colon != std::string::npos) { devId = panelSpec.substr(0, colon); tabName = panelSpec.substr(colon + 1); }
        int pd = findDevice(devId.c_str());
        if (pd < 0) TraceLog(LOG_WARNING, "unknown device for --panel: %s", devId.c_str());
        else {
            uiOpenPanel(pd);
            if (tabName == "apps" || tabName == "app" || tabName == "1") uiPanelSetTab(1);
            else if (tabName == "term" || tabName == "terminal" || tabName == "2") uiPanelSetTab(2);
            else if (!scriptCmds.empty()) uiPanelSetTab(2);
            for (const std::string& c : scriptCmds) {
                if (!uiPanelOpen()) break;
                uiPanelExecute(c);
            }
        }
    }

    // Автооткрытие ноутбука для скриншотов/тестов: --laptop --lcmd "connect sw1" ...
    if (laptopFlag) {
        uiOpenLaptop();
        for (const std::string& c : laptopCmds) {
            if (!uiLaptopOpen()) break;
            uiLaptopExecute(c);
        }
    }

    // Захват курсора. После DisableCursor() указатель прыгает в центр — гасим
    // возможный скачок камеры по времени (см. playerSuppressLook).
    if (!gShotMode && !uiPanelOpen() && !uiLaptopOpen()) {
        DisableCursor();
        playerSuppressLook(0.25);
    }

    bool shotDone = false;
    int frame = 0;
    double lastTicketCheck = -10.0;
    while (!gQuit && !WindowShouldClose()) {
        gTime = GetTime();
        float dt = std::min(0.05f, GetFrameTime());
        if (gTime - lastTicketCheck > 0.4) { lastTicketCheck = gTime; ticketsRefresh(); }

        bool panel = uiPanelOpen();
        bool laptop = uiLaptopOpen();
        bool world = !panel && !laptop;
        bool inputOk = world && !gShotMode;
        playerUpdate(dt, inputOk, inputOk);

        Camera3D cam = playerCamera();
        Vector3 fwd = playerForward();

        if (world) {
            gHover = uiHelpOpen() ? -1 : pickHover(cam, fwd);
            gHoverDev = uiHelpOpen() ? -1 : pickHoverDevice(cam, fwd, gHover);
            if (!gShotMode) updateInteraction();
        } else {
            gHover = -1;
            gHoverDev = -1;
            if (panel) { if (!gShotMode) uiUpdatePanel(); }
            else if (laptop) { if (!gShotMode) uiUpdateLaptop(); }
        }

        BeginDrawing();
        ClearBackground({8, 10, 16, 255});
        BeginMode3D(cam);
        drawWorld((float)gTime, gHover, gPending);
        EndMode3D();
        drawHud(cam, fwd);
        DrawFPS(10, 10);
        EndDrawing();

        frame++;
        if (gShotMode && !shotDone && frame >= shotFrames) {
            TakeScreenshot(shotPath.c_str());
            shotDone = true;
            break;
        }
    }

    if (!gShotMode) EnableCursor();
    CloseWindow();
    return 0;
}
