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
// Host face locations are measured from the shipped OBJ bounds and the
// exact independent-axis drawAsset3D dimensions above. PSU front is yaw=90°.
struct Connector {
    int host;
    Vector3 face, normal;
    float width, height, housingDepth, plugDepth;
};
struct CableShape {
    int sku;
    Connector a, b;
    Color color;
    const char *sa;
    const char *sb;
};
const CableShape cables[] = {
    {ATX,
     {PSU, {.2806f, .201f, .253f}, {-1, 0, 0}, .050f, .026f, .012f, .026f},
     {Board, {.167f, .084f, .064f}, {0, 1, 0}, .052f, .036f, .013f, .024f},
     {242, 185, 83, 255},
     "БП: ATX",
     "Плата: 24 pin"},
    {EPS,
     {PSU, {.2806f, .201f, .173f}, {-1, 0, 0}, .044f, .026f, .012f, .024f},
     {Board, {-.460f, .077f, -.273f}, {0, 1, 0}, .045f, .030f, .012f, .023f},
     {126, 197, 245, 255},
     "БП: EPS",
     "Плата: CPU 8 pin"},
    {SATAData,
     {Board, {.119f, .084f, .268f}, {0, 1, 0}, .045f, .027f, .010f, .023f},
     {SSD, {.357f, .116f, -.1229f}, {0, 0, 1}, .047f, .025f, .010f, .022f},
     {246, 118, 100, 255},
     "Плата: SATA",
     "SSD: данные"},
    {SATAPower,
     {PSU, {.2806f, .201f, .093f}, {-1, 0, 0}, .050f, .026f, .012f, .025f},
     {SSD, {.451f, .116f, -.1229f}, {0, 0, 1}, .055f, .025f, .010f, .024f},
     {188, 148, 245, 255},
     "БП: SATA",
     "SSD: питание"},
    {FAN,
     {Board, {-.071f, .084f, -.288f}, {0, 1, 0}, .035f, .026f, .009f, .019f},
     {Cooler, {-.2042f, .226f, -.100f}, {1, 0, 0}, .038f, .027f, .010f, .020f},
     {114, 231, 141, 255},
     "Плата: CPU_FAN",
     "Кулер: вентилятор"},
};
// Five lanes and a low grounded clip strip on the bench directly in front of the chassis.
constexpr float cableClipZ = .435f, cableClipTop = .034f, routeY = .087f;
int selectedLooseSku = -1, selectedLooseEnd = -1;
int activePc = -1;
float azimuth = 0, elevation = 1.12f, distance = 1.85f;
// Turntable drag: moving pointer right pulls the object right, hence the camera moves left.
void orbitDrag(Vector2 delta, bool invertX, bool invertY) {
    if (!std::isfinite(delta.x) || !std::isfinite(delta.y))
        return;
    azimuth = std::remainder(azimuth + delta.x * .006f * (invertX ? 1.f : -1.f), 2.f * PI);
    elevation = clampf(elevation + delta.y * .004f * (invertY ? -1.f : 1.f), .35f, 1.43f);
}

std::string note;
enum class HitKind { None, Lid, Part, Cable, LooseCable, Loose };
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
const Connector &endpoint(const CableShape &c, int end) { return end == 0 ? c.a : c.b; }
bool hostPresent(const CableShape &c, int end) { return installed(endpoint(c, end).host); }
bool attached(const CableShape &c, int end) { return hostPresent(c, end) && endOn(c.sku, end); }
bool halfAttached(const CableShape &c) { return attached(c, 0) != attached(c, 1); }
Vector3 socketCenter(const Connector &p) {
    return vadd(p.face, vmul(p.normal, p.housingDepth * .5f - .002f));
}
Vector3 plugCenter(const Connector &p) {
    return vadd(p.face, vmul(p.normal, p.housingDepth + p.plugDepth * .5f - .006f));
}
Vector3 wireContact(const Connector &p) {
    return vadd(plugCenter(p), vmul(p.normal, p.plugDepth * .5f - .002f));
}
Vector3 modelSize(const Connector &p, bool plug) {
    float w = p.width * (plug ? .88f : 1.f), h = p.height * (plug ? .88f : 1.f),
          d = plug ? p.plugDepth : p.housingDepth;
    return p.normal.y > .5f ? Vector3{w, d, h} : Vector3{w, h, d};
}
Vector3 worldSize(const Connector &p, bool plug) {
    Vector3 s = modelSize(p, plug);
    if (std::fabs(p.normal.x) > .5f)
        std::swap(s.x, s.z);
    return s;
}
float socketYaw(const Connector &p) {
    if (p.normal.x > .5f)
        return 90.f;
    if (p.normal.x < -.5f)
        return -90.f;
    return p.normal.z < -.5f ? 180.f : 0.f;
}
Vector3 loosePlugSize(int sku) {
    const auto &c = *cable(sku);
    return {std::max(c.a.width, c.b.width) * .88f, .022f, std::max(c.a.plugDepth, c.b.plugDepth)};
}
Vector3 looseCenter(int sku) {
    auto s = loosePlugSize(sku);
    return {-.42f + (sku - ATX) * .21f, cableClipTop + s.y * .5f, cableClipZ};
}
Vector3 looseContact(int sku) {
    auto s = loosePlugSize(sku);
    return vadd(looseCenter(sku), {0, 0, -s.z * .5f + .002f});
}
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
        for (const auto &c : cables) {
            for (int e = 0; e < 2; e++)
                if (hostPresent(c, e)) {
                    auto &p = endpoint(c, e);
                    bool on = attached(c, e);
                    Vector3 pos = on ? plugCenter(p) : socketCenter(p);
                    Vector3 size = vadd(worldSize(p, on), {.012f, .014f, .012f});
                    consider(result, ray, HitKind::Cable, c.sku, e, -1, at(pos), size);
                }
            if (halfAttached(c)) {
                int free = attached(c, 0) ? 1 : 0;
                consider(result, ray, HitKind::LooseCable, c.sku, free, -1, at(looseCenter(c.sku)),
                         vadd(loosePlugSize(c.sku), {.014f, .014f, .014f}));
            }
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
const char *connectorAsset(int sku, bool top, bool female) {
    static const char *plugTop[] = {"plug_atx_top", "plug_eps_top", "plug_sata_data_top",
                                    "plug_sata_power_top", "plug_fan_top"};
    static const char *plugSide[] = {"plug_atx", "plug_eps", "plug_sata_data", "plug_sata_power", "plug_fan"};
    static const char *socketTop[] = {"socket_atx_top", "socket_eps_top", "socket_sata_data_top",
                                      "socket_sata_power_top", "socket_fan_top"};
    static const char *socketSide[] = {"socket_atx", "socket_eps", "socket_sata_data", "socket_sata_power",
                                       "socket_fan"};
    int i = sku - ATX;
    return female ? (top ? socketTop[i] : socketSide[i]) : (top ? plugTop[i] : plugSide[i]);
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
    if (p.sku == PSU ? drawAsset3D(partAsset(p.sku), at(c), {s.z, s.y, s.x}, 90)
                     : drawAsset3D(partAsset(p.sku), at(c), s))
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
void drawSocket(const CableShape &c, int end) {
    const Connector &p = endpoint(c, end);
    if (!hostPresent(c, end))
        return;
    bool top = p.normal.y > .5f;
    float yaw = top ? 0 : socketYaw(p);
    if (!drawAsset3D(connectorAsset(c.sku, top, true), at(socketCenter(p)), modelSize(p, false), yaw))
        cube(socketCenter(p), worldSize(p, false), caseShadow);
}
void drawMatedPlug(const CableShape &c, int end) {
    const Connector &p = endpoint(c, end);
    bool top = p.normal.y > .5f;
    float yaw = top ? 0 : socketYaw(p) + 180.f;
    if (!drawAsset3D(connectorAsset(c.sku, top, false), at(plugCenter(p)), modelSize(p, true), yaw))
        cube(plugCenter(p), worldSize(p, true), c.color);
}
void drawParkedPlug(const CableShape &c) {
    Vector3 pos = looseCenter(c.sku), size = loosePlugSize(c.sku);
    if (!drawAsset3D(connectorAsset(c.sku, false, false), at(pos), size))
        cube(pos, size, c.color);
    // Colored clip tab identifies the lead even though real plug material stays dark.
    cube({pos.x, cableClipTop + .003f, cableClipZ + .034f}, {.058f, .006f, .013f}, c.color);
    if (selectedLooseSku == c.sku)
        wireBox(pos, vadd(size, {.012f, .012f, .012f}), NC_GREEN);
}
void addPoint(std::vector<Vector3> &p, Vector3 x) {
    if (p.empty() || vlen(vsub(p.back(), x)) > .001f)
        p.push_back(x);
}
void startRoute(std::vector<Vector3> &path, const Connector &p) {
    addPoint(path, wireContact(p));
    addPoint(path, vadd(wireContact(p), vmul(p.normal, .012f)));
}
void endRoute(std::vector<Vector3> &path, const Connector &p) {
    addPoint(path, vadd(wireContact(p), vmul(p.normal, .012f)));
    addPoint(path, wireContact(p));
}
std::vector<Vector3> attachedRoute(const CableShape &c) {
    std::vector<Vector3> p;
    startRoute(p, c.a);
    // The PCB top is y=.077. A raised cable raceway at x=.228 has y=.078,
    // rear retaining strip at z=-.323, drive gap guide at z=-.080.
    switch (c.sku) {
    case ATX:
        addPoint(p, {.208f, routeY, .253f});
        addPoint(p, {.208f, routeY, .064f});
        addPoint(p, {.181f, routeY, .064f});
        break;
    case EPS:
        addPoint(p, {.223f, routeY, .173f});
        addPoint(p, {.223f, routeY, -.323f});
        addPoint(p, {-.46f, routeY, -.323f});
        addPoint(p, {-.46f, routeY, -.299f});
        break;
    case SATAData:
        addPoint(p, {.238f, routeY, .268f});
        addPoint(p, {.238f, routeY, -.079f});
        addPoint(p, {.357f, routeY, -.079f});
        break;
    case SATAPower:
        addPoint(p, {.252f, routeY, .093f});
        addPoint(p, {.252f, routeY, -.067f});
        addPoint(p, {.451f, routeY, -.067f});
        break;
    case FAN:
        addPoint(p, {-.133f, routeY, -.288f});
        addPoint(p, {-.133f, routeY, -.10f});
        break;
    }
    endRoute(p, c.b);
    return p;
}
std::vector<Vector3> parkedRoute(const CableShape &c, int live) {
    const Connector &port = endpoint(c, live);
    std::vector<Vector3> p;
    startRoute(p, port);
    float lane = .208f + (c.sku - ATX) * .010f;
    lane = std::min(lane, .25f);
    if (port.host == PSU) {
        addPoint(p, {lane, routeY, port.face.z});
    } else if (port.host == SSD) {
        addPoint(p, {port.face.x, routeY, -.079f});
        addPoint(p, {lane, routeY, -.079f});
    } else if (port.host == Cooler) {
        addPoint(p, {-.133f, routeY, -.10f});
        addPoint(p, {-.133f, routeY, -.323f});
        addPoint(p, {lane, routeY, -.323f});
    } else if (port.face.z < -.20f) {
        addPoint(p, {port.face.x, routeY, -.323f});
        addPoint(p, {lane, routeY, -.323f});
    } else {
        addPoint(p, {lane, routeY, port.face.z});
    }
    // Drape over the supported front chassis lip, then descend onto the clip strip.
    addPoint(p, {lane, routeY, .313f});
    addPoint(p, {lane, .263f, .348f});
    addPoint(p, {lane, .265f, .365f});
    addPoint(p, {lane, .145f, .393f});
    addPoint(p, {lane, cableClipTop + .008f, .407f});
    Vector3 end = looseContact(c.sku);
    addPoint(p, {end.x, cableClipTop + .008f, .407f});
    addPoint(p, end);
    return p;
}
void drawWireSupports() {
    // Actual molded raceways resting on the chassis, providing visible support for all low runs.
    const Color support{55, 66, 74, 255};
    cube({.228f, .054f, 0}, {.072f, .048f, .67f}, support);
    cube({-.14f, .052f, -.323f}, {.76f, .052f, .027f}, support);
    cube({.355f, .051f, -.079f}, {.255f, .054f, .045f}, support);
    // Small cable retaining fingers are physically attached to the ducts.
    for (float z : {-.29f, -.12f, .09f, .25f})
        cube({.228f, .079f, z}, {.072f, .008f, .014f}, caseMetal);
    for (float x : {-.40f, -.17f, .08f})
        cube({x, .078f, -.323f}, {.015f, .008f, .027f}, caseMetal);
    if (installed(Board))
        cube({-.133f, .080f, -.19f}, {.024f, .012f, .018f}, caseMetal);
    // Low parking clips on the actual ESD workbench surface, not suspended jacks.
    cube({0, cableClipTop * .5f, cableClipZ}, {1.07f, cableClipTop, .080f}, support);
    for (const auto &c : cables) {
        auto p = looseCenter(c.sku);
        cube({p.x, .030f, cableClipZ}, {.078f, .006f, .064f}, caseShadow);
        cube({p.x, .038f, cableClipZ + .035f}, {.060f, .007f, .012f}, c.color);
    }
}
void drawCable(const CableShape &c) {
    for (int e = 0; e < 2; e++)
        if (hostPresent(c, e)) {
            drawSocket(c, e);
            if (attached(c, e))
                drawMatedPlug(c, e);
        }
    bool a = attached(c, 0), b = attached(c, 1);
    if (!a && !b)
        return;
    std::vector<Vector3> route = a && b ? attachedRoute(c) : parkedRoute(c, a ? 0 : 1);
    for (auto &v : route)
        v = at(v);
    drawFlexCableWaypoints(route, FlexCableKind::Internal, c.color, origin().y + .025f);
    if (a != b)
        drawParkedPlug(c);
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
    if (std::fabs(chassis.x) < .54f + size.x * .5f &&
        std::fabs(chassis.z - cableClipZ) < .045f + size.z * .5f)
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
               (attached(*c, h.end) ? " / отключить" : " / подключить");
    }
    if (h.kind == HitKind::LooseCable)
        return std::string(partName[h.sku]) + " / свободный штекер на клипсе" +
               (selectedLooseSku == h.sku ? " / отпустить" : " / взять");
    if (h.kind == HitKind::Loose && h.sku >= 0 && h.sku <= 11)
        return std::string(partName[h.sku]) + " / взять со стола";
    if (h.kind == HitKind::Loose)
        return "Предмет на верстаке / взять";
    return "Наведите курсор на крышку, деталь или разъём.";
}
void clearLooseSelection() { selectedLooseSku = selectedLooseEnd = -1; }
void interact(const Hit &h, Ray ray) {
    int held = parcelHeldSku();
    if (h.kind == HitKind::Loose) {
        if (held >= 0 || selectedLooseSku >= 0) {
            setNote("Освободите руки: положите предмет или отпустите штекер.");
            return;
        }
        setNote(parcelPickLoose(h.id) ? "Предмет взят. Наведите его на совместимое место."
                                      : "Не удалось взять предмет.");
        return;
    }
    if (h.kind == HitKind::None) {
        if (selectedLooseSku >= 0) {
            setNote("Подведите выбранный конец к его свободному разъёму или нажмите Esc.");
            return;
        }
        Vector3 p;
        if (held >= 0 && trayPoint(ray, p)) {
            setNote(parcelDropHeldAt(p) ? "Предмет положен на верстак." : "Место занято.");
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
        if (held >= 0 || selectedLooseSku >= 0) {
            setNote("Освободите руки перед работой с крышкой.");
            return;
        }
        bool open = caseOpen();
        if (open) {
            for (auto &c : cables)
                if (halfAttached(c)) {
                    setNote("Сначала подключите свободные концы или полностью снимите кабели с клипс.");
                    return;
                }
        }
        setNote(workshopServiceSetCase(activePc, !open)
                    ? (open ? "Корпус закрыт." : "Крышка снята, детали доступны.")
                    : "Нельзя изменить крышку: проверьте питание.");
        return;
    }
    if (!caseOpen()) {
        setNote("Сначала снимите боковую крышку.");
        return;
    }
    if (h.kind == HitKind::LooseCable) {
        if (held >= 0) {
            setNote("Освободите руки, чтобы взять свободный штекер.");
            return;
        }
        if (selectedLooseSku == h.sku && selectedLooseEnd == h.end) {
            clearLooseSelection();
            setNote("Штекер оставлен на клипсе.");
            return;
        }
        if (selectedLooseSku >= 0) {
            setNote("Сначала отпустите предыдущий штекер (Esc). ");
            return;
        }
        auto *c = cable(h.sku);
        if (!c || !halfAttached(*c) || attached(*c, h.end))
            return;
        selectedLooseSku = h.sku;
        selectedLooseEnd = h.end;
        setNote("Свободный конец выбран. Щёлкните по соответствующему гнезду.");
        return;
    }
    if (h.kind == HitKind::Part) {
        if (selectedLooseSku >= 0) {
            setNote("Сначала отпустите или подключите свободный конец кабеля.");
            return;
        }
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
        const CableShape *c = cable(h.sku);
        if (!c || !hostPresent(*c, h.end))
            return;
        bool connected = attached(*c, h.end), other = attached(*c, 1 - h.end);
        if (connected) {
            if (held >= 0 || selectedLooseSku >= 0) {
                setNote("Освободите руки перед отсоединением разъёма.");
                return;
            }
            if (workshopServiceSetCableEnd(activePc, h.sku, h.end, false))
                setNote(other ? "Один конец отсоединён и уложен на клипсу. Второй остался подключён."
                              : "Кабель снят полностью и находится в руках.");
            else
                setNote("Нельзя отсоединить кабель в текущем состоянии.");
        } else {
            if (!other && held != h.sku) {
                setNote("Возьмите соответствующий кабель в руки.");
                return;
            }
            if (other && (held >= 0 || selectedLooseSku != h.sku || selectedLooseEnd != h.end)) {
                setNote("Сначала возьмите соответствующий свободный штекер на передней клипсе.");
                return;
            }
            if (!other && selectedLooseSku >= 0) {
                setNote("Отпустите свободный штекер (Esc).");
                return;
            }
            if (workshopServiceSetCableEnd(activePc, h.sku, h.end, true)) {
                clearLooseSelection();
                setNote(other ? "Оба конца подключены, цепь замкнута."
                              : "Первый конец подключён. Возьмите второй штекер на клипсе.");
            } else
                setNote("Не хватает совместимого установленного компонента или выбран неверный кабель.");
        }
    }
}

void leave() {
    clearLooseSelection();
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
    clearLooseSelection();
    azimuth = 0;
    elevation = 1.12f;
    distance = 1.85f;
    hover = {};
    note = "Снимите крышку щелчком. ПК должен быть выключен и обесточен.";
    EnableCursor();
    return true;
}
void serviceReset() {
    clearLooseSelection();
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
    if (!workshopPcAtBench(activePc)) {
        leave();
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (selectedLooseSku >= 0) {
            clearLooseSelection();
            setNote("Свободный штекер оставлен на клипсе.");
            return;
        }
        leave();
        return;
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
        orbitDrag(GetMouseDelta(), settingsServiceInvertX(), settingsServiceInvertY());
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
        drawWireSupports();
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
                   (hover.kind == HitKind::Cable && !endOn(hover.sku, hover.end) &&
                    (held == hover.sku || (selectedLooseSku == hover.sku && selectedLooseEnd == hover.end)));
        Color c = matching ? NC_GREEN : NC_AMBER;
        DrawCubeWiresV(hover.pos, vadd(hover.size, {.018f, .018f, .018f}), c);
        if (matching) {
            Vector3 s = hover.size, q = hover.pos;
            if (hover.kind == HitKind::Part) {
                const auto *p = shape(hover.sku);
                s = p->size;
                q = at(p->center);
            } else if (hover.kind == HitKind::Cable) {
                const auto &pin = endpoint(*cable(hover.sku), hover.end);
                s = worldSize(pin, true);
                q = at(plugCenter(pin));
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
                if (!shown)
                    DrawCubeWiresV(q, s, c);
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
    std::string hand = selectedLooseSku >= 0 ? std::string("Штекер: ") + partName[selectedLooseSku]
                       : held >= 0           ? (held <= 11 ? partName[held] : "Предмет")
                                             : "Пусто";
    float hw = std::min(w - 32.f, 330.f);
    DrawRectangleRec({w - hw - 16, 16, hw, 70}, {8, 14, 23, 226});
    DrawStr(gFontReg, 16, "В руках", w - hw - 3, 26, NC_DIM);
    DrawStr(gFontBold, 20, hand, w - hw - 3, 48, (held >= 0 || selectedLooseSku >= 0) ? NC_CYAN : NC_DIM);
    if (caseOpen() && w >= 1200) {
        DrawRectangleRec({16, 109, 225, 155}, {8, 14, 23, 215});
        DrawStr(gFontBold, 16, "Кабели / состояние", 28, 118, NC_WHITE);
        for (int i = 0; i < 5; i++) {
            auto &c = cables[i];
            int n = int(attached(c, 0)) + int(attached(c, 1));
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
    if (!c || end < 0 || end > 1)
        return origin();
    const auto &p = endpoint(*c, end);
    return at(attached(*c, end) ? plugCenter(p) : socketCenter(p));
}
Vector3 serviceLooseCableTarget(int sku, int end) {
    return cable(sku) && end >= 0 && end < 2 ? at(looseCenter(sku)) : origin();
}
Vector3 serviceLidTarget() { return at(lidCenter(caseOpen())); }
std::vector<ServiceMountProbe> serviceMountProbes() {
    std::vector<ServiceMountProbe> out;
    for (auto &c : cables)
        for (int e = 0; e < 2; e++) {
            const auto &p = endpoint(c, e);
            const auto *host = shape(p.host);
            float yaw = p.host == PSU ? 90.f : 0.f;
            Vector3 size = p.host == PSU ? Vector3{host->size.z, host->size.y, host->size.x} : host->size;
            out.push_back({partAsset(p.host), host->center, size, p.face, p.normal, yaw, c.sku, e});
        }
    return out;
}
int serviceTests() {
    int failures = 0;
    auto check = [&](bool ok, const char *why) {
        printf("%s service bench: %s\n", ok ? "PASS" : "FAIL", why);
        if (!ok)
            failures++;
    };
    const float priorAz = azimuth, priorEl = elevation;
    auto sampleOrbit = [&](bool invertX, bool invertY) {
        azimuth = 0;
        elevation = 1.12f;
        const auto before = serviceCamera();
        orbitDrag({80, 45}, invertX, invertY);
        const auto after = serviceCamera();
        return vsub(after.position, before.position);
    };
    const auto normal = sampleOrbit(false, false), invertedX = sampleOrbit(true, false),
               invertedY = sampleOrbit(false, true), invertedBoth = sampleOrbit(true, true);
    check(normal.x < -.1f && normal.y > 0,
          "default rightward drag moves camera left, vertical motion retained");
    check(invertedX.x > .1f && fabsf(invertedX.y - normal.y) < .0001f,
          "invert X reverses only horizontal orbital camera direction");
    check(invertedY.x < -.1f && invertedY.y < 0 && invertedBoth.x > .1f &&
              fabsf(invertedBoth.y - invertedY.y) < .0001f,
          "invert Y reverses only vertical orbital camera direction");
    orbitDrag({0, 10000}, false, false);
    check(elevation <= 1.43f, "orbit elevation clamp prevents camera flip");
    azimuth = priorAz;
    elevation = priorEl;
    bool allTargetsDistinct = true, hostGeometry = true, seated = true, clear = true, parked = true;
    auto inBox = [](Vector3 p, BoundingBox b, float margin) {
        return p.x >= b.min.x - margin && p.x <= b.max.x + margin && p.y >= b.min.y - margin &&
               p.y <= b.max.y + margin && p.z >= b.min.z - margin && p.z <= b.max.z + margin;
    };
    const auto overlap = [](BoundingBox a, BoundingBox b) {
        return a.min.x < b.max.x && a.max.x > b.min.x && a.min.y < b.max.y && a.max.y > b.min.y &&
               a.min.z < b.max.z && a.max.z > b.min.z;
    };
    for (auto &c : cables) {
        Vector3 a = at(plugCenter(c.a)), b = at(plugCenter(c.b));
        Ray ra{vadd(a, {0, .5f, 0}), {0, -1, 0}}, rb{vadd(b, {0, .5f, 0}), {0, -1, 0}};
        check(GetRayCollisionBox(ra, bounds(a, worldSize(c.a, true))).hit &&
                  GetRayCollisionBox(rb, bounds(b, worldSize(c.b, true))).hit &&
                  !GetRayCollisionBox(ra, bounds(b, worldSize(c.b, true))).hit &&
                  !GetRayCollisionBox(rb, bounds(a, worldSize(c.a, true))).hit,
              c.sa);
        for (int e = 0; e < 2; e++) {
            auto &pin = endpoint(c, e);
            auto *host = shape(pin.host);
            hostGeometry &= host && inBox(pin.face, bounds(host->center, host->size), .006f);
            seated &= overlap(bounds(socketCenter(pin), worldSize(pin, false)),
                              bounds(plugCenter(pin), worldSize(pin, true)));
            for (auto &other : cables)
                for (int oe = 0; oe < 2; oe++)
                    if (c.sku != other.sku || e != oe) {
                        auto &q = endpoint(other, oe);
                        allTargetsDistinct &= !overlap(bounds(plugCenter(pin), worldSize(pin, true)),
                                                       bounds(plugCenter(q), worldSize(q, true)));
                    }
            auto path = parkedRoute(c, e);
            parked &= vlen(vsub(path.back(), looseContact(c.sku))) < .0001f &&
                      std::fabs(looseCenter(c.sku).y - loosePlugSize(c.sku).y * .5f - cableClipTop) < .0001f;
        }
        auto path = attachedRoute(c);
        // Interior routing segments may meet their own plug, but do not pass through raised parts.
        for (size_t i = 2; i + 2 < path.size(); i++) {
            Vector3 a0 = path[i - 1], b0 = path[i];
            float l = vlen(vsub(b0, a0));
            if (l < .001f)
                continue;
            Ray ray{a0, vmul(vsub(b0, a0), 1 / l)};
            for (const auto &part : shapes)
                if (part.sku != Board) {
                    auto hit = GetRayCollisionBox(ray, bounds(part.center, part.size));
                    if (hit.hit && hit.distance > 0 && hit.distance < l - .002f)
                        clear = false;
                }
        }
    }
    check(allTargetsDistinct, "all ten electrical connector endpoints have distinct actual hit boxes");
    check(hostGeometry, "every connector face touches its actual host component bounds");
    check(seated, "plugs overlap socket collar by insertion depth instead of floating above it");
    check(clear, "installed internal lead routes avoid raised component bodies");
    check(parked, "each half-connected loose plug rests on the clip surface and route meets its real tail");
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
        check(!endOn(FAN, 1), "empty socket cannot magically reconnect parked plug");
        Hit parkedHit = click(serviceLooseCableTarget(FAN, 1));
        check(parkedHit.kind == HitKind::LooseCable && selectedLooseSku == FAN && selectedLooseEnd == 1,
              "actual parked plug picked from clip");
        click(serviceCableTarget(FAN, 1));
        check(endOn(FAN, 0) && endOn(FAN, 1) && selectedLooseSku < 0,
              "second end completes electrical cable connection after selecting physical plug");
        Hit ram = click(servicePartTarget(RAM));
        check(ram.kind == HitKind::Part && ram.sku == RAM && !installed(RAM) && parcelHeldSku() == RAM,
              "actual RAM ray hit removes physical component");
        click(servicePartTarget(RAM));
        check(installed(RAM) && parcelHeldSku() < 0, "empty socket ray hit installs corresponding held RAM");
        click(serviceCableTarget(SATAData, 1));
        click(serviceCableTarget(SATAPower, 1));
        click(servicePartTarget(SSD));
        Hit missing = pick(vertical(serviceCableTarget(SATAData, 1)));
        check(!installed(SSD) && parcelHeldSku() == SSD && missing.kind != HitKind::Cable,
              "removed SSD has no floating selectable jack");
        click(servicePartTarget(SSD));
        check(installed(SSD) && parcelHeldSku() < 0, "SSD restored to actual socket");
        click(serviceLooseCableTarget(SATAData, 1));
        click(serviceCableTarget(SATAData, 1));
        click(serviceLooseCableTarget(SATAPower, 1));
        click(serviceCableTarget(SATAPower, 1));
        check(endOn(SATAData, 1) && endOn(SATAPower, 1),
              "parked SATA ends reconnect only after SSD is installed");
        click(serviceLidTarget());
        check(!caseOpen(), "click detached lid closes case");
    }
    serviceReset();
    buildScene();
    return failures;
}
