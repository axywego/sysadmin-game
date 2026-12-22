#include "workshop.hpp"
#include "network.hpp"
#include "player.hpp"
#include "ui_draw.hpp"
#include "app.hpp"
#include "config.hpp"
#include "world.hpp"
#include <array>
#include <functional>
#include <sstream>
#include <ostream>

namespace {
enum Item {
    Board,
    CPU,
    Cooler,
    RAM,
    SSD,
    PSU,
    NIC,
    ATX,
    CPUCable,
    SATAData,
    SATAPower,
    FanCable,
    PC,
    Monitor,
    Desk,
    Rack,
    Switch,
    Router,
    Count
};
const char *names[Count] = {"Материнская плата",
                            "Процессор",
                            "Кулер",
                            "Оперативная память",
                            "SSD SATA",
                            "Блок питания",
                            "Сетевая карта",
                            "Кабель ATX 24-pin",
                            "Кабель CPU 8-pin",
                            "Кабель SATA (данные)",
                            "Кабель SATA (питание)",
                            "Кабель CPU_FAN",
                            "Системный блок",
                            "Монитор",
                            "Стол",
                            "Стойка",
                            "Коммутатор",
                            "Маршрутизатор"};
constexpr int partCount = PC;
struct Machine {
    std::string devId;
    int outlet = -1;
    bool on = false;
    std::array<bool, partCount> parts{};
    bool panel = false;
};
struct Display {
    Vector3 pos;
    int outlet = -1;
    int pc = -1;
    bool on = true;
};
struct Furniture {
    Item type;
    Vector3 pos;
    int dev = -1;
};
struct Row {
    std::string label;
    std::string status;
    std::function<void()> action;
    bool enabled = true;
};
std::vector<Machine> machines;
std::vector<Display> displays;
std::vector<Furniture> furniture;
std::vector<Vector3> outlets;
std::array<int, Count> delivered{}, stock{};
std::vector<Row> rows;
int mode = 0, selected = 0, scroll = 0, current = 0, chosenMonitor = 0, chosenItem = Desk, chosenSlot = 0,
    outletChoice = -1, monitorOutletChoice = -1, monitorPc = -1;
std::string note;
const Vector3 deliveryPos{0, 0.83f, 4.35f};
const Color wallPlug{225, 221, 214, 255};
const Color metal{46, 52, 66, 255}, wood{145, 102, 65, 255};
const int maxStock = 100;
const Vector3 slots[] = {{-10.0f, 0, -3.6f}, {-10.0f, 0, -0.6f}, {-10.0f, 0, 2.4f},
                         {10.0f, 0, -3.6f},  {10.0f, 0, -0.6f},  {10.0f, 0, 2.4f},
                         {-6.0f, 0, 4.3f},   {-3.0f, 0, 4.3f},   {3.0f, 0, 4.3f}};
constexpr int slotCount = sizeof(slots) / sizeof(slots[0]);
constexpr float serviceReach = 3.0f, placementReach = 3.4f, acCableLimit = 3.2f, videoCableLimit = 3.0f;

bool valid(int d) { return d >= 0 && d < (int)gDevs.size(); }
bool pc(int d) { return valid(d) && gDevs[d].kind == "pc"; }
bool outletUsed(int n) {
    for (auto &m : machines)
        if (m.outlet == n)
            return true;
    for (auto &m : displays)
        if (m.outlet == n)
            return true;
    return false;
}
float groundDistance(Vector3 a, Vector3 b) { return hypotf(a.x - b.x, a.z - b.z); }
bool nearPosition(Vector3 pos, float reach = serviceReach) {
    return groundDistance(gPlayer.feet, pos) <= reach;
}
bool serviceAt(Vector3 pos) {
    if (nearPosition(pos))
        return true;
    note = fmt("Подойдите к объекту: %.1f м до него (доступ до %.1f м).", groundDistance(gPlayer.feet, pos),
               serviceReach);
    return false;
}
bool serviceDevice(int d) { return valid(d) && serviceAt(gDevs[d].body); }
bool serviceDisplay(int d) { return d >= 0 && d < (int)displays.size() && serviceAt(displays[d].pos); }
bool compatibleAC(Vector3 pos, int n) {
    return n >= 0 && n < (int)outlets.size() && vlen(vsub(pos, outlets[n])) <= acCableLimit;
}
int nearestOutlet(Vector3 pos, int currentOutlet = -1) {
    if (compatibleAC(pos, currentOutlet))
        return currentOutlet;
    int best = -1;
    float distance = acCableLimit + .01f;
    for (int i = 0; i < (int)outlets.size(); i++)
        if (compatibleAC(pos, i) && (!outletUsed(i) || i == currentOutlet)) {
            float d = vlen(vsub(pos, outlets[i]));
            if (d < distance) {
                distance = d;
                best = i;
            }
        }
    return best;
}
int nextOutlet(Vector3 pos, int selection, int currentOutlet) {
    for (int j = 1; j <= (int)outlets.size(); j++) {
        int i = (std::max(-1, selection) + j) % outlets.size();
        if (compatibleAC(pos, i) && (!outletUsed(i) || i == currentOutlet))
            return i;
    }
    return -1;
}
void refresh() { dhcpRefreshAll(); }
void say(std::string text) { note = std::move(text); }
void setPower(int d, bool on) {
    if (!valid(d) || d >= (int)machines.size())
        return;
    auto &m = machines[d];
    if (on && pc(d) && m.panel) {
        say("Перед запуском закройте корпус.");
        return;
    }
    if (on && m.outlet < 0) {
        say("Сначала подключите питание.");
        return;
    }
    m.on = on;
    refresh();
}
bool postReady(const Machine &m) {
    for (int i : {Board, CPU, Cooler, RAM, PSU, ATX, CPUCable, FanCable})
        if (!m.parts[i])
            return false;
    return true;
}
bool fullyBooted(const Machine &m) {
    for (int i = 0; i < partCount; ++i)
        if (i != NIC && !m.parts[i])
            return false;
    return true;
}
bool plugMachine(int d, int n) {
    if (!valid(d) || d >= (int)machines.size() || n < 0 || n >= (int)outlets.size() || outletUsed(n) ||
        machines[d].outlet >= 0 || !compatibleAC(gDevs[d].body, n) || (pc(d) && machines[d].panel))
        return false;
    machines[d].outlet = n;
    refresh();
    return true;
}
bool plugDisplay(int d, int n) {
    if (d < 0 || d >= (int)displays.size() || n < 0 || n >= (int)outlets.size() || outletUsed(n) ||
        displays[d].outlet >= 0 || !compatibleAC(displays[d].pos, n))
        return false;
    displays[d].outlet = n;
    return true;
}
void unplugMachine(int d) {
    machines[d].outlet = -1;
    machines[d].on = false;
    refresh();
}
void unplugDisplay(int d) {
    displays[d].outlet = -1;
    displays[d].on = false;
}
bool nearDelivery() {
    Vector3 p = gPlayer.feet;
    return vlen(vsub(Vector3{p.x, 0, p.z}, Vector3{deliveryPos.x, 0, deliveryPos.z})) <= 3.0f;
}
void togglePart(int d, int t) {
    auto &m = machines[d];
    if (!m.panel || m.on || m.outlet >= 0) {
        say("Выключите ПК, выньте вилку и откройте крышку.");
        return;
    }
    if (m.parts[t]) {
        if (t == Board) {
            for (int i : {CPU, Cooler, RAM, NIC, ATX, CPUCable, SATAData, FanCable})
                if (m.parts[i]) {
                    say("Снимите связанные компоненты и кабели с платы.");
                    return;
                }
        }
        if ((t == CPU && m.parts[Cooler]) || (t == Cooler && m.parts[FanCable]) ||
            (t == SSD && (m.parts[SATAData] || m.parts[SATAPower])) ||
            (t == PSU && (m.parts[ATX] || m.parts[CPUCable] || m.parts[SATAPower]))) {
            say("Сначала отсоедините связанные детали или кабели.");
            return;
        }
        m.parts[t] = false;
        stock[t]++;
        say("Снято, предмет возвращён в инвентарь.");
    } else {
        if (stock[t] <= 0) {
            say("Нет детали: закажите и заберите со стола.");
            return;
        }
        if (t != Board && t != SSD && t != PSU && t != SATAPower && !m.parts[Board]) {
            say("Сначала установите материнскую плату.");
            return;
        }
        if ((t == Cooler && !m.parts[CPU]) || (t == ATX && !m.parts[PSU]) ||
            (t == CPUCable && !m.parts[PSU]) || (t == SATAData && !m.parts[SSD]) ||
            (t == SATAPower && (!m.parts[PSU] || !m.parts[SSD])) || (t == FanCable && !m.parts[Cooler])) {
            say("Нет совместимых установленных компонентов для этого подключения.");
            return;
        }
        stock[t]--;
        m.parts[t] = true;
        say("Установлено / подключено.");
    }
    refresh();
}
void order(int i) {
    if (delivered[i] + stock[i] >= maxStock) {
        say("Лимит хранения достигнут.");
        return;
    }
    delivered[i]++;
    say("Заказ доставлен на стол у передней стены.");
}
void collect() {
    if (!nearDelivery()) {
        say("Подойдите к столу доставки: координаты 0, 4.35.");
        return;
    }
    for (int i = 0; i < Count; ++i) {
        stock[i] += delivered[i];
        delivered[i] = 0;
    }
    say("Предметы перемещены в инвентарь.");
}
Vector3 location(int slot) { return slots[slot]; }
int occupant(int slot, Item t) {
    for (int i = 0; i < (int)furniture.size(); ++i) {
        auto &f = furniture[i];
        if (f.type == t && fabsf(f.pos.x - slots[slot].x) < 0.8f && fabsf(f.pos.z - slots[slot].z) < 0.8f)
            return i;
    }
    return -1;
}
bool placeItem(Item t, int s) {
    if (s < 0 || s >= slotCount || t < PC || t >= Count || !stock[t]) {
        say("Нет выбранного предмета в инвентаре.");
        return false;
    }
    Vector3 p = location(s);
    int dev = -1;
    if (occupant(s, t) >= 0) {
        say("Место для этого предмета занято.");
        return false;
    }
    if (t == Desk || t == Rack) {
        if (occupant(s, Desk) >= 0 || occupant(s, Rack) >= 0 ||
            !workshopPlacementFree(p.x - 1.0f, p.z - .6f, p.x + 1.0f, p.z + .6f)) {
            say("Место занято другим объектом.");
            return false;
        }
    } else if (t == PC || t == Monitor) {
        if (occupant(s, Desk) < 0) {
            say("Сначала установите стол в эту ячейку.");
            return false;
        }
        p.x += (t == PC ? .58f : -.44f);
        p.y = t == PC ? 1.06f : 1.26f;
    } else {
        if (occupant(s, Rack) < 0) {
            say("Сначала установите стойку в эту ячейку.");
            return false;
        }
        p.y = t == Switch ? 1.4f : 1.75f;
    }
    if ((t == Desk || t == Rack) && fabsf(gPlayer.feet.x - p.x) < 1.4f &&
        fabsf(gPlayer.feet.z - p.z) < 1.0f) {
        say("Отойдите от места установки.");
        return false;
    }
    if (t == PC || t == Switch || t == Router) {
        std::string ident = (t == PC ? "pc" : t == Switch ? "sw" : "r") + std::to_string(gDevs.size() + 1);
        std::string label = (t == PC ? "PC-" : t == Switch ? "SW-" : "R-") + std::to_string(gDevs.size() + 1);
        dev = addDevice(ident.c_str(), label.c_str(),
                        t == PC       ? "pc"
                        : t == Switch ? "switch"
                                      : "router",
                        vadd(p, {0, .5f, 0}), {110, 200, 245, 255});
        gDevs[dev].body = t == PC ? p : vadd(p, {0, 0, .4f});
        machines.resize(gDevs.size());
        machines[dev].devId = ident;
        if (t == PC) {
            machines[dev].parts.fill(false);
            addPort(ident.c_str(), "eth0", vadd(p, {0, -.12f, .25f}), {0, 0, 1});
        } else if (t == Switch) {
            for (int i = 0; i < 8; i++)
                addPort(ident.c_str(), fmt("p%d", i + 1).c_str(), vadd(p, {-.3325f + .095f * i, 0, .55f}),
                        {0, 0, 1});
        } else {
            const char *ports[] = {"wan", "lan1", "lan2", "lan3"};
            for (int i = 0; i < 4; i++)
                addPort(ident.c_str(), ports[i], vadd(p, {-.21f + .14f * i, 0, .55f}), {0, 0, 1});
        }
    }
    if (t == Monitor)
        displays.push_back({p, -1, -1, false});
    furniture.push_back({t, p, dev});
    stock[t]--;
    say("Предмет размещён. Новые устройства нужно подключить.");
    refresh();
    return true;
}
void addRow(std::string label, std::string status, std::function<void()> action = {}, bool enabled = true) {
    rows.push_back({std::move(label), std::move(status), std::move(action), enabled});
}
std::string yes(bool b) { return b ? "Да" : "Нет"; }
std::string outletName(int i) { return i < 0 ? "Не подключено" : fmt("Розетка %d", i + 1); }
bool videoCompatible(int mi, int d) {
    return mi >= 0 && mi < (int)displays.size() && pc(d) &&
           vlen(vsub(displays[mi].pos, gDevs[d].body)) <= videoCableLimit;
}
bool videoAvailable(int mi, int d) {
    if (!videoCompatible(mi, d))
        return false;
    for (int i = 0; i < (int)displays.size(); i++)
        if (i != mi && displays[i].pc == d)
            return false;
    return true;
}
bool connectVideo(int mi, int d) {
    if (mi < 0 || mi >= (int)displays.size() || displays[mi].pc >= 0 || !videoAvailable(mi, d))
        return false;
    displays[mi].pc = d;
    return true;
}
int nextVideo(int mi, int selected) {
    for (int j = 1; j <= (int)gDevs.size(); j++) {
        int d = (std::max(-1, selected) + j) % gDevs.size();
        if (videoAvailable(mi, d))
            return d;
    }
    return -1;
}
void selectMonitor(int mi) {
    if (mi < 0 || mi >= (int)displays.size())
        return;
    chosenMonitor = mi;
    auto &m = displays[mi];
    monitorOutletChoice = nearestOutlet(m.pos, m.outlet);
    monitorPc = m.pc >= 0 ? m.pc : nextVideo(mi, -1);
}
void selectDevice(int d) {
    if (!valid(d))
        return;
    current = d;
    outletChoice = nearestOutlet(gDevs[d].body, machines[d].outlet);
    int nearest = chosenMonitor;
    float best = 1e6f;
    for (int i = 0; i < (int)displays.size(); i++) {
        float dist = vlen(vsub(displays[i].pos, gDevs[d].body));
        if (displays[i].pc == d) {
            nearest = i;
            break;
        }
        if (dist < best) {
            best = dist;
            nearest = i;
        }
    }
    selectMonitor(nearest);
}
void cycleDevice() {
    if (!gDevs.empty())
        selectDevice((current + 1) % gDevs.size());
}
void cycleOutlet() {
    if (valid(current))
        outletChoice = nextOutlet(gDevs[current].body, outletChoice, machines[current].outlet);
}
std::string rangeText(Vector3 p) {
    return fmt("%.1f м%s", groundDistance(gPlayer.feet, p),
               nearPosition(p) ? " / доступно" : " / подойдите ближе");
}
std::string outletText(Vector3 p, int n, int attached = -1) {
    return n < 0 ? "Нет свободной розетки в пределах кабеля"
                 : outletName(n) + fmt(" / %.1f м", vlen(vsub(p, outlets[n]))) +
                       (n == attached   ? " (подключена)"
                        : outletUsed(n) ? " (занята)"
                                        : " (свободна)");
}
std::string networkStatus(int d) {
    if (!workshopBooted(d))
        return "Выключено / нет загрузки";
    if (!workshopOnline(d))
        return "Нет сетевой карты";
    for (int p : gDevs[d].ports)
        if (portHasCable(p))
            return "Линк активен";
    return "Нет линка Ethernet";
}
std::string bootStatus(const Machine &m) {
    if (!postReady(m))
        return "POST: нет важных компонентов";
    if (!fullyBooted(m))
        return "POST готов / нет загрузочного диска";
    return "Комплект для загрузки готов";
}
void interactPart(int d, int i) {
    if (serviceDevice(d))
        togglePart(d, i);
}
void tryPlace(Item t, int s) {
    if (!nearPosition(location(s), placementReach)) {
        say("Подойдите к выбранной ячейке на плане.");
        return;
    }
    placeItem(t, s);
}
void buildRows() {
    rows.clear();
    if (mode == 1) {
        for (int i = 0; i < Count; i++)
            addRow(names[i], fmt("Заказано %d / в наличии %d   [+]", delivered[i], stock[i]),
                   [i] { order(i); });
    } else if (mode == 2) {
        int n = 0;
        for (int a : delivered)
            n += a;
        addRow("Забрать все заказы со стола", fmt("Ожидает %d", n), [] { collect(); });
        for (int i = 0; i < Count; i++)
            if (delivered[i])
                addRow(std::string("На столе: ") + names[i], std::to_string(delivered[i]), {}, false);
        addRow("Выбрать предмет для размещения",
               std::string(names[chosenItem]) + fmt(" / в наличии %d", stock[chosenItem]), [] {
                   for (int j = 1; j <= Count - PC; j++) {
                       int i = PC + (chosenItem - PC + j) % (Count - PC);
                       if (stock[i] > 0) {
                           chosenItem = i;
                           break;
                       }
                   }
               });
        const auto p = location(chosenSlot);
        addRow("Выбрать место установки", fmt("Ячейка %d / X %.0f Z %.1f", chosenSlot + 1, p.x, p.z),
               [] { chosenSlot = (chosenSlot + 1) % slotCount; });
        addRow("Установить предмет", names[chosenItem], [=] { tryPlace((Item)chosenItem, chosenSlot); });
        addRow("Инвентарь компонентов", "Детали устанавливаются во вкладке H", {}, false);
        for (int i = 0; i < Count; i++)
            if (stock[i])
                addRow(
                    names[i], std::to_string(stock[i]) + (i >= PC ? " / выбрать" : ""),
                    [i] {
                        if (i >= PC)
                            chosenItem = i;
                    },
                    i >= PC);
    } else if (mode == 3) {
        if (gDevs.empty())
            return;
        current = std::clamp(current, 0, (int)gDevs.size() - 1);
        const int d = current;
        auto &m = machines[d];
        addRow("Выбрать устройство", gDevs[d].label + "  [следующее]", [] { cycleDevice(); });
        addRow("Расстояние до устройства", rangeText(gDevs[d].body), {}, false);
        addRow("Сетевой статус", networkStatus(d), {}, false);
        addRow("Выбрать розетку", outletText(gDevs[d].body, outletChoice, m.outlet), [] { cycleOutlet(); });
        addRow("Кабель питания", outletName(m.outlet), [d] {
            if (!serviceDevice(d))
                return;
            if (machines[d].outlet >= 0)
                unplugMachine(d);
            else if (!plugMachine(d, outletChoice))
                say("Закройте корпус и выберите свободную розетку в пределах кабеля.");
            else
                outletChoice = nearestOutlet(gDevs[d].body, machines[d].outlet);
        });
        addRow("Кнопка питания", m.on ? "Вкл" : "Выкл", [d] {
            if (serviceDevice(d))
                setPower(d, !machines[d].on);
        });
        if (pc(d)) {
            addRow("Боковая крышка корпуса", m.panel ? "Открыта" : "Закрыта", [d] {
                if (!serviceDevice(d))
                    return;
                auto &a = machines[d];
                if (a.on || a.outlet >= 0)
                    say("Сначала выключите ПК и отсоедините питание.");
                else
                    a.panel = !a.panel;
            });
            addRow("POST: проверка компонентов", bootStatus(m), {}, false);
            for (int i = 0; i < partCount; i++)
                addRow(names[i],
                       std::string(m.parts[i] ? "Установлено" : "Отсутствует") + fmt(" / запас %d", stock[i]),
                       [d, i] { interactPart(d, i); });
        }
        if (!displays.empty()) {
            int mi = chosenMonitor;
            auto &mon = displays[mi];
            addRow("Выбрать монитор", fmt("Монитор %d", mi + 1),
                   [] { selectMonitor((chosenMonitor + 1) % displays.size()); });
            addRow("Расстояние до монитора", rangeText(mon.pos), {}, false);
            addRow("Монитор: выбрать розетку", outletText(mon.pos, monitorOutletChoice, mon.outlet), [mi] {
                monitorOutletChoice = nextOutlet(displays[mi].pos, monitorOutletChoice, displays[mi].outlet);
            });
            addRow("Монитор: кабель питания", outletName(mon.outlet), [mi] {
                if (!serviceDisplay(mi))
                    return;
                if (displays[mi].outlet >= 0)
                    unplugDisplay(mi);
                else if (!plugDisplay(mi, monitorOutletChoice))
                    say("Выберите свободную розетку в пределах кабеля.");
                else
                    monitorOutletChoice = nearestOutlet(displays[mi].pos, displays[mi].outlet);
            });
            addRow("Монитор: кнопка питания", mon.on ? "Вкл" : "Выкл", [mi] {
                if (!serviceDisplay(mi))
                    return;
                if (displays[mi].outlet < 0)
                    say("Сначала подключите питание.");
                else
                    displays[mi].on = !displays[mi].on;
            });
            addRow("Монитор: выбрать источник HDMI/DP",
                   pc(monitorPc) ? gDevs[monitorPc].label : "Нет доступного выхода рядом",
                   [mi] { monitorPc = nextVideo(mi, monitorPc); });
            addRow("Монитор: видеокабель", valid(mon.pc) ? gDevs[mon.pc].label : "Не подключён", [mi] {
                if (!serviceDisplay(mi))
                    return;
                if (displays[mi].pc >= 0) {
                    displays[mi].pc = -1;
                    return;
                }
                if (!connectVideo(mi, monitorPc))
                    say("Нет свободного видеовыхода в пределах кабеля HDMI/DP.");
            });
            addRow("Монитор: изображение",
                   workshopDisplayOnline(mi)
                       ? (workshopDisplayBooted(mi) ? "Есть видео ОС" : "BIOS / нет загрузки")
                       : "Нет сигнала",
                   {}, false);
        }
    }
}
void setMode(int m) {
    if (mode == m)
        m = 0;
    if (!mode && m)
        EnableCursor();
    if (m == 3) {
        int nearest = 0;
        float best = 1e6f;
        for (int i = 0; i < (int)gDevs.size(); i++) {
            float d = groundDistance(gPlayer.feet, gDevs[i].body);
            if (d < best) {
                nearest = i;
                best = d;
            }
        }
        selectDevice(valid(gHoverDev) && nearPosition(gDevs[gHoverDev].body) ? gHoverDev : nearest);
    }
    if (m == 2) {
        float best = 1e6f;
        for (int i = 0; i < slotCount; i++) {
            float d = groundDistance(gPlayer.feet, slots[i]);
            if (d < best) {
                chosenSlot = i;
                best = d;
            }
        }
    }
    if (mode && !m) {
        DisableCursor();
        playerSuppressLook(.15);
    }
    mode = m;
    selected = scroll = 0;
    note.clear();
}
void boundsCollision(float &x, float &z, float a, float b, float c, float d) {
    a -= PLR_R;
    b -= PLR_R;
    c += PLR_R;
    d += PLR_R;
    if (x > a && x < c && z > b && z < d) {
        float dl = x - a, dr = c - x, dn = z - b, df = d - z, m = std::min({dl, dr, dn, df});
        if (m == dl)
            x = a;
        else if (m == dr)
            x = c;
        else if (m == dn)
            z = b;
        else
            z = d;
    }
}
void drawDesk(Vector3 p) {
    DrawCube({p.x, .78f, p.z}, 2.1f, .07f, 1.15f, wood);
    for (float dx : {-.94f, .94f})
        for (float dz : {-.46f, .46f})
            DrawCube({p.x + dx, .37f, p.z + dz}, .08f, .74f, .08f, metal);
}
void drawMonitor(Vector3 p, bool on, bool booted, Color light) {
    DrawCube(p, .76f, .48f, .07f, metal);
    DrawCube(vadd(p, {0, 0, .045f}), .69f, .40f, .012f,
             on ? (booted ? Color{23, 60, 92, 255} : Color{61, 43, 20, 255}) : Color{12, 14, 20, 255});
    if (on)
        for (int i = 0; i < 4; i++)
            DrawCube(vadd(p, {-.08f, .12f - i * .065f, .052f}), .40f - i * .055f, .018f, .006f, NC_CYAN);
    DrawCube(vadd(p, {0, -.37f, 0}), .08f, .28f, .08f, metal);
    DrawCube(vadd(p, {0, -.50f, 0}), .35f, .03f, .20f, metal);
    DrawCube(vadd(p, {.31f, -.21f, .047f}), .025f, .012f, .008f, light);
}
void drawTower(Vector3 p, int d) {
    DrawCube(p, .27f, .52f, .49f, metal);
    DrawCube(vadd(p, {0, .15f, .254f}), .035f, .025f, .012f, workshopPowerLight(d));
    if (machines[d].panel) {
        DrawCube(vadd(p, {.145f, 0, 0}), .013f, .46f, .43f, {18, 28, 30, 255});
        for (int i = 0; i < 7; i++)
            if (machines[d].parts[i])
                DrawCube(vadd(p, {.155f, -.19f + i * .055f, 0}), .02f, .041f, .30f, CABLE_PALETTE[i]);
    }
}
} // namespace

void workshopReset() {
    mode = 0;
    selected = scroll = current = chosenMonitor = chosenSlot = 0;
    outletChoice = monitorOutletChoice = monitorPc = -1;
    chosenItem = Desk;
    note.clear();
    furniture.clear();
    displays.clear();
    outlets.clear();
    stock.fill(0);
    delivered.fill(0);
    machines.assign(gDevs.size(), {});
    for (auto &d : gDevs) {
        Vector3 p = d.body;
        outlets.push_back({p.x, .20f, p.z - .32f});
    }
    displays.push_back({{-4.78f, 1.31f, -3.83f}, -1, findDevice("pc1"), true});
    displays.push_back({{4.78f, 1.31f, -3.83f}, -1, findDevice("pc2"), true});
    for (auto &m : displays)
        outlets.push_back({m.pos.x, .2f, m.pos.z - .32f});
    for (int i = 0; i < slotCount; i++) {
        Vector3 p = slots[i];
        for (int j = 0; j < 4; j++)
            outlets.push_back({p.x - .72f + j * .48f, .12f, p.z - .72f});
    }
    for (int d = 0; d < (int)machines.size(); d++) {
        machines[d].devId = gDevs[d].id;
        machines[d].outlet = d;
        machines[d].on = true;
        machines[d].parts.fill(true);
    }
    for (int i = 0; i < (int)displays.size(); i++)
        displays[i].outlet = (int)machines.size() + i;
}
bool workshopBooted(int d) {
    if (!valid(d))
        return false;
    if (d >= (int)machines.size() || machines[d].devId != gDevs[d].id)
        return true;
    auto &m = machines[d];
    return m.on && m.outlet >= 0 && (!pc(d) || fullyBooted(m));
}
bool workshopOnline(int d) {
    if (!workshopBooted(d))
        return false;
    return !pc(d) || d >= (int)machines.size() || machines[d].devId != gDevs[d].id || machines[d].parts[NIC];
}
bool workshopDisplayOnline(int i) {
    if (i < 0 || i >= (int)displays.size())
        return false;
    auto &m = displays[i];
    if (!m.on || m.outlet < 0 || !pc(m.pc))
        return false;
    if (m.pc >= (int)machines.size())
        return false;
    const auto &machine = machines[m.pc];
    return machine.on && machine.outlet >= 0 && postReady(machine);
}
bool workshopDisplayBooted(int i) { return workshopDisplayOnline(i) && workshopBooted(displays[i].pc); }
Color workshopPowerLight(int d) {
    if (!valid(d) || d >= (int)machines.size() || machines[d].outlet < 0 || !machines[d].on)
        return Shade(NC_DIM, .30f);
    return workshopBooted(d) ? NC_GREEN : NC_AMBER;
}
Color workshopMonitorLight(int i) {
    if (i < 0 || i >= (int)displays.size() || displays[i].outlet < 0 || !displays[i].on)
        return Shade(NC_DIM, .30f);
    return workshopDisplayOnline(i) ? NC_GREEN : NC_AMBER;
}
bool workshopIsOpen() { return mode != 0; }
void workshopOpenView(const std::string &view) {
    int m = view == "shop" ? 1 : view == "delivery" ? 2 : view == "hardware" ? 3 : 0;
    if (m && mode != m)
        setMode(m);
}
namespace {
struct PartZone {
    int part;
    float x, y, w, h;
    const char *label;
};
const PartZone partZones[] = {
    {Board, .04f, .02f, .92f, .12f, "BOARD"},   {CPU, .10f, .20f, .30f, .16f, "CPU"},
    {Cooler, .10f, .39f, .30f, .13f, "COOLER"}, {RAM, .64f, .20f, .26f, .32f, "RAM"},
    {NIC, .10f, .56f, .80f, .12f, "NIC"},       {SSD, .10f, .75f, .30f, .19f, "SSD"},
    {PSU, .59f, .75f, .31f, .19f, "PSU"}};
const int connectorParts[] = {ATX, CPUCable, SATAData, SATAPower, FanCable};
const char *connectorLabels[] = {"ATX", "EPS", "SATA-D", "SATA-P", "FAN"};
Rectangle boardRect(float x, float y, float width, float height) {
    return {x + 20, y + 65, width - 40, height - 165};
}
Rectangle zoneRect(Rectangle b, PartZone p) {
    return {b.x + b.width * p.x, b.y + b.height * p.y, b.width * p.w, b.height * p.h};
}
Rectangle connectorRect(Rectangle b, int i) {
    const float w = (b.width - 8) / 3;
    return {b.x + (i % 3) * (w + 4), b.y + b.height + 6 + (i / 3) * 24, w, 21};
}
Rectangle mapRect(float x, float y, float w, float h) { return {x + 20, y + 62, w - 40, h - 105}; }
Vector2 toMap(Rectangle r, Vector3 p) {
    return {r.x + (p.x + ROOM_HX) / (2 * ROOM_HX) * r.width,
            r.y + (p.z + ROOM_HZ) / (2 * ROOM_HZ) * r.height};
}
void handleSchematicClick(Vector2 mouse, float x, float y, float width, float height) {
    if (mode == 3 && pc(current)) {
        Rectangle b = boardRect(x, y, width, height);
        for (auto p : partZones)
            if (CheckCollisionPointRec(mouse, zoneRect(b, p))) {
                interactPart(current, p.part);
                return;
            }
        for (int i = 0; i < 5; i++)
            if (CheckCollisionPointRec(mouse, connectorRect(b, i))) {
                interactPart(current, connectorParts[i]);
                return;
            }
    } else if (mode == 2) {
        Rectangle b = mapRect(x, y, width, height);
        for (int i = 0; i < slotCount; i++) {
            Vector2 p = toMap(b, slots[i]);
            if (CheckCollisionPointRec(mouse, {p.x - 13, p.y - 12, 26, 24})) {
                chosenSlot = i;
                say(fmt("Выбрана ячейка %d.", i + 1));
                return;
            }
        }
    }
}
struct WorkshopLayout {
    float x, listWidth, diagramWidth;
};
WorkshopLayout workshopLayout(int width) {
    const bool dual = width >= 1200;
    const float span = std::min(float(width - 40), dual ? 1400.f : 1000.f);
    const float diagram = dual ? std::min(360.f, span * .26f) : 0.f;
    return {(width - span) * .5f, span - (dual ? diagram + 20.f : 0.f), diagram};
}
} // namespace
void workshopUpdate() {
    if (IsKeyPressed(KEY_H)) {
        setMode(3);
        return;
    }
    if (IsKeyPressed(KEY_O)) {
        setMode(1);
        return;
    }
    if (IsKeyPressed(KEY_T)) {
        setMode(2);
        return;
    }
    if (!mode)
        return;
    if (IsKeyPressed(KEY_ESCAPE)) {
        setMode(mode);
        return;
    }
    buildRows();
    if (rows.empty())
        return;
    int h = GetScreenHeight(), w = GetScreenWidth();
    const auto layout = workshopLayout(w);
    const float x = layout.x, y = 100.f;
    int visible = std::max(3, (h - 205) / 37);
    selected = std::clamp(selected, 0, (int)rows.size() - 1);
    if (IsKeyPressed(KEY_DOWN))
        selected = std::min((int)rows.size() - 1, selected + 1);
    if (IsKeyPressed(KEY_UP))
        selected = std::max(0, selected - 1);
    int wheel = (int)GetMouseWheelMove();
    if (wheel)
        scroll = std::clamp(scroll - wheel * 3, 0, std::max(0, (int)rows.size() - visible));
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_UP)) {
        if (selected < scroll)
            scroll = selected;
        if (selected >= scroll + visible)
            scroll = selected - visible + 1;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        auto m = GetMousePosition();
        if (m.x >= x && m.x <= x + layout.listWidth && m.y >= y && m.y < y + 37 * visible) {
            int i = scroll + int((m.y - y) / 37);
            if (i < (int)rows.size()) {
                selected = i;
                if (rows[i].action && rows[i].enabled)
                    rows[i].action();
            }
        } else if (layout.diagramWidth > 0)
            handleSchematicClick(m, x + layout.listWidth + 20, y, layout.diagramWidth,
                                 std::min(500.f, float(h - 205)));
    }
    if (IsKeyPressed(KEY_ENTER) && rows[selected].action && rows[selected].enabled)
        rows[selected].action();
}
void drawWorkshopSchematic(float x, float y, float width, float height) {
    DrawRectangleRec({x, y, width, height}, {12, 22, 32, 255});
    DrawRectangleLinesEx({x, y, width, height}, 1.5f, {70, 100, 122, 255});
    if (mode == 3 && pc(current) && current < (int)machines.size()) {
        auto &m = machines[current];
        DrawStr(gFontBold, 19, "Схема системного блока", x + 14, y + 16, NC_WHITE);
        DrawStr(gFontReg, 14, m.panel ? "Крышка открыта" : "Крышка закрыта", x + 14, y + 44,
                m.panel ? NC_GREEN : NC_DIM);
        Rectangle board = boardRect(x, y, width, height);
        DrawRectangleRec(board, m.parts[Board] ? Color{30, 71, 62, 255} : Color{32, 38, 47, 255});
        DrawRectangleLinesEx(board, 2, NC_DIM);
        Color off{44, 52, 61, 255};
        auto wire = [&](int i, Vector2 a, Vector2 b) {
            if (m.parts[i])
                DrawLineEx({board.x + a.x * board.width, board.y + a.y * board.height},
                           {board.x + b.x * board.width, board.y + b.y * board.height}, 3,
                           CABLE_PALETTE[(i + 2) % 7]);
        };
        wire(ATX, {.74f, .75f}, {.93f, .52f});
        wire(CPUCable, {.74f, .75f}, {.42f, .29f});
        wire(SATAData, {.08f, .52f}, {.24f, .75f});
        wire(SATAPower, {.59f, .84f}, {.4f, .84f});
        wire(FanCable, {.25f, .52f}, {.47f, .44f});
        for (auto p : partZones) {
            Rectangle r = zoneRect(board, p);
            bool installed = m.parts[p.part];
            bool hovering = CheckCollisionPointRec(GetMousePosition(), r);
            DrawRectangleRec(r, installed ? CABLE_PALETTE[p.part % 7] : off);
            DrawRectangleLinesEx(r, hovering ? 2 : 1, hovering ? NC_WHITE : NC_DIM);
            DrawStr(gFontBold, 11, p.label, r.x + 4, r.y + 4, installed ? Color{12, 18, 24, 255} : NC_DIM);
        }
        for (int i = 0; i < 5; i++) {
            Rectangle r = connectorRect(board, i);
            bool connected = m.parts[connectorParts[i]];
            bool hovering = CheckCollisionPointRec(GetMousePosition(), r);
            DrawRectangleRec(r, connected ? CABLE_PALETTE[(connectorParts[i] + 2) % 7] : off);
            DrawRectangleLinesEx(r, hovering ? 2 : 1, hovering ? NC_WHITE : NC_DIM);
            DrawStr(gFontBold, 11, connectorLabels[i], r.x + 4, r.y + 3,
                    connected ? Color{12, 18, 24, 255} : NC_DIM);
        }
        DrawStr(gFontReg, 13, "Щелчок по детали или кабелю", x + 14, y + height - 45, NC_DIM);
        DrawStr(gFontReg, 15,
                m.on && m.outlet >= 0
                    ? (postReady(m) ? (fullyBooted(m) ? "POST/загрузка: успешно" : "POST: успешно / нет ОС")
                                    : "POST: не пройден")
                    : "Питание выключено",
                x + 14, y + height - 35, NC_DIM);
    } else {
        DrawStr(gFontBold, 19, "План мастерской", x + 14, y + 16, NC_WHITE);
        Rectangle mr = mapRect(x, y, width, height);
        DrawRectangleLinesEx(mr, 2, NC_DIM);
        auto mx = [&](float v) { return toMap(mr, {v, 0, 0}).x; };
        auto mz = [&](float v) { return toMap(mr, {0, 0, v}).y; };
        for (int i = 0; i < slotCount; i++) {
            Vector3 p = slots[i];
            Color color = i == chosenSlot ? NC_AMBER : NC_DIM;
            DrawRectangleLinesEx({mx(p.x) - 11, mz(p.z) - 10, 22, 20}, 2, color);
            if (mode == 2 && nearPosition(p, placementReach))
                DrawCircle((int)mx(p.x) + 8, (int)mz(p.z) - 7, 2, NC_GREEN);
            DrawStr(gFontBold, 12, std::to_string(i + 1), mx(p.x) - 4, mz(p.z) - 8, color);
        }
        for (auto &f : furniture)
            DrawCircle((int)mx(f.pos.x), (int)mz(f.pos.z), 4, NC_GREEN);
        DrawCircle((int)mx(deliveryPos.x), (int)mz(deliveryPos.z), 6, NC_AMBER);
        DrawCircle((int)mx(gPlayer.feet.x), (int)mz(gPlayer.feet.z), 5, NC_CYAN);
        DrawStr(gFontReg, 13, "Жёлтый: доставка   Голубой: вы", x + 14, y + height - 28, NC_DIM);
    }
}
void workshopDrawOverlay() {
    if (!mode)
        return;
    buildRows();
    int h = GetScreenHeight(), w = GetScreenWidth();
    const auto layout = workshopLayout(w);
    const float x = layout.x, width = layout.listWidth, y = 100.f;
    int visible = std::max(3, (h - 205) / 37);
    scroll = std::clamp(scroll, 0, std::max(0, (int)rows.size() - visible));
    DrawRectangle(0, 0, w, h, {5, 9, 16, 245});
    DrawStr(gFontBold, 30,
            mode == 1   ? "Магазин комплектующих"
            : mode == 2 ? "Доставка и размещение"
                        : "Обслуживание оборудования",
            x, 24, NC_WHITE);
    DrawStr(gFontReg, 17, "H: оборудование   O: магазин   T: доставка   Esc: закрыть", x, 64, NC_DIM);
    for (int i = scroll; i < (int)rows.size() && i < scroll + visible; i++) {
        auto &r = rows[i];
        float ry = y + (i - scroll) * 37;
        DrawRectangleRec({x, ry, width, 33}, i == selected ? Color{40, 64, 88, 255} : Color{21, 30, 44, 255});
        DrawStr(gFontReg, 17, r.label, x + 12, ry + 7, r.enabled ? NC_WHITE : NC_DIM);
        auto tw = MeasureStr(gFontReg, 15, r.status);
        DrawStr(gFontReg, 15, r.status, x + width - 12 - tw.x, ry + 9, r.enabled ? NC_CYAN : NC_DIM);
    }
    if (layout.diagramWidth > 0)
        drawWorkshopSchematic(x + width + 20, 100, layout.diagramWidth, std::min(500.f, float(h - 205)));
    DrawStr(gFontReg, 16, "Стрелки/колесо, Enter или щелчок — выбрать действие", x, h - 86, NC_DIM);
    DrawStr(gFontReg, 17, note, x, h - 55, NC_AMBER);
}
void workshopDrawWorld() {
    // Conservative behind-camera rejection only; long cables crossing the view remain visible.
    const Vector3 eye = playerCamera().position, fwd = playerForward();
    auto visible = [&](Vector3 p, float radius) { return vdot(vsub(p, eye), fwd) >= -radius; };
    auto drawWire = [&](Vector3 a, Vector3 b, Color c) {
        if (visible(a, 1.f) || visible(b, 1.f))
            worldDrawCable(a, b, c);
    };
    if (visible(deliveryPos, 1.8f)) {
        drawDesk(deliveryPos);
        int n = 0;
        for (int count : delivered)
            n += count;
        for (int i = 0; i < std::min(16, n); i++)
            DrawCube({deliveryPos.x - .75f + (i % 5) * .37f, .91f + (i / 10) * .18f,
                      deliveryPos.z - .3f + ((i / 5) % 2) * .40f},
                     .31f, .18f, .31f, {181, 133, 78, 255});
    }
    for (auto &p : outlets) {
        if (!visible(p, .2f))
            continue;
        DrawCube(p, .20f, .14f, .10f, wallPlug);
        DrawCube(vadd(p, {0, 0, .058f}), .11f, .085f, .006f, metal);
    }
    for (int i = 0; i < (int)machines.size(); i++) {
        auto &m = machines[i];
        if (m.outlet >= 0 && valid(i))
            drawWire(vadd(gDevs[i].body, {0, -.08f, -.08f}), outlets[m.outlet], {36, 28, 26, 255});
        if (pc(i) && m.panel && visible(gDevs[i].body, .7f)) {
            Vector3 p = gDevs[i].body;
            DrawCube(vadd(p, {.16f, 0, 0}), .02f, .45f, .40f, {12, 30, 35, 255});
            for (int j = 0; j < partCount; j++)
                if (m.parts[j])
                    DrawCube(vadd(p, {.18f, -.19f + (j % 7) * .055f, (j < 7 ? -.10f : .12f)}), .022f, .04f,
                             .14f, CABLE_PALETTE[j % 7]);
        }
    }
    for (int i = 0; i < (int)displays.size(); i++) {
        auto &m = displays[i];
        if (m.outlet >= 0)
            drawWire(vadd(m.pos, {0, -.2f, 0}), outlets[m.outlet], {40, 32, 28, 255});
        if (pc(m.pc))
            drawWire(vadd(m.pos, {.1f, -.12f, 0}), gDevs[m.pc].body, {74, 84, 108, 255});
        if (i >= 2 && visible(m.pos, .7f))
            drawMonitor(m.pos, workshopDisplayOnline(i), workshopDisplayBooted(i), workshopMonitorLight(i));
    }
    for (auto &f : furniture) {
        if (!visible(f.pos, 2.4f))
            continue;
        if (f.type == Desk)
            drawDesk(f.pos);
        else if (f.type == Rack) {
            DrawCube({f.pos.x, 1, f.pos.z}, 1.05f, 2.f, .76f, metal);
            DrawCube({f.pos.x, 1, f.pos.z + .39f}, .89f, 1.8f, .04f, {17, 23, 31, 255});
            for (int j = 0; j < 8; j++)
                DrawCube({f.pos.x, .2f + j * .22f, f.pos.z + .42f}, .86f, .03f, .04f, {70, 82, 94, 255});
        } else if (f.type == PC)
            drawTower(f.pos, f.dev);
        else if (f.type == Switch || f.type == Router) {
            DrawCube(vadd(f.pos, {0, 0, .4f}), 1.f, .17f, .27f, {40, 49, 60, 255});
            DrawCube(vadd(f.pos, {-.46f, .03f, .54f}), .03f, .025f, .01f, workshopPowerLight(f.dev));
        }
    }
}
void workshopResolveCollisions(float &x, float &z) {
    boundsCollision(x, z, deliveryPos.x - 1.1f, deliveryPos.z - .6f, deliveryPos.x + 1.1f,
                    deliveryPos.z + .6f);
    for (auto &f : furniture) {
        if (f.type == Desk)
            boundsCollision(x, z, f.pos.x - 1.06f, f.pos.z - .6f, f.pos.x + 1.06f, f.pos.z + .6f);
        else if (f.type == Rack)
            boundsCollision(x, z, f.pos.x - .55f, f.pos.z - .4f, f.pos.x + .55f, f.pos.z + .4f);
    }
}
int workshopTests() {
    buildScene();
    int errors = 0;
    auto check = [&](bool ok, const char *name) {
        printf("%s workshop: %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok)
            errors++;
    };
    const int d = findDevice("pc1"), p = findPort("pc1", "eth0");
    check(d >= 0 && workshopOnline(d) && workshopDisplayOnline(0), "initial power/display");
    unplugMachine(d);
    check(!workshopOnline(d) && !workshopDisplayOnline(0) && !portAdminUp(p),
          "unplug power disables network and display");
    machines[d].panel = true;
    togglePart(d, NIC);
    check(!machines[d].parts[NIC] && stock[NIC] == 1, "remove NIC with case open and power removed");
    togglePart(d, NIC);
    check(machines[d].parts[NIC] && stock[NIC] == 0, "reinstall NIC from inventory");
    check(!plugMachine(d, d), "live mains cannot be attached to open service case");
    machines[d].panel = false;
    check(!plugMachine(d, displays[0].outlet), "reject occupied outlet");
    check(!plugMachine(d, (int)outlets.size() - 1), "AC cable cannot cross entire room");
    check(plugMachine(d, d), "connect compatible outlet");
    setPower(d, true);
    check(workshopOnline(d), "restore network from physical power");
    order(Desk);
    order(PC);
    auto old = gPlayer.feet;
    gPlayer.feet = {0, 0, 2.3f};
    collect();
    check(stock[Desk] == 1 && stock[PC] == 1 && delivered[Desk] == 0, "order and collect delivery");
    check(!placeItem(PC, 0) && placeItem(Desk, 0) && placeItem(PC, 0), "placement requires desk");
    check(!workshopOnline((int)gDevs.size() - 1) && !gDevs.back().ports.empty(),
          "new PC is unpowered and enrolled in network");
    gPlayer.feet = old;
    int newDev = (int)gDevs.size() - 1;
    int so = 10;
    while (so < (int)outlets.size() && outletUsed(so))
        ++so;
    check(plugMachine(newDev, so), "placed PC has a power socket");
    setPower(newDev, true);
    check(!workshopOnline(newDev), "empty PC fails POST");
    order(RAM);
    std::ostringstream saved;
    workshopWrite(saved);
    std::istringstream input(saved.str());
    std::string line;
    buildScene();
    while (std::getline(input, line))
        workshopRead(line);
    check((int)gDevs.size() == newDev + 1 && machines[newDev].outlet == so && delivered[RAM] == 1,
          "save and restore ordered items, furniture and power");
    check(workshopDisplayReady(findDevice("pc1")), "save and restore connected monitor");
    const int pc1 = findDevice("pc1");
    unplugMachine(pc1);
    machines[pc1].panel = true;
    togglePart(pc1, SATAData);
    check(!machines[pc1].parts[SATAData] && machines[pc1].parts[SATAPower],
          "SATA data and power are independent");
    togglePart(pc1, SATAData);
    togglePart(pc1, NIC);
    machines[pc1].panel = false;
    plugMachine(pc1, pc1);
    setPower(pc1, true);
    check(workshopDisplayReady(pc1) && !workshopOnline(pc1),
          "PC without NIC still displays but has no network");
    unplugMachine(pc1);
    machines[pc1].panel = true;
    togglePart(pc1, SATAData);
    machines[pc1].panel = false;
    plugMachine(pc1, pc1);
    setPower(pc1, true);
    check(workshopDisplayReady(pc1) && !workshopBooted(pc1),
          "POST/video available without bootable disk; OS remains unavailable");
    buildScene();
    // End-to-end workshop-to-Ethernet flow; no real sockets are touched.
    for (int i = 0; i < partCount; ++i)
        order(i);
    for (Item item : {Desk, PC, Monitor, Rack, Rack, Switch, Switch})
        order(item);
    const Vector3 testPose = gPlayer.feet;
    gPlayer.feet = {0, 0, -1};
    check(!serviceDevice(findDevice("pc1")), "remote maintenance is refused");
    collect();
    check(stock[PC] == 0 && delivered[PC] == 1, "delivery pickup refused from across the room");
    gPlayer.feet = {0, 0, 2.3f};
    collect();
    tryPlace(Desk, 0);
    check(occupant(0, Desk) < 0, "remote placement denied");
    check(placeItem(Rack, 1) && placeItem(Switch, 1) && !placeItem(Switch, 1) && !placeItem(Rack, 1),
          "rack requires a free placement and unique equipment slot");
    const bool placed = placeItem(Desk, 0) && placeItem(PC, 0) && placeItem(Monitor, 0);
    check(placed, "new empty PC and monitor delivered and installed on desk");
    if (placed) {
        const int built = (int)gDevs.size() - 1;
        const int mon = (int)displays.size() - 1;
        const std::string id = gDevs[built].id;
        machines[built].panel = true;
        togglePart(built, CPU);
        check(!machines[built].parts[CPU] && stock[CPU] == 1, "CPU cannot install without a board");
        for (int i : {Board, CPU, Cooler, RAM, SSD, PSU, NIC, ATX, CPUCable, SATAData, SATAPower, FanCable})
            togglePart(built, i);
        check(fullyBooted(machines[built]) && machines[built].parts[NIC] && stock[SATAData] == 0 &&
                  stock[SATAPower] == 0,
              "assemble entire PC with all purchased components and both SATA cables");
        machines[built].panel = false;
        int ac = 0;
        while (ac < (int)outlets.size() && outletUsed(ac))
            ++ac;
        const bool powered = plugMachine(built, ac);
        int mac = ac + 1;
        while (mac < (int)outlets.size() && outletUsed(mac))
            ++mac;
        const bool monPowered = plugDisplay(mon, mac);
        check(!connectVideo(mon, findDevice("pc2")), "video output outside cable reach rejected");
        const bool video = connectVideo(mon, built);
        displays[mon].on = monPowered;
        setPower(built, true);
        check(powered && monPowered && video && workshopBooted(built) && workshopDisplayReady(built),
              "new PC boots and drives connected, independently powered monitor");
        int pn = findPort(id.c_str(), "eth0");
        const bool wired =
            connectByName("sw1", "p3", "r1", "lan1") && connectByName(id.c_str(), "eth0", "sw1", "p4");
        std::vector<NetLine> lines;
        const bool wantsDhcp = applyDhcp(built, pn, true, lines);
        const uint32_t gate = ipMake(192, 168, 10, 1);
        check(wired && wantsDhcp && portHasDhcpLease(pn) && ipTrace(built, gate).ok,
              "new PC obtains DHCP lease and pings router through existing switch");
        check(configSave(gConfigPath) && configLoad(gConfigPath),
              "save/load complete dynamically expanded scene");
        const int loaded = findDevice(id.c_str());
        const int loadedPort = findPort(id.c_str(), "eth0");
        check(loaded >= 0 && workshopOnline(loaded) && workshopDisplayReady(loaded) &&
                  portHasDhcpLease(loadedPort) && ipTrace(loaded, gate).ok,
              "reloaded dynamic PC retains working monitor, power, Ethernet and DHCP");
    }
    gPlayer.feet = testPose;
    buildScene();
    return errors;
}

bool workshopDisplayReady(int d) {
    if (!pc(d))
        return workshopOnline(d);
    for (int i = 0; i < (int)displays.size(); ++i)
        if (displays[i].pc == d && workshopDisplayOnline(i))
            return true;
    return false;
}
void workshopWrite(std::ostream &out) {
    out << "workshop_version 1\n";
    for (auto &f : furniture) {
        for (int i = 0; i < slotCount; i++)
            if (fabsf(f.pos.x - slots[i].x) < .8f && fabsf(f.pos.z - slots[i].z) < .8f) {
                out << "workshop_furniture " << int(f.type) << ' ' << i << '\n';
                break;
            }
    }
    for (int i = 0; i < Count; i++)
        out << "workshop_stock " << i << ' ' << stock[i] << "\nworkshop_delivery " << i << ' ' << delivered[i]
            << '\n';
    for (int i = 0; i < (int)machines.size(); i++) {
        auto &m = machines[i];
        out << "workshop_machine " << i << ' ' << m.outlet << ' ' << m.on << ' ' << m.panel;
        for (bool b : m.parts)
            out << ' ' << b;
        out << '\n';
    }
    for (int i = 0; i < (int)displays.size(); i++) {
        auto &m = displays[i];
        out << "workshop_monitor " << i << ' ' << m.outlet << ' ' << m.pc << ' ' << m.on << '\n';
    }
}
bool workshopRead(const std::string &line) {
    if (line.size() > 2048)
        return false;
    std::istringstream in(line);
    std::string key;
    in >> key;
    int index = 0, value = 0;
    if (key == "workshop_version") {
        if (in >> value && value == 1) {
            for (auto &m : machines) {
                m.outlet = -1;
                m.on = false;
            }
            for (auto &m : displays) {
                m.outlet = -1;
                m.pc = -1;
                m.on = false;
            }
        }
    } else if (key == "workshop_furniture") {
        if (in >> index >> value && index >= PC && index < Count && value >= 0 && value < slotCount) {
            int old = stock[index];
            stock[index]++;
            Vector3 feet = gPlayer.feet;
            gPlayer.feet = {0, 0, 0};
            placeItem((Item)index, value);
            gPlayer.feet = feet;
            stock[index] = old;
        }
    } else if (key == "workshop_stock" || key == "workshop_delivery") {
        if (in >> index >> value && index >= 0 && index < Count && value >= 0 && value <= maxStock * 2)
            (key == "workshop_stock" ? stock : delivered)[index] = value;
    } else if (key == "workshop_machine") {
        int outlet, on, panel;
        if (in >> index >> outlet >> on >> panel && index >= 0 && index < (int)machines.size() &&
            outlet >= -1 && outlet < (int)outlets.size() && (on == 0 || on == 1) &&
            (panel == 0 || panel == 1)) {
            Machine m;
            m.devId = gDevs[index].id;
            bool ok = true;
            m.outlet = outlet;
            m.on = on && outlet >= 0;
            m.panel = panel;
            for (int i = 0; i < partCount; ++i) {
                int bit;
                if (!(in >> bit) || (bit != 0 && bit != 1)) {
                    ok = false;
                    break;
                }
                m.parts[i] = bit;
            }
            if (ok &&
                (outlet < 0 || (compatibleAC(gDevs[index].body, outlet) &&
                                (!outletUsed(outlet) || machines[index].outlet == outlet))) &&
                !(m.panel && outlet >= 0))
                machines[index] = m;
        }
    } else if (key == "workshop_monitor") {
        int outlet, d, on;
        if (in >> index >> outlet >> d >> on && index >= 0 && index < (int)displays.size() && outlet >= -1 &&
            outlet < (int)outlets.size() && (d == -1 || pc(d)) && (on == 0 || on == 1)) {
            bool used = false;
            for (int i = 0; i < (int)displays.size(); i++)
                if (i != index && d >= 0 && displays[i].pc == d)
                    used = true;
            if (!used && (d == -1 || videoCompatible(index, d)) &&
                (outlet < 0 || (compatibleAC(displays[index].pos, outlet) &&
                                (!outletUsed(outlet) || displays[index].outlet == outlet))))
                displays[index].outlet = outlet, displays[index].pc = d,
                displays[index].on = on && outlet >= 0;
        }
    } else
        return false;
    note.clear();
    return true;
}
