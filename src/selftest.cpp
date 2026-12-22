#include "plug_visibility.hpp"
#include "flex_cable.hpp"
// Headless regression suite for the original office plus the workshop modules.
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


#include "workshop.hpp"
#include "servicebench.hpp"
#include "cabling.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"
#include "parcels.hpp"
#include "settings.hpp"
#include <chrono>
#include <filesystem>
#include <system_error>
int networkExtraTests();

namespace {
int runLegacyTests() {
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
        int d = findDevice("sw1");
        std::vector<NetLine> tmp; bool cl = false, ex = false;
        cliResetAll();
        check("приглашение user EXEC", cliPrompt(d) == "sw-1> ", cliPrompt(d));
        runCliCommand(d, "enable", tmp, cl, ex);
        check("приглашение privileged EXEC", cliPrompt(d) == "sw-1# ", cliPrompt(d));
        tmp.clear();
        runCliCommand(d, "configure terminal", tmp, cl, ex);
        check("приглашение config", cliPrompt(d) == "sw-1(config)# ", cliPrompt(d));
        tmp.clear();
        runCliCommand(d, "interface p1", tmp, cl, ex);
        check("приглашение config-if", cliPrompt(d) == "sw-1(config-if)# ", cliPrompt(d));
        tmp.clear();
        runCliCommand(d, "exit", tmp, cl, ex);
        check("exit из config-if → config", cliPrompt(d) == "sw-1(config)# ", cliPrompt(d));
        runCliCommand(d, "end", tmp, cl, ex);
        check("end → privileged", cliPrompt(d) == "sw-1# ", cliPrompt(d));
        runCliCommand(d, "disable", tmp, cl, ex);
        check("disable → user", cliPrompt(d) == "sw-1> ", cliPrompt(d));
    }
    o = run1("sw1", "configure terminal", false);
    check("без enable команды недоступны", has(o, "недоступна в пользовательском режиме"), o);
    cliResetAll();
    {
        std::vector<NetLine> out; bool cl = false, ex = false;
        runCliCommand(findDevice("sw1"), "help", out, cl, ex);
        o = linesOf(out);
    }
    check("help в user EXEC", has(o, "Доступные команды") && has(o, "enable"), o);

    cliResetAll();
    const int endpoint=findDevice("pc1");
    check("PC terminal opens ready without privilege mode",cliPrompt(endpoint)=="pc-1$ " && std::string(cliModeName(endpoint))=="TERMINAL",cliPrompt(endpoint));
    o=run1("pc1","ipconfig",false);
    check("PC ipconfig works directly without enable",has(o,"192.168.10.11")&&!has(o,"enable"),o);
    o=run1("pc1","help",false);
    check("PC help contains direct terminal commands, not enable",has(o,"ipconfig")&&has(o,"ping")&&!has(o,"enable"),o);
    o=run1("pc1","enable",false);
    check("legacy PC enable is no-op, prompt remains terminal",cliPrompt(endpoint)=="pc-1$ "&&!has(o,"enable"),o);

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
    check("PC-2 не возвращает ответ до смены шлюза", has(o, "Запрос доставлен, но ответ не вернулся") && has(o, "не входит в подсеть"), o);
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
    check("отключение службы DHCP сохраняет действующую аренду", has(o, "TTL=64"), o);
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
    return failed;
}


} // namespace
int freeformSaveTests();
int physicalPersistenceTests();
int runSelfTests() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path tmp = fs::temp_directory_path(ec);
    if (ec) { std::fprintf(stderr, "Cannot find temporary directory: %s\n", ec.message().c_str()); return 2; }
    // Exclusive create: never overwrite or remove a player's existing configuration.
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path dir = tmp / ("sysadmin-selftest-" + std::to_string(id));
    if (!fs::create_directory(dir, ec)) { std::fprintf(stderr, "Cannot create temporary test directory\n"); return 2; }
    const auto prior = gConfigPath;
    gConfigPath = (dir / "sao.conf").string();
    const int legacy = runLegacyTests();
    const int network = networkExtraTests();
    const int hardware = workshopTests();
    const int physical=pcCarryTests()+serverMoveTests()+parcelsTests()+cablingTests()+serviceTests()+(physicalPersistenceTests()+flexCableTests()+plugVisibilityTests()+worldCableGeometryTests());
    const int freeform = freeformSaveTests();
    const int settings = settingsTests();
    const int apps = uiLogicTests();
    fs::remove(gConfigPath, ec);
    fs::remove(dir, ec);
    gConfigPath = prior;
    std::printf("Suite failures: regression=%d, network=%d, workshop=%d, physical=%d, freeform=%d, settings=%d, apps=%d\n",
                legacy, network, hardware, physical, freeform, settings, apps);
    return (legacy || network || hardware || physical || freeform || settings || apps) ? 1 : 0;
}
