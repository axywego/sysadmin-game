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
    outletChoice = 0, monitorPc = 0;
std::string note;
const Vector3 deliveryPos{0, 0.83f, 4.35f};
const Color wallPlug{225, 221, 214, 255};
const Color metal{46, 52, 66, 255}, wood{145, 102, 65, 255};
const int maxStock = 100;
const Vector3 slots[] = {{-10.0f, 0, -3.6f}, {-10.0f, 0, -0.6f}, {-10.0f, 0, 2.4f},
                         {10.0f, 0, -3.6f},  {10.0f, 0, -0.6f},  {10.0f, 0, 2.4f},
                         {-6.0f, 0, 4.3f},   {-3.0f, 0, 4.3f},   {3.0f, 0, 4.3f}};
constexpr int slotCount = sizeof(slots) / sizeof(slots[0]);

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
void refresh() { dhcpRefreshAll(); }
void say(std::string text) { note = std::move(text); }
void setPower(int d, bool on) {
    if (!valid(d) || d >= (int)machines.size())
        return;
    auto &m = machines[d];
    if (on && m.outlet < 0) {
        say("Сначала подключите питание.");
        return;
    }
    m.on = on;
    refresh();
}
bool fullyBooted(const Machine &m) {
    for (int i = 0; i < partCount; ++i)
        if (i != NIC && !m.parts[i])
            return false;
    return true;
}
bool plugMachine(int d, int n) {
    if (!valid(d) || d >= (int)machines.size() || n < 0 || n >= (int)outlets.size() || outletUsed(n) ||
        machines[d].outlet >= 0)
        return false;
    machines[d].outlet = n;
    refresh();
    return true;
}
bool plugDisplay(int d, int n) {
    if (d < 0 || d >= (int)displays.size() || n < 0 || n >= (int)outlets.size() || outletUsed(n) ||
        displays[d].outlet >= 0)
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
void cycleDevice() {
    if (gDevs.empty())
        return;
    current = (current + 1) % (int)gDevs.size();
}
void cycleOutlet() {
    if (!outlets.empty())
        outletChoice = (outletChoice + 1) % (int)outlets.size();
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
               std::string(names[chosenItem]) + fmt(" / в наличии %d", stock[chosenItem]),
               [] { chosenItem = chosenItem == Count - 1 ? PC : chosenItem + 1; });
        const auto p = location(chosenSlot);
        addRow("Выбрать место установки", fmt("Ячейка %d / X %.0f Z %.1f", chosenSlot + 1, p.x, p.z),
               [] { chosenSlot = (chosenSlot + 1) % slotCount; });
        addRow("Установить предмет", names[chosenItem], [=] { placeItem((Item)chosenItem, chosenSlot); });
        addRow("Инвентарь компонентов", "Детали устанавливаются во вкладке H", {}, false);
        for (int i = 0; i < Count; i++)
            if (stock[i])
                addRow(names[i], std::to_string(stock[i]), {}, false);
    } else if (mode == 3) {
        if (gDevs.empty())
            return;
        current = std::clamp(current, 0, (int)gDevs.size() - 1);
        const int d = current;
        auto &m = machines[d];
        addRow("Выбрать устройство", gDevs[d].label + "  [Enter: следующее]", [] { cycleDevice(); });
        addRow("Сетевой статус", workshopOnline(d) ? "Работает" : "Нет связи / питания / NIC", {}, false);
        addRow("Выбрать розетку",
               outletName(outletChoice) + (outletUsed(outletChoice) ? " (занята)" : " (свободна)"),
               [] { cycleOutlet(); });
        addRow("Кабель питания", outletName(m.outlet), [d] {
            if (machines[d].outlet >= 0)
                unplugMachine(d);
            else if (!plugMachine(d, outletChoice))
                say("Розетка занята, выберите свободную.");
        });
        addRow("Кнопка питания", m.on ? "Вкл" : "Выкл", [d] { setPower(d, !machines[d].on); });
        if (pc(d)) {
            addRow("Боковая крышка корпуса", m.panel ? "Открыта" : "Закрыта", [d] {
                auto &a = machines[d];
                if (a.on || a.outlet >= 0)
                    say("Сначала выключите ПК и отсоедините питание.");
                else
                    a.panel = !a.panel;
            });
            addRow("POST: проверка компонентов",
                   fullyBooted(m) ? "Комплект исправен" : "Не хватает деталей / внутренних кабелей", {},
                   false);
            for (int i = 0; i < partCount; i++)
                addRow(names[i],
                       std::string(m.parts[i] ? "Установлено" : "Отсутствует") + fmt(" / запас %d", stock[i]),
                       [d, i] { togglePart(d, i); });
        }
        if (!displays.empty()) {
            int mi = chosenMonitor;
            auto &mon = displays[mi];
            addRow("Выбрать монитор", fmt("Монитор %d", mi + 1),
                   [] { chosenMonitor = (chosenMonitor + 1) % displays.size(); });
            addRow("Монитор: кабель питания", outletName(mon.outlet), [mi] {
                if (displays[mi].outlet >= 0)
                    unplugDisplay(mi);
                else if (!plugDisplay(mi, outletChoice))
                    say("Выберите свободную розетку.");
            });
            addRow("Монитор: кнопка питания", mon.on ? "Вкл" : "Выкл", [mi] {
                if (displays[mi].outlet < 0)
                    say("Сначала подключите питание.");
                else
                    displays[mi].on = !displays[mi].on;
            });
            addRow("Монитор: выбрать источник HDMI/DP",
                   pc(monitorPc) ? gDevs[monitorPc].label : "Выберите компьютер", [] {
                       for (int i = 0; i < (int)gDevs.size(); i++) {
                           monitorPc = (monitorPc + 1) % gDevs.size();
                           if (pc(monitorPc))
                               break;
                       }
                   });
            addRow("Монитор: видеокабель", valid(mon.pc) ? gDevs[mon.pc].label : "Не подключён", [mi] {
                if (displays[mi].pc >= 0) {
                    displays[mi].pc = -1;
                    return;
                }
                if (!pc(monitorPc))
                    return;
                for (auto &mo : displays)
                    if (mo.pc == monitorPc) {
                        say("Выход видео уже занят другим монитором.");
                        return;
                    }
                displays[mi].pc = monitorPc;
            });
            addRow("Монитор: изображение", workshopDisplayOnline(mi) ? "Есть видео" : "Нет сигнала", {},
                   false);
        }
    }
}
void setMode(int m) {
    if (mode == m)
        m = 0;
    if (!mode && m) {
        EnableCursor();
        if (gHoverDev >= 0)
            current = gHoverDev;
    }
    if (mode && !m) {
        DisableCursor();
        playerSuppressLook(.15);
    }
    mode = m;
    selected = 0;
    scroll = 0;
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
void drawMonitor(Vector3 p, bool on) {
    DrawCube(p, .76f, .48f, .07f, metal);
    DrawCube(vadd(p, {0, 0, .045f}), .69f, .40f, .012f, on ? Color{23, 60, 92, 255} : Color{12, 14, 20, 255});
    if (on)
        for (int i = 0; i < 4; i++)
            DrawCube(vadd(p, {-.08f, .12f - i * .065f, .052f}), .40f - i * .055f, .018f, .006f, NC_CYAN);
    DrawCube(vadd(p, {0, -.37f, 0}), .08f, .28f, .08f, metal);
    DrawCube(vadd(p, {0, -.50f, 0}), .35f, .03f, .20f, metal);
}
void drawTower(Vector3 p, int d) {
    DrawCube(p, .27f, .52f, .49f, metal);
    const bool on = workshopBooted(d);
    DrawCube(vadd(p, {0, .15f, .254f}), .035f, .025f, .012f, on ? NC_GREEN : NC_RED);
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
    selected = scroll = current = chosenMonitor = chosenSlot = outletChoice = monitorPc = 0;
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
    return workshopBooted(m.pc);
}
bool workshopIsOpen() { return mode != 0; }
void workshopOpenView(const std::string &view) {
    int m = view == "shop" ? 1 : view == "delivery" ? 2 : view == "hardware" ? 3 : 0;
    if (m && mode != m)
        setMode(m);
}
namespace {
struct WorkshopLayout { float x, listWidth, diagramWidth; };
WorkshopLayout workshopLayout(int width) {
    const bool dual = width >= 1200;
    const float span = std::min(float(width - 40), dual ? 1400.f : 1000.f);
    const float diagram = dual ? std::min(360.f, span * .26f) : 0.f;
    return {(width - span) * .5f, span - (dual ? diagram + 20.f : 0.f), diagram};
}
}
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
        }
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
        float px = x + 20, py = y + 76, pw = width - 40, ph = height - 130;
        DrawRectangleRec({px, py, pw, ph}, m.parts[Board] ? Color{30, 71, 62, 255} : Color{32, 38, 47, 255});
        DrawRectangleLinesEx({px, py, pw, ph}, 2, NC_DIM);
        float side = pw * .25f, high = ph * .18f;
        Color off{44, 52, 61, 255};
        auto block = [&](int i, float dx, float dy, float bw, float bh, const char *label) {
            Rectangle r{px + dx, py + dy, bw, bh};
            DrawRectangleRec(r, m.parts[i] ? CABLE_PALETTE[i % 7] : off);
            DrawRectangleLinesEx(r, 1, NC_DIM);
            DrawStr(gFontBold, 13, label, r.x + 4, r.y + 4, m.parts[i] ? Color{12, 18, 24, 255} : NC_DIM);
        };
        block(CPU, pw * .11f, ph * .12f, side, high, "CPU");
        if (m.parts[Cooler])
            DrawCircleLines((int)(px + pw * .11f + side * .5f), (int)(py + ph * .12f + high * .5f),
                            std::min(side, high) * .38f, {10, 30, 40, 255});
        block(RAM, pw * .62f, ph * .12f, side, ph * .28f, "RAM");
        block(NIC, pw * .12f, ph * .58f, pw * .7f, ph * .10f, "NIC");
        block(SSD, pw * .12f, ph * .76f, side, ph * .16f, "SSD");
        block(PSU, pw * .58f, ph * .76f, side, ph * .16f, "PSU");
        auto wire = [&](int i, Vector2 a, Vector2 b) {
            if (m.parts[i])
                DrawLineEx({px + a.x * pw, py + a.y * ph}, {px + b.x * pw, py + b.y * ph}, 3,
                           CABLE_PALETTE[(i + 2) % 7]);
        };
        wire(ATX, {.70f, .76f}, {.93f, .52f});
        wire(CPUCable, {.70f, .76f}, {.37f, .20f});
        wire(SATAData, {.08f, .50f}, {.24f, .76f});
        wire(SATAPower, {.58f, .84f}, {.37f, .84f});
        wire(FanCable, {.23f, .30f}, {.46f, .40f});
        DrawStr(gFontReg, 15,
                m.on && m.outlet >= 0 && fullyBooted(m) ? "POST: успешно" : "POST: выключен / не готов",
                x + 14, y + height - 35, NC_DIM);
    } else {
        DrawStr(gFontBold, 19, "План мастерской", x + 14, y + 16, NC_WHITE);
        float px = x + 20, py = y + 62, pw = width - 40, ph = height - 105;
        DrawRectangleLinesEx({px, py, pw, ph}, 2, NC_DIM);
        auto mx = [&](float v) { return px + (v + ROOM_HX) / (2 * ROOM_HX) * pw; };
        auto mz = [&](float v) { return py + (v + ROOM_HZ) / (2 * ROOM_HZ) * ph; };
        for (int i = 0; i < slotCount; i++) {
            Vector3 p = slots[i];
            Color color = i == chosenSlot ? NC_AMBER : NC_DIM;
            DrawRectangleLinesEx({mx(p.x) - 11, mz(p.z) - 10, 22, 20}, 2, color);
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
            drawMonitor(m.pos, workshopDisplayOnline(i));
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
            DrawCube(vadd(f.pos, {-.46f, .03f, .54f}), .03f, .025f, .01f,
                     workshopOnline(f.dev) ? NC_GREEN : NC_RED);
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
    check(!plugMachine(d, displays[0].outlet), "reject occupied outlet");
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
    plugMachine(pc1, pc1);
    setPower(pc1, true);
    check(workshopDisplayReady(pc1) && !workshopOnline(pc1),
          "PC without NIC still displays but has no network");
    buildScene();
    // End-to-end workshop-to-Ethernet flow; no real sockets are touched.
    for (int i = 0; i < partCount; ++i)
        order(i);
    for (Item item : {Desk, PC, Monitor, Rack, Rack, Switch, Switch})
        order(item);
    const Vector3 testPose = gPlayer.feet;
    gPlayer.feet = {0, 0, -1};
    collect();
    check(stock[PC] == 0 && delivered[PC] == 1, "delivery pickup refused from across the room");
    gPlayer.feet = {0, 0, 2.3f};
    collect();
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
        displays[mon].pc = built;
        displays[mon].on = monPowered;
        setPower(built, true);
        check(powered && monPowered && workshopBooted(built) && workshopDisplayReady(built),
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
            if (ok && (outlet < 0 || !outletUsed(outlet) || machines[index].outlet == outlet))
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
            if (!used && (outlet < 0 || !outletUsed(outlet) || displays[index].outlet == outlet))
                displays[index].outlet = outlet, displays[index].pc = d,
                displays[index].on = on && outlet >= 0;
        }
    } else
        return false;
    note.clear();
    return true;
}
