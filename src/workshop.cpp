#include "workshop.hpp"
#include "parcels.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"
#include "assets3d.hpp"
#include "parcels.hpp"
#include "cabling.hpp"
#include "servicebench.hpp"
#include "ui.hpp"
#include "network.hpp"
#include "player.hpp"
#include "ui_draw.hpp"
#include "app.hpp"
#include "config.hpp"
#include "world.hpp"
#include "flex_cable.hpp"
#include "settings.hpp"
#include <rlgl.h>
#include <iomanip>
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
    std::array<unsigned char,5> ends{}; // bit 0/1: physical plug connected at each end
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
    int dev = -1;     // network device or display index according to type
    int rotation = 0; // quarter-turns clockwise around vertical axis
    int parent = -1;  // index of supporting desk/rack
};
struct PlacementPreview {
    Vector3 pos{};
    int rotation = 0, parent = -1;
    bool hasTarget = false, valid = false;
    std::string reason;
};
bool placing = false;
int placementRotation = 0;
Item placementItem = Desk;
PlacementPreview preview;
std::string placementFeedback;
struct Row {
    std::string label;
    std::string status;
    std::function<void()> action;
    bool enabled = true;
};
std::vector<Machine> machines;
std::vector<Display> displays;
constexpr int benchMonitorId=-2, benchOutlet0=100000;
Display benchScreen{PcServiceMonitor,benchOutlet0+1,-1,true};
Display* display(int id) { return id==benchMonitorId ? &benchScreen : (id>=0 && id<(int)displays.size()? &displays[id] : nullptr); }
bool isOutlet(int n); Vector3 outletPos(int n);
std::vector<Furniture> furniture;
std::vector<Vector3> outlets;
std::array<int, Count> stock{};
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
bool isOutlet(int n){return (n>=0 && n<(int)outlets.size()) || n==benchOutlet0 || n==benchOutlet0+1;}
Vector3 outletPos(int n){return n==benchOutlet0 ? PcServiceOutletA : n==benchOutlet0+1 ? PcServiceOutletB : isOutlet(n) ? outlets[n] : Vector3{};}
bool outletUsed(int n) {
    if (benchScreen.outlet==n) return true;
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
    return isOutlet(n) && vlen(vsub(pos, outletPos(n))) <= acCableLimit;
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
    if (!valid(d) || d >= (int)machines.size() || !isOutlet(n) || outletUsed(n) ||
        machines[d].outlet >= 0 || !compatibleAC(gDevs[d].body, n) || (pc(d) && machines[d].panel))
        return false;
    machines[d].outlet = n;
    refresh();
    return true;
}
bool plugDisplay(int d, int n) {
    if (d < 0 || d >= (int)displays.size() || !isOutlet(n) || outletUsed(n) ||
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
        if(t>=ATX) m.ends[t-ATX]=0;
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
        if(t>=ATX) m.ends[t-ATX]=3;
        say("Установлено / подключено.");
    }
    refresh();
}
void order(int i) {
    if (parcelsPhysicalCount(i) + stock[i] >= maxStock || !parcelsOrder(i)) {say("Нет места для новых коробок или достигнут лимит.");return;}
    say("Заказ доставлен в коробке на стол доставки. E — открыть, G — взять, B — убрать в инвентарь.");
}
void collect() {say("Разберите коробки на столе: E — распаковать, G — взять, B — убрать в инвентарь.");}
Vector3 location(int slot) { return slots[slot]; }
Vector3 rotateQuarter(Vector3 v, int r) {
    switch ((r % 4 + 4) % 4) {
    case 1:
        return {v.z, v.y, -v.x};
    case 2:
        return {-v.x, v.y, -v.z};
    case 3:
        return {-v.z, v.y, v.x};
    default:
        return v;
    }
}
Vector3 localToWorld(Vector3 center, int rot, Vector3 offset) {
    return vadd(center, rotateQuarter(offset, rot));
}
bool baseItem(Item t) { return t == Desk || t == Rack; }
bool tableItem(Item t) { return t == PC || t == Monitor; }
Vector3 itemSize(Item t) {
    switch (t) {
    case Desk:
        return {2.1f, .79f, 1.15f};
    case Rack:
        return {1.05f, 2.f, .76f};
    case PC:
        return {.27f, .52f, .49f};
    case Monitor:
        return {.76f, .76f, .22f};
    case Switch:
        return {1.f, .17f, .27f};
    case Router:
        return {.74f, .17f, .27f};
    default:
        return {};
    }
}
float itemY(Item t) {
    switch (t) {
    case PC:
        return 1.075f;
    case Monitor:
        return 1.28f;
    case Switch:
        return 1.4f;
    case Router:
        return 1.75f;
    default:
        return 0;
    }
}
AABB2 footprint(Item t, Vector3 p, int rot) {
    Vector3 size = itemSize(t);
    if (rot % 2)
        std::swap(size.x, size.z);
    return {p.x - size.x * .5f, p.z - size.z * .5f, p.x + size.x * .5f, p.z + size.z * .5f};
}
bool intersects(AABB2 a, AABB2 b, float gap = 0) {
    return a.x0 < b.x1 + gap && a.x1 > b.x0 - gap && a.z0 < b.z1 + gap && a.z1 > b.z0 - gap;
}
bool inside(AABB2 child, AABB2 support, float gap) {
    return child.x0 >= support.x0 + gap && child.x1 <= support.x1 - gap && child.z0 >= support.z0 + gap &&
           child.z1 <= support.z1 - gap;
}
AABB2 deliveryBounds() { return footprint(Desk, deliveryPos, 0); }
int occupant(int slot, Item t) {
    if (slot < 0 || slot >= slotCount)
        return -1;
    for (int i = 0; i < (int)furniture.size(); i++) {
        const auto &f = furniture[i];
        if (f.type != t || (f.type==PC && pcCarryManaged(f.dev)))
            continue;
        Vector3 p = f.parent >= 0 ? furniture[f.parent].pos : f.pos;
        if (groundDistance(p, slots[slot]) < .15f)
            return i;
    }
    return -1;
}
std::string placementProblem(Item t, Vector3 p, int rot, int parent, bool checkPlayer) {
    if (t < PC || t >= Count || !std::isfinite(p.x) || !std::isfinite(p.z) || rot < 0 || rot > 3)
        return "Некорректная позиция.";
    if ((int)furniture.size() >= 160)
        return "Достигнут лимит 160 объектов.";
    if (!stock[t])
        return "Нет предмета в инвентаре.";
    const AABB2 b = footprint(t, p, rot);
    if (baseItem(t)) {
        if (parent != -1)
            return "Мебель ставится на пол.";
        if (!worldPlacementFree(b.x0 - .04f, b.z0 - .04f, b.x1 + .04f, b.z1 + .04f))
            return "Стена или стационарное оборудование мешают.";
        if (intersects(b, deliveryBounds(), .08f))
            return "Не перекрывайте стол доставки.";
        for (const auto &f : furniture)
            if (baseItem(f.type) && intersects(b, footprint(f.type, f.pos, f.rotation), .08f))
                return "Место занято мебелью.";
        if (checkPlayer) {
            AABB2 player{gPlayer.feet.x - PLR_R, gPlayer.feet.z - PLR_R, gPlayer.feet.x + PLR_R,
                         gPlayer.feet.z + PLR_R};
            if (intersects(b, player, .02f))
                return "Отойдите от места установки.";
        }
    } else {
        if (parent < 0 || parent >= (int)furniture.size())
            return "Наведитесь на подходящий стол или стойку.";
        const auto &support = furniture[parent];
        if (tableItem(t)) {
            if (support.type != Desk)
                return "Системный блок и экран ставятся на стол.";
            if (!inside(b, footprint(Desk, support.pos, support.rotation), .025f))
                return "Предмет не помещается на столе.";
            for (const auto &f : furniture)
                if (f.parent == parent && tableItem(f.type) && !(f.type==PC && pcCarryManaged(f.dev)) &&
                    intersects(b, footprint(f.type, f.pos, f.rotation), .035f))
                    return "На столе уже занято.";
            if(pcCarryOccupied(b)||serverMoveOccupied(b)) return "Место занято системным блоком или сервером.";
        } else {
            if (support.type != Rack || groundDistance(support.pos, p) > .02f || rot != support.rotation)
                return "Выберите монтажное место в стойке.";
            for (const auto &f : furniture)
                if (f.parent == parent && f.type == t)
                    return "Монтажный слот уже занят.";
        }
    }
    return {};
}
void addBaseOutlets(const Furniture &f) {
    float z = f.type == Desk ? -.53f : -.36f;
    float span = f.type == Desk ? .73f : .39f;
    for (int i = 0; i < 4; i++)
        outlets.push_back(localToWorld(f.pos, f.rotation, {-span + i * span * 2 / 3, .07f, z}));
}
bool placeObject(Item t, Vector3 p, int rot, int parent, bool checkPlayer = true,bool restoredEntity = false) {
    std::string error = restoredEntity ? std::string{} : placementProblem(t, p, rot, parent, checkPlayer);
    if (!error.empty()) {
        say(error);
        return false;
    }
    p.y = itemY(t);
    int dev = -1;
    if (t == PC || t == Switch || t == Router) {
        std::string ident = (t == PC ? "pc" : t == Switch ? "sw" : "r") + std::to_string(gDevs.size() + 1);
        std::string label = (t == PC ? "PC-" : t == Switch ? "SW-" : "R-") + std::to_string(gDevs.size() + 1);
        Vector3 body = t == PC ? p : localToWorld(p, rot, {0, 0, RackDeviceDepthCenter});
        dev = addDevice(ident.c_str(), label.c_str(),
                        t == PC       ? "pc"
                        : t == Switch ? "switch"
                                      : "router",
                        vadd(body, {0, .5f, 0}), {110, 200, 245, 255});
        gDevs[dev].body = body;
        machines.resize(gDevs.size());
        machines[dev].devId = ident;
        const Vector3 normal = rotateQuarter({0, 0, 1}, rot);
        if (t == PC) {
            machines[dev].parts.fill(false);
            addPort(ident.c_str(), "eth0", localToWorld(p, rot, PcTowerEthernetOffset), normal);
        } else if (t == Switch) {
            for (int i = 0; i < 8; i++)
                addPort(ident.c_str(), fmt("p%d", i + 1).c_str(),
                        localToWorld(body,rot,worldEthernetOffset(false,i,itemSize(t))),normal);
        } else {
            const char *ports[] = {"wan", "lan1", "lan2", "lan3"};
            for (int i = 0; i < 4; i++)
                addPort(ident.c_str(), ports[i], localToWorld(body,rot,worldEthernetOffset(true,i,itemSize(t))),normal);
        }
    } else if (t == Monitor) {
        dev = (int)displays.size();
        displays.push_back({p, -1, -1, false});
    }
    furniture.push_back({t, p, dev, rot, parent});
    if (baseItem(t))
        addBaseOutlets(furniture.back());
    stock[t]--;
    say("Предмет размещён. Новые устройства нужно подключить.");
    refresh();
    return true;
}
bool placeItem(Item t, int s) {
    if (s < 0 || s >= slotCount || t < PC || t >= Count || !stock[t]) {
        say("Нет выбранного предмета в инвентаре.");
        return false;
    }
    if (occupant(s, t) >= 0) {
        say("Место для этого предмета занято.");
        return false;
    }
    Vector3 p = location(s);
    int parent = -1, rot = 0;
    if (!baseItem(t)) {
        parent = occupant(s, tableItem(t) ? Desk : Rack);
        if (parent < 0) {
            say(tableItem(t) ? "Сначала установите стол в эту ячейку."
                             : "Сначала установите стойку в эту ячейку.");
            return false;
        }
        auto &support = furniture[parent];
        p = support.pos;
        rot = support.rotation;
        if (tableItem(t))
            p = localToWorld(p, rot, {t == PC ? .58f : -.44f, 0, 0});
    }
    return placeObject(t, p, rot, parent);
}
void beginPlacement() {
    if (chosenItem < PC || chosenItem >= Count || !stock[chosenItem]) {
        say("Сначала закажите и заберите выбранный предмет.");
        return;
    }
    placementItem = (Item)chosenItem;
    placementRotation = 0;
    placing = true;
    preview = {};
    placementFeedback.clear();
    mode = 0;
    DisableCursor();
    playerSuppressLook(.15);
}
void finishPlacement() {
    placing = false;
    preview = {};
    placementFeedback.clear();
    playerSuppressLook(.12);
}
PlacementPreview fromAim() {
    PlacementPreview out;
    out.rotation = placementRotation;
    const Camera3D cam = playerCamera();
    const Vector3 fwd = playerForward();
    const Item t = placementItem;
    auto onPlane = [&](float y, Vector3 &p) {
        if (fabsf(fwd.y) < .001f)
            return false;
        float hit = (y - cam.position.y) / fwd.y;
        if (hit <= 0 || hit > 7.f)
            return false;
        p = vadd(cam.position, vmul(fwd, hit));
        p.y = y;
        return true;
    };
    if (baseItem(t)) {
        out.hasTarget = onPlane(0, out.pos);
        if (!out.hasTarget)
            out.reason = "Наведите прицел на пол.";
    } else if (tableItem(t)) {
        Vector3 p;
        if (onPlane(.79f, p)) {
            for (int i = 0; i < (int)furniture.size(); i++)
                if (furniture[i].type == Desk) {
                    AABB2 b = footprint(Desk, furniture[i].pos, furniture[i].rotation);
                    if (p.x >= b.x0 && p.x <= b.x1 && p.z >= b.z0 && p.z <= b.z1) {
                        out.pos = p;
                        out.parent = i;
                        out.hasTarget = true;
                        break;
                    }
                }
        }
        if (!out.hasTarget)
            out.reason = "Наведите прицел на поверхность нового стола.";
    } else {
        float closest = 8.f;
        Ray ray{cam.position, fwd};
        for (int i = 0; i < (int)furniture.size(); i++)
            if (furniture[i].type == Rack) {
                auto &f = furniture[i];
                AABB2 b = footprint(Rack, f.pos, f.rotation);
                RayCollision hit = GetRayCollisionBox(ray, {{b.x0, 0, b.z0}, {b.x1, 2.f, b.z1}});
                if (hit.hit && hit.distance < closest) {
                    closest = hit.distance;
                    out.parent = i;
                    out.pos = f.pos;
                    out.rotation = f.rotation;
                    out.hasTarget = true;
                }
            }
        if (!out.hasTarget)
            out.reason = "Наведите прицел на новую стойку.";
    }
    if (out.hasTarget) {
        out.pos.y = itemY(t);
        if (!nearPosition(out.pos, placementReach))
            out.reason = "Подойдите ближе к месту установки.";
        else
            out.reason = placementProblem(t, out.pos, out.rotation, out.parent, true);
        out.valid = out.reason.empty();
    }
    return out;
}
void addRow(std::string label, std::string status, std::function<void()> action = {}, bool enabled = true) {
    rows.push_back({std::move(label), std::move(status), std::move(action), enabled});
}
std::string yes(bool b) { return b ? "Да" : "Нет"; }
std::string outletName(int i) { return i < 0 ? "Не подключено" : fmt("Розетка %d", i + 1); }
bool videoCompatible(int mi, int d) {
    return display(mi) && pc(d) &&
           vlen(vsub(display(mi)->pos, gDevs[d].body)) <= videoCableLimit;
}
bool videoAvailable(int mi, int d) {
    if (!videoCompatible(mi, d) || (mi!=benchMonitorId && benchScreen.pc==d))
        return false;
    for (int i = 0; i < (int)displays.size(); i++)
        if (i != mi && displays[i].pc == d)
            return false;
    return true;
}
bool connectVideo(int mi, int d) {
    if (!display(mi) || display(mi)->pc >= 0 || !videoAvailable(mi, d))
        return false;
    display(mi)->pc = d;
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
void interactPart(int, int) { say("Снимайте и ставьте детали на сервисном столе."); }
void tryPlace(Item t, int s) {
    if (!nearPosition(location(s), placementReach)) {
        say("Подойдите к выбранной ячейке на плане.");
        return;
    }
    placeItem(t, s);
}
void setMode(int m);
void buildRows() {
    rows.clear();
    if (mode == 1) {
        static int category=0;
        static const char* cats[]={"Все", "Комплектующие", "Кабели", "ПК и периферия", "Мебель и сеть"};
        addRow("Категория",std::string(cats[category])+" / нажмите для смены",[]{category=(category+1)%5;selected=0;scroll=0;});
        for (int i=0;i<Count;i++) {
            int c=i<ATX?1:i<PC?2:i<Desk?3:4;
            if(category && category!=c)continue;
            addRow(std::string(cats[c])+" · "+names[i],fmt("Коробок %d / в наличии %d  [Заказать]",parcelsDeliveredCount(i),stock[i]),[i]{order(i);});
        }
    } else if (mode == 2) {
        int n=0;for(int i=0;i<Count;i++)n+=parcelsDeliveredCount(i);
        addRow("Доставка: распакуйте коробки лично",fmt("Коробок %d / E открыть · G взять · B убрать",n),[]{collect();});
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
        addRow("Установить в ячейку (пресет)", names[chosenItem],
               [=] { tryPlace((Item)chosenItem, chosenSlot); });
        addRow("Свободное размещение", "Прицел на пол / стол / стойку", [] { beginPlacement(); });
        addRow("Инвентарь компонентов", "Детали устанавливаются во вкладке H", {}, false);
        for (int i = 0; i < Count; i++)
            if (stock[i])
                addRow(
                    names[i], std::to_string(stock[i]) + (i >= PC ? " / выбрать" : " / выдать в руки"),
                    [i] {
                        if (i >= PC) chosenItem = i;
                        else if(stock[i]>0 && parcelTrySpawnHeld(i)){stock[i]--;setMode(2);}
                        else say("Сначала освободите руки.");
                    }, true);
    } else if (mode == 3) {
        if (gDevs.empty())
            return;
        current = std::clamp(current, 0, (int)gDevs.size() - 1);
        const int d = current;
        auto &m = machines[d];
        addRow("Выбрать устройство", gDevs[d].label + "  [следующее]", [] { cycleDevice(); });
        addRow("Расстояние до устройства", rangeText(gDevs[d].body), {}, false);
        addRow("Сетевой статус", networkStatus(d), {}, false);
        addRow("Питание", m.outlet>=0 ? "Кабель подключён" : "Кабель отключён", {}, false);
        addRow("Кнопки и кабели", "Наведите прицел на разъём в комнате", {}, false);
        if (pc(d)) {
            addRow("Боковая крышка",m.panel?"Открыта":"Закрыта",{},false);
            addRow("POST",bootStatus(m),{},false);
            addRow("Сервисный стол","Отключите провода, G — взять корпус",{},false);
            for (int i=0;i<partCount;++i) addRow(names[i],m.parts[i]?"Установлено":"Отсутствует",{},false);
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
void drawDesk(Vector3 p,float yaw=0.f) {
    worldDrawDesk(p,2.1f,1.15f,.815f,yaw);
}
void drawMonitor(Vector3 p,bool on,bool booted,Color light,float yaw=0.f) {
    worldDrawMonitor(p,.76f,.815f,yaw,on,booted,light,NC_CYAN);
}
void drawTower(Vector3 p,int d,float yaw=0.f) {
    // Same exact model/material/dimensions for every instance, including hand and service dock.
    if(!pcCarryIsHeld(d))artContactShadow({p.x,p.y-.255f,p.z},.17f,.29f,.22f);
    const bool modeled=drawAsset3D(machines[d].panel?"pc_open":"pc_case",p,{.27f,.52f,.49f},yaw);
    rlPushMatrix();rlTranslatef(p.x,p.y,p.z);rlRotatef(yaw,0,1,0);
    if(!modeled) {
        DrawCube({0,0,0},.27f,.52f,.49f,metal);
        DrawCube({0,0,-.249f},.24f,.45f,.008f,{31,37,44,255});
        DrawCube({0,.03f,-.255f},.20f,.30f,.005f,{18,24,32,255});
        for(int i=0;i<5;i++)DrawCube({0,.15f-i*.058f,-.260f},.17f,.008f,.004f,{73,83,94,255});
    }
    // When the physical side panel is open, show the live installed parts; the service scene
    // supplies the full exploded model instead while active.
    if (machines[d].panel) {
        DrawCube({.145f,0,0},.013f,.46f,.43f,{18,28,30,255});
        for(int i=0;i<7;i++) if(machines[d].parts[i])
            DrawCube({.155f,-.19f+i*.055f,0},.02f,.041f,.30f,CABLE_PALETTE[i]);
    }
    rlPopMatrix();
}
} // namespace

void workshopReset() {
    parcelsReset();
    pcCarryReset(); serverMoveReset(); cablingReset(); serviceReset();
    benchScreen = {PcServiceMonitor, benchOutlet0+1, -1, true};
    placing = false;
    placementRotation = 0;
    preview = {};
    placementFeedback.clear();
    mode = 0;
    selected = scroll = current = chosenMonitor = chosenSlot = 0;
    outletChoice = monitorOutletChoice = monitorPc = -1;
    chosenItem = Desk;
    note.clear();
    furniture.clear();
    displays.clear();
    outlets.clear();
    stock.fill(0);
    machines.assign(gDevs.size(), {});
    for (auto &d : gDevs) {
        Vector3 p = d.body;
        outlets.push_back({p.x+.18f, .20f, std::clamp(p.z + .72f, -5.76f,5.75f)});
    }
    displays.push_back({{-4.78f, 1.31f, -3.83f}, -1, findDevice("pc1"), true});
    displays.push_back({{4.78f, 1.31f, -3.83f}, -1, findDevice("pc2"), true});
    for (auto &m : displays)
        outlets.push_back({m.pos.x, .2f, m.pos.z + .93f});
    for (int i = 0; i < slotCount; i++) {
        Vector3 p = slots[i];
        for (int j = 0; j < 4; j++)
            outlets.push_back({p.x - .72f + j * .48f, .12f, p.z - .72f});
    }
    for (int d = 0; d < (int)machines.size(); d++) {
        machines[d].devId = gDevs[d].id;
        machines[d].outlet = d;
        machines[d].on = true;
        machines[d].parts.fill(true); machines[d].ends.fill(3);
    }
    for (int i = 0; i < (int)displays.size(); i++)
        displays[i].outlet = (int)machines.size() + i;
}
bool workshopBooted(int d) {
    if (!valid(d)||serverMoveIsHeld(d))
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
    auto* ptr=display(i); if (!ptr) return false;
    auto &m=*ptr;
    if (!m.on || m.outlet < 0 || !pc(m.pc))
        return false;
    if (m.pc >= (int)machines.size())
        return false;
    const auto &machine = machines[m.pc];
    return machine.on && machine.outlet >= 0 && postReady(machine);
}
bool workshopDisplayBooted(int i) { return workshopDisplayOnline(i) && workshopBooted(display(i)->pc); }
Color workshopPowerLight(int d) {
    if (!valid(d) || d >= (int)machines.size() || machines[d].outlet < 0 || !machines[d].on)
        return Shade(NC_DIM, .30f);
    return workshopBooted(d) ? NC_GREEN : NC_AMBER;
}
Color workshopMonitorLight(int i) {
    if (!display(i) || display(i)->outlet < 0 || !display(i)->on)
        return Shade(NC_DIM, .30f);
    return workshopDisplayOnline(i) ? NC_GREEN : NC_AMBER;
}
bool workshopIsOpen() { return mode != 0; }
bool workshopPlacementActive() { return placing; }
void workshopPlacementUpdate() {
    if (!placing)
        return;
    if (IsKeyPressed(KEY_R)) {
        placementRotation = (placementRotation + 1) % 4;
        placementFeedback.clear();
        preview = fromAim();
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(settingsKey(GameAction::Cancel)) ||
        IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        finishPlacement();
        addToast("Размещение отменено.", NC_DIM);
        return;
    }
    preview = fromAim();
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(settingsKey(GameAction::Use)) ||
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (!preview.valid) {
            placementFeedback = preview.reason;
            return;
        }
        if (placeObject(placementItem, preview.pos, preview.rotation, preview.parent)) {
            finishPlacement();
            addToast("Предмет размещён.", NC_GREEN);
        } else
            placementFeedback = note;
    }
}
void workshopPlacementHud() {
    if (!placing)
        return;
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    Color state = preview.valid ? NC_GREEN : NC_RED;
    DrawLine((int)(w / 2 - 9), (int)(h / 2), (int)(w / 2 - 3), (int)(h / 2), state);
    DrawLine((int)(w / 2 + 3), (int)(h / 2), (int)(w / 2 + 9), (int)(h / 2), state);
    DrawLine((int)(w / 2), (int)(h / 2 - 9), (int)(w / 2), (int)(h / 2 - 3), state);
    DrawLine((int)(w / 2), (int)(h / 2 + 3), (int)(w / 2), (int)(h / 2 + 9), state);
    const float panelW = std::min(w - 32.f, 760.f), x = (w - panelW) * .5f, y = h - 160;
    DrawRectangleRec({x, y, panelW, 112}, {9, 17, 28, 234});
    DrawRectangleLinesEx({x, y, panelW, 112}, 1.5f, state);
    DrawStr(gFontBold, 21, std::string("Размещение: ") + names[placementItem], x + 16, y + 11, NC_WHITE);
    std::string info =
        preview.valid ? fmt("Готово: X %.2f / Z %.2f / поворот %d град.", preview.pos.x, preview.pos.z,
                            preview.rotation * 90)
                      : (preview.reason.empty() ? "Наведите прицел на место установки." : preview.reason);
    DrawStr(gFontReg, 17, info, x + 16, y + 42, state);
    DrawStr(gFontReg, 15,
            "R — поворот   " + settingsKeyName(GameAction::Use) +
                " / ЛКМ / Enter — установить   Esc / ПКМ — отменить",
            x + 16, y + 76, NC_DIM);
}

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
        const int dock=pcCarryBenchDev();
        if (!mode && dock>=0 && nearPosition(PcServiceDesk,2.7f) && serviceOpen(dock)) return;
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

    // Factory floor distribution is fed from below. Each permanently placed outlet has a floor
    // mounting box ending exactly where its socket body starts; no isolated plates in the air.
    for (const Vector3& socket:outlets) if(socket.y>=.09f && visible(socket,.35f)) {
        const float h=socket.y-.018f;
        DrawCube({socket.x,h*.5f,socket.z},.17f,h,.15f,{75,83,86,255});
        DrawCube({socket.x,.012f,socket.z},.20f,.024f,.18f,{52,61,65,255});
    }
    if (visible(deliveryPos, 1.8f)) {
        drawDesk(deliveryPos);

    }
    for (const auto &f : furniture) {
        if (!visible(f.pos, 2.4f) || (f.type==PC && pcCarryManaged(f.dev)))
            continue;
        const float yaw=f.rotation*90.f;
        if(f.type==Desk)drawDesk(f.pos,yaw);
        else if(f.type==Rack) {
            Vector3 center=vadd(f.pos,{0,1,0});
            if(!drawAsset3D("rack",center,{1.05f,2.f,.76f},yaw+180.f)) {
                rlPushMatrix();rlTranslatef(f.pos.x,f.pos.y,f.pos.z);rlRotatef(yaw,0,1,0);
                DrawCube({0,1,0},1.05f,2.f,.76f,metal);
                for(int j=0;j<8;j++)DrawCube({0,.2f+j*.22f,.42f},.86f,.03f,.04f,{70,82,94,255});
                rlPopMatrix();
            }
            // Horizontal steel mounting shelves carry the equipment instead of leaving it floating
            // in front of the rack frame. Their upper planes are reported to the cable planner.
            rlPushMatrix();rlTranslatef(f.pos.x,f.pos.y,f.pos.z);rlRotatef(yaw,0,1,0);
            for(Item t:{Switch,Router}) {
                const float top=itemY(t)-itemSize(t).y*.5f;
                DrawCube({0,top-.014f,0},.96f,.028f,.72f,{66,76,82,255});
                DrawCube({0,top-.035f,.34f},.96f,.042f,.025f,{55,66,72,255});
            }
            rlPopMatrix();
        } else if(f.type==PC)drawTower(f.pos,f.dev,yaw);
        else if(f.type==Monitor)drawMonitor(f.pos,workshopDisplayOnline(f.dev),workshopDisplayBooted(f.dev),workshopMonitorLight(f.dev),yaw);
        else if(f.type==Switch||f.type==Router) {
            const Vector3 size=itemSize(f.type);
            Vector3 center=localToWorld(f.pos,f.rotation,{0,0,RackDeviceDepthCenter});
            if(!drawAsset3D(f.type==Switch?"switch":"router",center,size,yaw+180.f)) {
                rlPushMatrix();rlTranslatef(f.pos.x,f.pos.y,f.pos.z);rlRotatef(yaw,0,1,0);
                DrawCube({0,0,RackDeviceDepthCenter},size.x,size.y,size.z,{40,49,60,255});rlPopMatrix();
            }
        }
        if (baseItem(f.type)) {
            // Every added modular bay includes a visibly mounted power distribution rail.
            float z = f.type == Desk ? -.53f : -.36f;
            float width = f.type == Desk ? 1.64f : .96f;
            rlPushMatrix();
            rlTranslatef(f.pos.x, 0, f.pos.z);
            rlRotatef(f.rotation * 90.f, 0, 1, 0);
            DrawCube({0,.026f,z},width,.052f,.18f,{73,82,95,255});
            rlPopMatrix();
        }
    }
    if (placing && preview.hasTarget) {
        Vector3 p = preview.pos, size = itemSize(placementItem);
        Color c = preview.valid ? NC_GREEN : NC_RED;
        rlPushMatrix();
        rlTranslatef(p.x, p.y, p.z);
        rlRotatef(preview.rotation * 90.f, 0, 1, 0);
        auto ghost = [&](Vector3 center, float w, float h, float d) {
            DrawCube(center, w, h, d, Color{c.r, c.g, c.b, 72});
            DrawCubeWires(center, w + .006f, h + .006f, d + .006f, c);
        };
        auto floorOutline = [&](float w, float d) {
            float x = w * .5f, z = d * .5f, y = .018f;
            DrawLine3D({-x, y, -z}, {x, y, -z}, c);
            DrawLine3D({x, y, -z}, {x, y, z}, c);
            DrawLine3D({x, y, z}, {-x, y, z}, c);
            DrawLine3D({-x, y, z}, {-x, y, -z}, c);
        };
        if (placementItem == Desk) {
            ghost({0, .78f, 0}, 2.1f, .07f, 1.15f);
            for (float x : {-.94f, .94f})
                for (float z : {-.46f, .46f})
                    ghost({x, .37f, z}, .08f, .74f, .08f);
            floorOutline(size.x, size.z);
        } else if (placementItem == Rack) {
            for (float x : {-.47f, .47f})
                for (float z : {-.32f, .32f})
                    ghost({x, 1.f, z}, .07f, 2.f, .07f);
            ghost({0, .1f, 0}, 1.05f, .07f, .76f);
            ghost({0, 1.98f, 0}, 1.05f, .07f, .76f);
            for (float y : {.37f, .8f, 1.4f, 1.75f})
                ghost({0, y, 0}, 1.f, .055f, .70f);
            floorOutline(size.x, size.z);
        } else if (placementItem == Monitor) {
            ghost({0, 0, 0}, .76f, .48f, .07f);
            ghost({0, -.37f, 0}, .08f, .28f, .08f);
            ghost({0, -.50f, 0}, .35f, .03f, .20f);
            DrawLine3D({0, 0, .06f}, {0, 0, .35f}, c);
        } else if (placementItem == PC) {
            ghost({0, 0, 0}, .27f, .52f, .49f);
            ghost({0, .15f, -.25f}, .12f, .06f, .015f);
            DrawLine3D({0, 0, -.25f}, {0, 0, -.55f}, c);
        } else {
            ghost({0, 0, .4f}, size.x, size.y, size.z);
            DrawLine3D({0, 0, .55f}, {0, 0, .8f}, c);
        }
        rlPopMatrix();
    }
}
void workshopResolveCollisions(float &x, float &z) {
    AABB2 d = deliveryBounds();
    boundsCollision(x, z, d.x0, d.z0, d.x1, d.z1);
    for (auto &f : furniture)
        if (baseItem(f.type)) {
            AABB2 b = footprint(f.type, f.pos, f.rotation);
            boundsCollision(x, z, b.x0, b.z0, b.x1, b.z1);
        }
}

namespace {
bool acquireForTest(int sku) {
    Vector3 p;
    if(!parcelPositionForSku(sku,true,p))return false;
    playerSetPose(p.x,p.z-1.6f,p.x,p.y,p.z);
    if(!parcelOpenAimed())return false;
    for(int i=0;i<90;i++)parcelsTick(1.f/60.f);
    if(!parcelPositionForSku(sku,false,p))return false;
    playerSetPose(p.x,p.z-1.6f,p.x,p.y,p.z);
    return parcelPickAimed()&&parcelHeldSku()==sku&&parcelStowHeld();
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
    check(acquireForTest(Desk)&&acquireForTest(PC)&&stock[Desk]==1&&stock[PC]==1&&parcelsDeliveredCount(Desk)==0,"order, aim-open, pick and stow delivery");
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
    check((int)gDevs.size() == newDev + 1 && machines[newDev].outlet == so && parcelsDeliveredCount(RAM) == 1,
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
    order(PC);
    const Vector3 testPose = gPlayer.feet;
    gPlayer.feet = {0, 0, -1};
    check(!serviceDevice(findDevice("pc1")), "remote maintenance is refused");
    collect();
    check(stock[PC] == 0 && parcelsDeliveredCount(PC) == 1, "delivery pickup refused from across the room");
    gPlayer.feet = {0,0,2.3f};
    bool stocked=acquireForTest(PC);
    for(int i=0;i<partCount;i++){order(i);stocked=acquireForTest(i)&&stocked;}
    for(Item item:{Desk,Monitor,Rack,Rack,Switch,Switch}){order(item);stocked=acquireForTest(item)&&stocked;}
    check(stocked,"physical orders acquired individually for workshop assembly scenario");
    gPlayer.feet={0,0,2.3f};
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
    const Player savedPlayer = gPlayer;
    stock[Desk] = 2;
    stock[Rack] = 1;
    stock[PC] = 2;
    stock[Monitor] = 1;
    stock[Switch] = 1;
    const int baseSockets = (int)outlets.size();
    playerSetPose(-7.4f, 1.1f, -9.2f, 0.f, 1.1f);
    placementItem = Desk;
    placementRotation = 1;
    auto free = fromAim();
    check(free.valid && free.rotation == 1 && fabsf(free.pos.x + 9.2f) < .03f &&
              fabsf(free.pos.z - 1.1f) < .03f,
          "crosshair produces arbitrary non-bay floor coordinates and quarter-turn");
    check(free.valid && placeObject(Desk, free.pos, free.rotation, -1) && outlets.size() == baseSockets + 4,
          "freeform desk with installed modular floor sockets");
    check(!placeObject(Desk, free.pos, 0, -1) && stock[Desk] == 1,
          "overlapping freeform desk rejected without consuming stock");
    check(!placeObject(Desk, {-4.3f, 0, -3.7f}, 0, -1), "original room desk collision rejected");
    check(!placeObject(Desk, {ROOM_HX - .1f, 0, 0}, 0, -1), "wall overhang rejected");
    check(!placeObject(Desk, gPlayer.feet, 0, -1), "player footprint collision rejected");
    playerSetPose(-7.4f, 1.1f, -9.2f, .79f, .55f);
    placementItem = PC;
    placementRotation = 1;
    auto mount = fromAim();
    check(mount.valid && mount.parent == 0 && placeObject(PC, mount.pos, mount.rotation, mount.parent),
          "crosshair mounts rotated PC on freeform desk");
    check(!placeObject(PC, mount.pos, 1, 0) && stock[PC] == 1, "overlapping tabletop gear rejected");
    check(!placeObject(PC, {-8.f, 0, 1.1f}, 0, 0), "table edge overhang rejected");
    check(placeObject(Monitor, {-9.2f, 0, 1.65f}, 1, 0),
          "monitor independently mounts and rotates on same desk");
    check(placeObject(Rack, {10.2f, 0, .7f}, 2, -1) && placeObject(Switch, {10.2f, 0, .7f}, 2, 3),
          "freeform rack accepts inherited-orientation network equipment");
    const int fp = findPort("pc8", "eth0"), fsw = findPort("sw9", "p1");
    check(fp >= 0 && fsw >= 0 && fabsf(gPorts[fp].normal.x - 1) < .01f &&
              fabsf(gPorts[fsw].normal.z + 1) < .01f,
          "network connectors rotate with equipment");
    check(configSave(gConfigPath) && configLoad(gConfigPath) && furniture.size() == 5 &&
              furniture[0].rotation == 1 && furniture[1].parent == 0 &&
              fabsf(furniture[0].pos.x + 9.2f) < .03f && outlets.size() == baseSockets + 8,
          "freeform placement support orientation and sockets survive save/reload");
    gPlayer = savedPlayer;
    buildScene();
    return errors;
}

bool workshopDisplayReady(int d) {
    if (!pc(d))
        return workshopOnline(d);
    if (benchScreen.pc==d && workshopDisplayOnline(benchMonitorId)) return true;
    for (int i = 0; i < (int)displays.size(); ++i)
        if (displays[i].pc == d && workshopDisplayOnline(i))
            return true;
    return false;
}
void workshopWrite(std::ostream &out) {
    parcelsWrite(out);
    out << "workshop_version 3\n";
    auto oldPrecision = out.precision();
    out << std::setprecision(9);
    for (const auto &f : furniture)
        out << (f.type==PC && pcCarryManaged(f.dev)?"workshop_pc_entity ":"workshop_object ") << int(f.type) << ' ' << f.pos.x << ' ' << f.pos.z << ' ' << f.rotation
            << ' ' << f.parent << '\n';
    pcCarryWrite(out);serverMoveWrite(out);
    out.precision(oldPrecision);
    for (int i = 0; i < Count; i++)
        out << "workshop_stock " << i << ' ' << stock[i] << '\n';
    for (int i = 0; i < (int)machines.size(); i++) {
        auto &m = machines[i];
        out << "workshop_machine " << i << ' ' << m.outlet << ' ' << m.on << ' ' << m.panel;
        for (bool b : m.parts)
            out << ' ' << b;
        out << '\n';
    }
    for(int i=0;i<(int)machines.size();++i)if(pc(i)){
        out<<"workshop_cable_ends "<<i;
        for(auto bits:machines[i].ends)out<<' '<<int(bits);
        out<<'\n';
    }
    out<<"workshop_bench_display "<<benchScreen.outlet<<' '<<benchScreen.pc<<' '<<benchScreen.on<<'\n';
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
        if (in >> value && value>=1 && value<=3) {
            // V3 stores the service screen explicitly; release its default outlet
            // before restoring other devices which may now legitimately use it.
            if (value >= 3) { benchScreen.outlet=-1; benchScreen.pc=-1; benchScreen.on=false; }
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
    } else if (key == "workshop_object" || key=="workshop_pc_entity") {
        float x, z;
        int rot, parent;
        if (in >> index >> x >> z >> rot >> parent && index >= PC && index < Count) {
            int old = stock[index];
            stock[index]++;
            bool detached=key=="workshop_pc_entity";
            if(!detached || (index==PC && std::isfinite(x)&&std::isfinite(z)&&fabsf(x)<=ROOM_HX&&fabsf(z)<=ROOM_HZ&&rot>=0&&rot<4&&(int)furniture.size()<160)){
                if (placeObject((Item)index, {x, 0, z}, rot, parent, false,detached) && detached) pcCarryMarkSeedDetached(furniture.back().dev);
            }
            stock[index] = old;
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
    } else if (key == "workshop_parcel") {
        return parcelsRead(line);
    } else if (key == "workshop_stock" || key == "workshop_delivery") {
        if (in >> index >> value && index >= 0 && index < Count && value >= 0 && value <= maxStock * 2)
            { if(key=="workshop_stock")stock[index]=value;else for(int n=0;n<value;n++)if(!parcelsOrder(index))stock[index]++; /* preserve legacy overflow as inventory */ }
    } else if (key == "workshop_machine") {
        int outlet, on, panel;
        if (in >> index >> outlet >> on >> panel && index >= 0 && index < (int)machines.size() &&
            (outlet==-1 || isOutlet(outlet)) && (on == 0 || on == 1) &&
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
                m.parts[i] = bit; if(i>=ATX) m.ends[i-ATX]=bit?3:0;
            }
            if (ok &&
                (outlet < 0 || (compatibleAC(gDevs[index].body, outlet) &&
                                (!outletUsed(outlet) || machines[index].outlet == outlet))) &&
                !(m.panel && outlet >= 0))
                machines[index] = m;
        }
    } else if (key=="workshop_cable_ends") {
        int d, bits[5]; if(in>>d && pc(d) && (in>>bits[0]>>bits[1]>>bits[2]>>bits[3]>>bits[4])
            && std::all_of(bits,bits+5,[](int n){return n>=0&&n<=3;})){
            for(int j=0;j<5;++j){machines[d].ends[j]=static_cast<unsigned char>(bits[j]); machines[d].parts[ATX+j]=bits[j]==3;}
        }
    } else if (key=="workshop_bench_display") {
        int ac,d,on; if(in>>ac>>d>>on && (ac==-1 || (isOutlet(ac)&&compatibleAC(benchScreen.pos,ac)&&(!outletUsed(ac)||benchScreen.outlet==ac))) &&
           (d==-1 || (pc(d)&&videoAvailable(benchMonitorId,d))) && (on==0||on==1)){
            benchScreen.outlet=ac; benchScreen.pc=d;benchScreen.on=on&&ac>=0;
        }
    } else if(key=="workshop_server_move")return serverMoveRead(line);
    else if (key.rfind("workshop_carry",0)==0) return pcCarryRead(line);
    else if (key == "workshop_monitor") {
        int outlet, d, on;
        if (in >> index >> outlet >> d >> on && index >= 0 && index < (int)displays.size() && (outlet==-1||isOutlet(outlet)) && (d == -1 || pc(d)) && (on == 0 || on == 1)) {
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

#include "workshop_adapters.inc"
