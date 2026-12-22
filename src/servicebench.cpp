#include "servicebench.hpp"
#include "workshop.hpp"
#include "parcels.hpp"
#include "network.hpp"
#include "player.hpp"
#include "ui_draw.hpp"
#include "settings.hpp"
#include "pc_carry.hpp"
#include "world.hpp"
#include "assets3d.hpp"
#include "flex_cable.hpp"
#include <array>

namespace {
constexpr int Board = 0, CPU = 1, Cooler = 2, RAM = 3, SSD = 4, PSU = 5, NIC = 6;
constexpr int ATX = 7, EPS = 8, SATAData = 9, SATAPower = 10, FAN = 11;
constexpr float caseW = 1.16f, caseD = .76f;
constexpr float deskW = 2.45f, deskD = 1.10f;
const char *partName[] = {"Материнская плата", "Процессор",    "Кулер",         "Оперативная память",
                          "SSD SATA",          "Блок питания", "Сетевая карта", "ATX 24-pin",
                          "EPS CPU 8-pin",     "SATA данные",  "SATA питание",  "CPU_FAN"};
const Color caseMetal{67, 77, 91, 255}, caseShadow{26, 31, 42, 255}, pcb{32, 92, 68, 255},
    silver{162, 178, 188, 255}, socket{139, 155, 167, 255};
struct PartShape {
    int sku;
    Vector3 center, size;
    Color color;
};
const PartShape shapes[] = {
    {Board, {-0.165f, .080f, 0}, {.72f, .025f, .62f}, pcb},
    {CPU, {-.30f, .113f, -.155f}, {.16f, .027f, .16f}, {184, 188, 192, 255}},
    {Cooler, {-.30f, .181f, -.155f}, {.20f, .112f, .20f}, {93, 103, 116, 255}},
    {RAM, {.055f, .151f, -.128f}, {.060f, .12f, .265f}, {36, 113, 91, 255}},
    {SSD, {.405f, .116f, -.212f}, {.245f, .060f, .18f}, {58, 70, 84, 255}},
    {PSU, {.405f, .165f, .17f}, {.255f, .158f, .29f}, {66, 76, 88, 255}},
    {NIC, {-.25f, .144f, .211f}, {.36f, .076f, .12f}, {35, 101, 74, 255}},
};
struct CableShape {
    int sku;
    Vector3 a, b;
    Color color;
    const char *sa;
    const char *sb;
};
// Connectors lie above their receptacles; distinct endpoints are spatially separate.
const CableShape cables[] = {
    {ATX, {.275f, .25f, .26f}, {.185f, .13f, .065f}, {242, 185, 83, 255}, "БП: ATX", "Плата: 24 pin"},
    {EPS, {.29f, .25f, .115f}, {-.46f, .125f, -.273f}, {126, 197, 245, 255}, "БП: EPS", "Плата: CPU 8 pin"},
    {SATAData,
     {.14f, .125f, .285f},
     {.34f, .16f, -.135f},
     {246, 118, 100, 255},
     "Плата: SATA",
     "SSD: данные"},
    {SATAPower, {.51f, .25f, .085f}, {.485f, .16f, -.135f}, {188, 148, 245, 255}, "БП: SATA", "SSD: питание"},
    {FAN,
     {-.08f, .125f, -.302f},
     {-.205f, .245f, -.09f},
     {114, 231, 141, 255},
     "Плата: CPU_FAN",
     "Кулер: вентилятор"},
};
constexpr float socketSize = .054f;
int activePc = -1;
float azimuth = 0, elevation = .98f, distance = 1.85f;
std::string note;
enum class HitKind { None, Lid, Part, Cable, Loose };
struct Hit {
    HitKind kind = HitKind::None;
    int sku = -1, end = -1, id = -1;
    float distance = 1000.f;
    Vector3 pos{}, size{};
};
Hit hover;
Vector3 benchCenter() { return workshopServiceBenchPos(); }
Vector3 origin() { return vadd(benchCenter(), {.42f, 0, 0}); }
Vector3 at(Vector3 p) { return vadd(origin(), p); }
BoundingBox bounds(Vector3 p, Vector3 size) { return {vsub(p, vmul(size, .5f)), vadd(p, vmul(size, .5f))}; }
const PartShape *shape(int sku) {
    if (sku >= 0 && sku < 7)
        return &shapes[sku];
    return nullptr;
}
const CableShape *cable(int sku) {
    if (sku >= ATX && sku <= FAN)
        return &cables[sku - ATX];
    return nullptr;
}
Vector3 lidCenter(bool open) { return open ? Vector3{0, .39f, -.415f} : Vector3{0, .275f, 0}; }
Vector3 lidSize(bool open) { return open ? Vector3{caseW, .58f, .035f} : Vector3{caseW, .035f, caseD}; }
void consider(Hit &best, Ray ray, HitKind kind, int sku, int end, int id, Vector3 pos, Vector3 size) {
    const RayCollision hit = GetRayCollisionBox(ray, bounds(pos, size));
    if (hit.hit && hit.distance >= 0 && hit.distance < best.distance)
        best = {kind, sku, end, id, hit.distance, pos, size};
}
void cube(Vector3 p, Vector3 s, Color c) { DrawCubeV(at(p), s, c); }
void wireBox(Vector3 p, Vector3 s, Color c) { DrawCubeWiresV(at(p), s, c); }
void line(Vector3 a, Vector3 b, Color c) { DrawLine3D(at(a), at(b), c); }
void thick(Vector3 a, Vector3 b, float r, Color color) { DrawCylinderEx(at(a), at(b), r, r, 6, color); }
bool installed(int sku) { return activePc >= 0 && workshopServicePart(activePc, sku); }
bool endOn(int sku, int end) { return activePc >= 0 && workshopServiceCableEnd(activePc, sku, end); }
bool caseOpen() { return activePc >= 0 && workshopServiceCaseOpen(activePc); }
bool safe() { return activePc >= 0 && workshopServiceCanWork(activePc); }
void setNote(const std::string &msg) { note = msg; }
// Enlarged, but grounded in the shared bench coordinate system. Selection uses these exact AABBs.
Hit pick(Ray ray) {
    Hit result;
    bool open = caseOpen();
    consider(result, ray, HitKind::Lid, -1, -1, -1, at(lidCenter(open)), lidSize(open));
    if (open) {
        for (const auto &p : shapes) {
            // No CPU click-through when cooler covers the socket. Empty sockets remain individually aimable.
            if (p.sku == CPU && installed(Cooler))
                continue;
            if (p.sku == Cooler && !installed(Cooler) && parcelHeldSku() != Cooler)
                continue;
            Vector3 center = p.center, size = p.size;
            if (!installed(p.sku)) {
                center.y -= size.y * .4f;
                size.y = std::max(.014f, size.y * .18f);
            }
            consider(result, ray, HitKind::Part, p.sku, -1, -1, at(center), size);
        }
        for (const auto &c : cables)
            for (int e = 0; e < 2; ++e) {
                Vector3 pos = e == 0 ? c.a : c.b;
                consider(result, ray, HitKind::Cable, c.sku, e, -1, at(pos), {socketSize, .060f, socketSize});
            }
    }
    for (const auto &p : parcelLooseViews()) {
        Vector3 relative = vsub(p.pos, benchCenter());
        if (std::fabs(relative.x) > deskW * .5f || std::fabs(relative.z) > deskD * .5f ||
            relative.y < -.12f || relative.y > .45f)
            continue;
        consider(result, ray, HitKind::Loose, p.sku, -1, p.id, p.pos, vadd(p.size, {.018f, .018f, .018f}));
    }
    return result;
}
const char *partAsset(int sku) {
    const char *keys[] = {"motherboard", "cpu",        "cooler",     "ram",        "ssd",        "psu",
                          "nic",         "cable_coil", "cable_coil", "cable_coil", "cable_coil", "cable_coil",
                          "pc_case",     "monitor",    "desk",       "rack",       "switch",     "router"};
    return sku >= 0 && sku < 18 ? keys[sku] : nullptr;
}
const char *connectorAsset(int sku) {
    const char *keys[] = {"plug_atx_top", "plug_eps_top", "plug_sata_data_top", "plug_sata_power_top",
                          "plug_fan_top"};
    return sku >= ATX && sku <= FAN ? keys[sku - ATX] : "plug";
}
Vector3 connectorSize(int sku) {
    switch (sku) {
    case ATX:
        return {.056f, .044f, .037f};
    case EPS:
        return {.046f, .044f, .041f};
    case SATAData:
        return {.052f, .033f, .025f};
    case SATAPower:
        return {.054f, .034f, .028f};
    case FAN:
        return {.039f, .034f, .031f};
    default:
        return {socketSize, .042f, socketSize};
    }
}
void drawPart(const PartShape &p) {
    const Vector3 c = p.center, s = p.size;
    if (!installed(p.sku)) {
        Vector3 flat = c;
        flat.y -= s.y * .4f;
        wireBox(flat, {s.x, .014f, s.z}, Shade(socket, .78f));
        for (float dx : {-.45f, .45f})
            for (float dz : {-.45f, .45f})
                cube({flat.x + s.x * dx, flat.y, flat.z + s.z * dz}, {.012f, .008f, .012f}, socket);
        return;
    }
    if (drawAsset3D(partAsset(p.sku), at(c), s))
        return;
    cube(c, s, p.color);
    wireBox(c, s, Shade(p.color, 1.3f));
    if (p.sku == Board) {
        for (int i = 0; i < 9; i++) {
            float z = -.27f + i * .064f;
            line({-.48f, .093f, z}, {.13f, .093f, z + .015f}, {58, 147, 103, 255});
            cube({-.47f, .10f, z}, {.026f, .018f, .026f}, {34, 40, 47, 255});
        }
        cube({.01f, .108f, .285f}, {.30f, .034f, .04f}, caseShadow);
        for (int i = 0; i < 8; i++)
            cube({-.50f, .101f, -.30f + i * .080f}, {.013f, .02f, .045f}, silver);
    } else if (p.sku == CPU) {
        cube(vadd(c, {0, .016f, 0}), {.136f, .007f, .136f}, silver);
        cube(vadd(c, {0, .021f, 0}), {.092f, .004f, .084f}, {114, 125, 133, 255});
    } else if (p.sku == Cooler) {
        for (int i = 0; i < 8; i++)
            cube({c.x - .084f + i * .024f, c.y + .018f, c.z}, {.007f, .13f, .193f}, silver);
        const Vector3 top = at(vadd(c, {0, .088f, 0}));
        DrawCylinder(top, .085f, .085f, .015f, 24, caseShadow);
        for (int i = 0; i < 6; i++) {
            float a = i * PI / 3;
            Vector3 a0 = at(vadd(c, {0, .105f, 0})),
                    b0 = at(vadd(c, {.065f * cosf(a), .105f, .065f * sinf(a)}));
            DrawCylinderEx(a0, b0, .012f, .02f, 4, {99, 110, 121, 255});
        }
        DrawCylinder(at(vadd(c, {0, .106f, 0})), .025f, .025f, .014f, 16, silver);
    } else if (p.sku == RAM) {
        for (int i = 0; i < 5; i++)
            cube({c.x - .032f, c.y + .009f, c.z - .10f + i * .047f}, {.012f, .068f, .037f}, caseShadow);
        cube({c.x, c.y - .049f, c.z}, {.062f, .009f, .25f}, {206, 171, 70, 255});
    } else if (p.sku == SSD) {
        cube(vadd(c, {0, .034f, 0}), {.18f, .005f, .115f}, {153, 169, 184, 255});
        for (float dx : {-.105f, .105f})
            for (float dz : {-.07f, .07f})
                cube(vadd(c, {dx, .034f, dz}), {.012f, .008f, .012f}, silver);
    } else if (p.sku == PSU) {
        for (int i = 0; i < 8; i++)
            cube({c.x - .109f + i * .031f, c.y + .082f, c.z}, {.012f, .004f, .235f}, caseShadow);
        cube(vadd(c, {0, .083f, -.108f}), {.17f, .005f, .04f}, silver);
    } else if (p.sku == NIC) {
        cube(vadd(c, {.02f, .041f, 0}), {.09f, .015f, .075f}, caseShadow);
        cube(vadd(c, {-.16f, 0, .005f}), {.045f, .084f, .12f}, silver);
        cube(vadd(c, {-.174f, .008f, .055f}), {.036f, .065f, .025f}, caseShadow);
    }
}
void drawCable(const CableShape &c) {
    const bool a = endOn(c.sku, 0), b = endOn(c.sku, 1);
    const Vector3 size = connectorSize(c.sku);
    auto plug = [&](Vector3 p) {
        if (!drawAsset3D(connectorAsset(c.sku), at(p), size))
            cube(p, size, c.color);
        // The socket under the mouse is highlighted below; avoid a permanent
        // neon wire box around every connector on an assembled board.
    };
    for (int e = 0; e < 2; e++) {
        Vector3 p = e == 0 ? c.a : c.b;
        bool on = e == 0 ? a : b;
        if (on)
            plug(p);
        else {
            cube(vadd(p, {0, -.015f, 0}), {size.x, .016f, size.z}, caseShadow);
            cube(vadd(p, {0, -.006f, 0}), {size.x*.64f, .004f, size.z*.65f}, {25,31,34,255});
        }
    }
    if (!a && !b)
        return;
    Vector3 x = c.a, z = c.b;
    if (!a)
        x = vadd(x, {-.045f, .045f, 0});
    if (!b)
        z = vadd(z, {.045f, .045f, 0});
    // Shared flexible insulated cable with actual upward plug exits and board clearance.
    drawFlexCable(at(vadd(x, {0, size.y * .35f, 0})), {0, 1, 0}, at(vadd(z, {0, size.y * .35f, 0})),
                  {0, 1, 0}, FlexCableKind::Internal, c.color, origin().y + .10f, false);
    if (a != b)
        plug(a ? z : x);
}

bool trayPoint(Ray ray, Vector3 &world) {
    const Vector3 o = benchCenter();
    if (std::fabs(ray.direction.y) < .0001f)
        return false;
    float t = (o.y + .045f - ray.position.y) / ray.direction.y;
    if (t <= 0 || t > 5.f)
        return false;
    world = vadd(ray.position, vmul(ray.direction, t));
    Vector3 l = vsub(world, o);
    // The chassis footprint cannot be used as a loose parts tray.
    const int held = parcelHeldSku();
    const Vector3 size = held >= 0 ? parcelSkuSize(held) : Vector3{.1f, .05f, .1f};
    if (std::fabs(l.x) > deskW * .5f - size.x * .5f - .025f ||
        std::fabs(l.z) > deskD * .5f - size.z * .5f - .025f)
        return false;
    Vector3 chassis = vsub(world, origin());
    if (std::fabs(chassis.x) < caseW * .5f + size.x * .5f + .025f &&
        std::fabs(chassis.z) < caseD * .5f + size.z * .5f + .025f)
        return false;
    // Fixed bench monitor stand occupies left-rear portion of the countertop.
    if (std::fabs(l.x + .65f) < .28f && std::fabs(l.z + .21f) < .18f)
        return false;
    for (auto loose : parcelLooseViews())
        if (std::fabs(loose.pos.x - world.x) < (loose.size.x + size.x) * .5f + .025f &&
            std::fabs(loose.pos.z - world.z) < (loose.size.z + size.z) * .5f + .025f &&
            std::fabs(loose.pos.y - o.y) < .3f)
            return false;
    world.y = o.y + size.y * .5f + .025f;
    return true;
}
std::string hoverName(const Hit &h) {
    if (h.kind == HitKind::Lid)
        return caseOpen() ? "Боковая крышка: установить" : "Боковая крышка: снять";
    if (h.kind == HitKind::Part)
        return std::string(partName[h.sku]) + (installed(h.sku) ? " / снять" : " / установить");
    if (h.kind == HitKind::Cable) {
        auto *c = cable(h.sku);
        return std::string(partName[h.sku]) + " / " + (h.end == 0 ? c->sa : c->sb) +
               (endOn(h.sku, h.end) ? " / отключить" : " / подключить");
    }
    if (h.kind == HitKind::Loose && h.sku >= 0 && h.sku <= 11)
        return std::string(partName[h.sku]) + " / взять со стола";
    if (h.kind == HitKind::Loose)
        return "Предмет на верстаке / взять";
    return "Наведите курсор на крышку, деталь или разъём.";
}
void interact(const Hit &h, Ray ray) {
    int held = parcelHeldSku();
    if (h.kind == HitKind::Loose) {
        if (held >= 0) {
            setNote("Руки заняты. Положите предмет на свободную часть верстака.");
            return;
        }
        setNote(parcelPickLoose(h.id) ? "Предмет взят. Наведите его на совместимое место."
                                      : "Не удалось взять предмет.");
        return;
    }
    if (h.kind == HitKind::None) {
        Vector3 p;
        if (held >= 0 && trayPoint(ray, p)) {
            setNote(parcelDropHeldAt(p) ? "Предмет положен на верстак."
                                        : "Место занято или предмет не удалось положить.");
            return;
        }
        setNote(held >= 0 ? "Щёлкните по подходящему гнезду или свободной поверхности сбоку."
                          : "Выберите предмет, сокет или крышку.");
        return;
    }
    if (!safe()) {
        setNote("Сначала выключите ПК и отсоедините питание на верстаке.");
        return;
    }
    if (h.kind == HitKind::Lid) {
        if (held >= 0) {
            setNote("Освободите руки, прежде чем работать с крышкой.");
            return;
        }
        bool open = caseOpen();
        setNote(workshopServiceSetCase(activePc, !open)
                    ? (open ? "Корпус закрыт." : "Крышка снята, детали доступны.")
                    : "Нельзя изменить крышку: проверьте кабели и питание.");
        return;
    }
    if (!caseOpen()) {
        setNote("Сначала снимите боковую крышку.");
        return;
    }
    if (h.kind == HitKind::Part) {
        if (installed(h.sku)) {
            if (held >= 0) {
                setNote("Освободите руки перед снятием детали.");
                return;
            }
            setNote(workshopServiceRemovePart(activePc, h.sku)
                        ? "Деталь снята и находится в руках."
                        : "Сначала отсоедините связанные кабели или компоненты.");
        } else {
            if (held != h.sku) {
                setNote("Возьмите подходящую деталь с верстака или из зоны доставки.");
                return;
            }
            setNote(workshopServiceInstallPart(activePc, h.sku)
                        ? "Деталь установлена в гнездо."
                        : "Сначала установите необходимые компоненты.");
        }
        return;
    }
    if (h.kind == HitKind::Cable) {
        bool connected = endOn(h.sku, h.end), other = endOn(h.sku, 1 - h.end);
        if (connected) {
            if (held >= 0) {
                setNote("Освободите руки, чтобы отсоединить разъём.");
                return;
            }
            if (workshopServiceSetCableEnd(activePc, h.sku, h.end, false))
                setNote(other ? "Один конец отсоединён. Второй остался в гнезде."
                              : "Кабель снят полностью и находится в руках.");
            else
                setNote("Нельзя отсоединить кабель в текущем состоянии.");
        } else {
            if (!other && held != h.sku) {
                setNote("Возьмите соответствующий кабель в руки.");
                return;
            }
            if (other && held >= 0) {
                setNote("Освободите руки для подключения свободного конца.");
                return;
            }
            if (workshopServiceSetCableEnd(activePc, h.sku, h.end, true))
                setNote(other ? "Оба конца подключены, цепь замкнута."
                              : "Первый конец подключён. Подсоедините второй разъём.");
            else
                setNote("Не хватает совместимых установленных деталей или выбран неверный кабель.");
        }
    }
}
void leave() {
    activePc = -1;
    hover = {};
    note.clear();
    DisableCursor();
    playerSuppressLook(.18);
}
} // namespace

bool serviceActive() { return activePc >= 0; }
bool serviceOpen(int pc) {
    if (pc < 0 || pc >= (int)gDevs.size() || gDevs[pc].kind != "pc" || !workshopPcAtBench(pc) ||
        hypotf(gPlayer.feet.x - benchCenter().x, gPlayer.feet.z - benchCenter().z) > 3.f)
        return false;
    activePc = pc;
    azimuth = 0;
    elevation = .98f;
    distance = 1.85f;
    hover = {};
    note = "Снимите крышку щелчком. ПК должен быть выключен и обесточен.";
    EnableCursor();
    return true;
}
void serviceReset() {
    activePc = -1;
    hover = {};
    note.clear();
}
Camera3D serviceCamera() {
    Camera3D cam{};
    Vector3 dest = at({-.25f, .12f, 0});
    float r = distance * cosf(elevation);
    cam.position = vadd(dest, {r * sinf(azimuth), distance * sinf(elevation), r * cosf(azimuth)});
    cam.target = dest;
    cam.up = {0, 1, 0};
    cam.fovy = 49;
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}
void serviceUpdate(float) {
    if (!serviceActive())
        return;
    if (!workshopPcAtBench(activePc) || IsKeyPressed(KEY_ESCAPE)) {
        leave();
        return;
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
        Vector2 delta = GetMouseDelta();
        azimuth += delta.x * .006f;
        elevation = clampf(elevation + delta.y * .004f, .35f, 1.43f);
    }
    distance = clampf(distance - GetMouseWheelMove() * .13f, .87f, 2.4f);
    Ray ray = GetScreenToWorldRay(GetMousePosition(), serviceCamera());
    hover = pick(ray);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsKeyPressed(settingsKey(GameAction::Use)))
        interact(hover, ray);
}
void serviceDrawWorld() {
    if (!serviceActive())
        return;
    // File-based steel chassis, on the same ESD mat and preserving physical hit positions.
    if (!drawAsset3D("bench_open", at({0, .13f, 0}), {caseW, .26f, caseD})) {
        cube({0, .038f, 0}, {caseW, .076f, caseD}, caseShadow);
        for (float x : {-caseW * .5f + .015f, caseW * .5f - .015f})
            cube({x, .13f, 0}, {.03f, .20f, caseD}, caseMetal);
        for (float z : {-caseD * .5f + .015f, caseD * .5f - .015f})
            cube({0, .13f, z}, {caseW, .20f, .03f}, caseMetal);
    }
    artContactShadow(at({0, .004f, 0}), caseW * .51f, caseD * .53f, .18f);
    if (caseOpen()) {
        for (const auto &p : shapes)
            drawPart(p);
        for (const auto &c : cables)
            drawCable(c);
        if (!drawAsset3D("bench_lid_upright", at(lidCenter(true)), lidSize(true))) {
            cube(lidCenter(true), lidSize(true), caseMetal);
            wireBox(lidCenter(true), lidSize(true), silver);
        }
    } else {
        if (!drawAsset3D("bench_lid_flat", at(lidCenter(false)), lidSize(false))) {
            cube(lidCenter(false), lidSize(false), caseMetal);
            wireBox(lidCenter(false), lidSize(false), silver);
        }
    }
    // Two side trays sit entirely on the real countertop, clear of the chassis and monitor stand.
    for (Vector3 p : {Vector3{-1.18f, .008f, .34f}, Vector3{-1.37f, .008f, -.21f}}) {
        Vector3 size = p.z > 0 ? Vector3{.68f, .016f, .30f} : Vector3{.29f, .016f, .44f};
        cube(p, size, {42, 59, 68, 255});
        wireBox(vadd(p, {0, .005f, 0}), size, Shade(NC_CYAN, .5f));
    }
    const int held = parcelHeldSku();
    bool matching = false;
    if (hover.kind != HitKind::None) {
        matching = (hover.kind == HitKind::Part && held == hover.sku && !installed(hover.sku)) ||
                   (hover.kind == HitKind::Cable && held == hover.sku && !endOn(hover.sku, hover.end));
        Color c = matching ? NC_GREEN : NC_AMBER;
        DrawCubeWiresV(hover.pos, vadd(hover.size, {.018f, .018f, .018f}), c);
        if (matching) {
            Vector3 s = hover.size, q = hover.pos;
            if (hover.kind == HitKind::Part) {
                const auto *p = shape(hover.sku);
                s = p->size;
                q = at(p->center);
            }
            DrawCubeV(q, s, {c.r, c.g, c.b, 72});
        }
    }
    if (held >= 0 && !matching) {
        Ray ray = GetScreenToWorldRay(GetMousePosition(), serviceCamera());
        float y = origin().y + .42f;
        if (std::fabs(ray.direction.y) > .005f) {
            float t = (y - ray.position.y) / ray.direction.y;
            if (t > .15f && t < 3.f) {
                Vector3 q = vadd(ray.position, vmul(ray.direction, t));
                Vector3 s = parcelSkuSize(held);
                Color c = CABLE_PALETTE[held % 7];
                const char *model = partAsset(held);
                bool shown = false;
                if (model) {
                    if (held == RAM)
                        shown = drawAsset3D(model, q, {s.z, s.y, s.x}, 90);
                    else
                        shown = drawAsset3D(model, q, s);
                }
                if (!shown)
                    DrawCubeV(q, s, {c.r, c.g, c.b, 100});
                if (!shown) DrawCubeWiresV(q, s, c);
            }
        }
    }
}
void serviceDrawHud() {
    if (!serviceActive())
        return;
    const float w = GetScreenWidth(), h = GetScreenHeight();
    const std::string title = "Верстак / " + gDevs[activePc].label;
    DrawRectangleRec({16, 16, std::min(w - 32.f, 510.f), 83}, {8, 14, 23, 230});
    DrawStr(gFontBold, 24, title, 30, 27, NC_WHITE);
    DrawStr(gFontReg, 16,
            safe() ? "ПК обесточен — обслуживание доступно" : "Остановите питание перед обслуживанием", 30,
            61, safe() ? NC_GREEN : NC_RED);
    int held = parcelHeldSku();
    std::string hand = held >= 0 ? (held <= 11 ? partName[held] : "Предмет") : "Пусто";
    float hw = std::min(w - 32.f, 330.f);
    DrawRectangleRec({w - hw - 16, 16, hw, 70}, {8, 14, 23, 226});
    DrawStr(gFontReg, 16, "В руках", w - hw - 3, 26, NC_DIM);
    DrawStr(gFontBold, 20, hand, w - hw - 3, 48, held >= 0 ? NC_CYAN : NC_DIM);
    if (caseOpen() && w >= 1200) {
        DrawRectangleRec({16, 109, 225, 155}, {8, 14, 23, 215});
        DrawStr(gFontBold, 16, "Кабели / состояние", 28, 118, NC_WHITE);
        for (int i = 0; i < 5; i++) {
            auto &c = cables[i];
            int n = int(endOn(c.sku, 0)) + int(endOn(c.sku, 1));
            float y = 144.f + i * 21.f;
            DrawRectangle(29, (int)y + 4, 10, 10, c.color);
            DrawStr(gFontReg, 14, partName[c.sku], 46, y, NC_DIM);
            DrawStr(gFontBold, 14, fmt("%d/2", n), 188, y, n == 2 ? NC_GREEN : n == 1 ? NC_AMBER : NC_DIM);
        }
    }
    // Small projection labels only for the two trays; the hovered physical target receives a tooltip.
    for (Vector3 tray : {Vector3{-1.18f, .06f, .46f}, Vector3{-1.37f, .06f, -.01f}}) {
        Vector2 p = GetWorldToScreen(at(tray), serviceCamera());
        if (p.x > 80 && p.x < w - 80 && p.y > 100 && p.y < h - 150)
            DrawStrCentered(gFontReg, 13, "Лоток деталей", p.x, p.y, NC_DIM);
    }
    float bw = std::min(w - 32.f, 940.f), bx = (w - bw) * .5f, by = h - 124;
    DrawRectangleRec({bx, by, bw, 108}, {8, 14, 23, 235});
    DrawRectangleLinesEx({bx, by, bw, 108}, 1.5f, hover.kind == HitKind::None ? NC_DIM : NC_AMBER);
    DrawStr(gFontBold, 17, hoverName(hover), bx + 14, by + 10, NC_WHITE);
    DrawStr(gFontReg, 15, note, bx + 14, by + 39, NC_CYAN);
    DrawStr(
        gFontReg, 14,
        "ЛКМ — действие / положить на лоток    ПКМ (удерживать) — ракурс    Колесо — масштаб    Esc — выйти",
        bx + 14, by + 77, NC_DIM);
}
Vector3 servicePartTarget(int sku) {
    auto *p = shape(sku);
    if (!p)
        return origin();
    Vector3 pos = p->center;
    if (!installed(sku))
        pos.y -= p->size.y * .4f;
    return at(pos);
}
Vector3 serviceCableTarget(int sku, int end) {
    auto *c = cable(sku);
    return c ? at(end == 0 ? c->a : c->b) : origin();
}
Vector3 serviceLidTarget() { return at(lidCenter(caseOpen())); }
int serviceTests() {
    int failures = 0;
    auto check = [&](bool ok, const char *why) {
        printf("%s service bench: %s\n", ok ? "PASS" : "FAIL", why);
        if (!ok)
            failures++;
    };
    for (const auto &c : cables) {
        Vector3 a = at(c.a), b = at(c.b);
        Ray ra{vadd(a, {0, .5f, 0}), {0, -1, 0}}, rb{vadd(b, {0, .5f, 0}), {0, -1, 0}};
        bool distinct = GetRayCollisionBox(ra, bounds(a, {socketSize, .06f, socketSize})).hit &&
                        GetRayCollisionBox(rb, bounds(b, {socketSize, .06f, socketSize})).hit &&
                        !GetRayCollisionBox(ra, bounds(b, {socketSize, .06f, socketSize})).hit &&
                        !GetRayCollisionBox(rb, bounds(a, {socketSize, .06f, socketSize})).hit;
        check(distinct, c.sa);
    }
    bool allTargetsDistinct = true;
    for (const auto &a : cables)
        for (const auto &b : cables)
            for (int i = 0; i < 2; i++)
                for (int j = 0; j < 2; j++)
                    if (a.sku != b.sku || i != j) {
                        Vector3 x = i ? a.b : a.a, y = j ? b.b : b.a;
                        if (std::fabs(x.x - y.x) < socketSize && std::fabs(x.z - y.z) < socketSize)
                            allTargetsDistinct = false;
                    }
    check(allTargetsDistinct, "all ten electrical connector endpoints have distinct hit boxes");
    Vector3 o = origin(), drop{};
    Ray tray{vadd(o, {-1.18f, 1, .34f}), {0, -1, 0}}, chassis{vadd(o, {0, 1, 0}), {0, -1, 0}};
    check(trayPoint(tray, drop) && !trayPoint(chassis, drop),
          "loose parts can be dropped on side tray but not inside chassis");
    check(!serviceOpen(-1), "cannot enter bench without a valid docked computer");
    buildScene();
    const int d = findDevice("pc1");
    workshopRead(fmt("workshop_machine %d -1 0 0 1 1 1 1 1 1 1 1 1 1 1 1", d));
    workshopRead("workshop_monitor 0 7 -1 1");
    disconnectPort(findPort("pc1", "eth0"));
    bool docked = pcCarryBegin(d) && pcCarryPlace(PcDeskService, {.60f, 0, -4.25f}, 0);
    check(docked, "physical PC delivered to service bench for ray interactions");
    if (docked) {
        activePc = d;
        auto vertical = [&](Vector3 p) { return Ray{vadd(p, {0, .7f, 0}), {0, -1, 0}}; };
        auto click = [&](Vector3 p) {
            Ray ray = vertical(p);
            Hit hit = pick(ray);
            interact(hit, ray);
            return hit;
        };
        Hit lid = click(serviceLidTarget());
        check(lid.kind == HitKind::Lid && caseOpen(), "actual lid hit removes cover");
        Hit e0 = click(serviceCableTarget(FAN, 0));
        check(e0.kind == HitKind::Cable && e0.sku == FAN && e0.end == 0 && !endOn(FAN, 0) && endOn(FAN, 1) &&
                  parcelHeldSku() < 0,
              "first ray-hit fan cable end independently disconnected");
        Hit e1 = click(serviceCableTarget(FAN, 1));
        check(e1.kind == HitKind::Cable && e1.sku == FAN && e1.end == 1 && !endOn(FAN, 0) && !endOn(FAN, 1) &&
                  parcelHeldSku() == FAN,
              "second end releases physical cable into hands");
        click(at({-1.18f, .04f, .34f}));
        auto loose = parcelLooseViews();
        check(parcelHeldSku() < 0 && !loose.empty(), "ray click on tray drops held cable");
        if (!loose.empty()) {
            Hit l = click(loose.front().pos);
            check(l.kind == HitKind::Loose && parcelHeldSku() == FAN,
                  "ray picks loose cable by physical parcel ID");
        }
        click(serviceCableTarget(FAN, 0));
        check(endOn(FAN, 0) && !endOn(FAN, 1) && parcelHeldSku() < 0,
              "first end consumes held cable, second remains unattached");
        click(serviceCableTarget(FAN, 1));
        check(endOn(FAN, 0) && endOn(FAN, 1), "second end completes electrical cable connection");
        Hit ram = click(servicePartTarget(RAM));
        check(ram.kind == HitKind::Part && ram.sku == RAM && !installed(RAM) && parcelHeldSku() == RAM,
              "actual RAM ray hit removes physical component");
        click(servicePartTarget(RAM));
        check(installed(RAM) && parcelHeldSku() < 0, "empty socket ray hit installs corresponding held RAM");
        click(serviceLidTarget());
        check(!caseOpen(), "click detached lid closes case");
    }
    serviceReset();
    buildScene();
    return failures;
}
