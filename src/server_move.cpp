#include "server_move.hpp"
#include "network.hpp"
#include "player.hpp"
#include "pc_carry.hpp"
#include "parcels.hpp"
#include "cabling.hpp"
#include "world.hpp"
#include "workshop.hpp"
#include "config.hpp"
#include "assets3d.hpp"
#include "app.hpp"
#include "ui_draw.hpp"
#include "plug_visibility.hpp"
#include <raymath.h>
#include <rlgl.h>
#include <sstream>
#include <ostream>
#include <iomanip>

namespace {
constexpr float reach = 3.f, halfW = .47f, halfD = .35f, halfH = .085f;
int supportId = ServerOriginalRack, rotation = 3, carriedRotation = 3;
bool carrying = false;
Vector3 dockCenter = ServerOriginalCenter, pickupAnchor{};
double pickupAt = -1;
struct Preview {
    bool target = false, valid = false;
    int support = -1, rot = 0;
    Vector3 pos{};
    std::string reason;
};
Preview preview;
Vector3 turn(Vector3 p, int r) {
    switch ((r % 4 + 4) % 4) {
    case 1:
        return {p.z, p.y, -p.x};
    case 2:
        return {-p.x, p.y, -p.z};
    case 3:
        return {-p.z, p.y, p.x};
    default:
        return p;
    }
}
Vector3 local(Vector3 p, int rot, Vector3 q) { return vadd(p, turn(q, rot)); }
AABB2 footprint(Vector3 p, int r) {
    float w = halfW, d = halfD + .055f;
    if (r % 2)
        std::swap(w, d);
    return {p.x - w, p.z - d, p.x + w, p.z + d};
}
bool overlaps(AABB2 a, AABB2 b, float g = .025f) {
    return a.x0 < b.x1 + g && a.x1 > b.x0 - g && a.z0 < b.z1 + g && a.z1 > b.z0 - g;
}
bool validServer() { return serverMoveDev() >= 0; }
bool deskId(int id) {
    if (id == ServerOriginalRack)
        return false;
    for (auto &s : workshopServerSupports())
        if (s.id == id)
            return !s.rack;
    return id == PcDeskLeft || id == PcDeskRight || id == PcDeskService;
}
std::vector<ServerSupport> supports() {
    auto out = workshopServerSupports();
    out.push_back(
        {ServerOriginalRack, {-7.81f, -1.75f, -7.03f, -.65f}, ServerOriginalCenter, 1.43f, 3, true});
    out.push_back({PcDeskLeft, {-5.65f, -4.29f, -2.95f, -3.11f}, {}, .79f, 0, false});
    out.push_back({PcDeskRight, {2.95f, -4.29f, 5.65f, -3.11f}, {}, .79f, 0, false});
    out.push_back({PcDeskService, {-1.225f, -4.80f, 1.225f, -3.70f}, {}, PcServiceDesk.y, 0, false});
    return out;
}
void report(std::string *out, const std::string &s) {
    if (out)
        *out = s;
}
bool within(AABB2 a, AABB2 b, float gap = .025f) {
    return a.x0 >= b.x0 + gap && a.x1 <= b.x1 - gap && a.z0 >= b.z0 + gap && a.z1 <= b.z1 - gap;
}
bool solve(int id, Vector3 &p, int &rot, std::string &why) {
    if (!validServer() || rot < 0 || rot > 3 || !std::isfinite(p.x) || !std::isfinite(p.y) ||
        !std::isfinite(p.z)) {
        why = "Некорректное место установки.";
        return false;
    }
    auto list = supports();
    auto it = std::find_if(list.begin(), list.end(), [&](const ServerSupport &s) { return s.id == id; });
    if (it == list.end()) {
        why = "Выберите стойку или свободный стол.";
        return false;
    }
    if (it->rack) {
        p = it->center;
        rot = it->rotation;
        p.y = it->topY + halfH;
        if (id == ServerOriginalRack)
            p = ServerOriginalCenter;
        return workshopServerDockFree(id, footprint(p, rot), why);
    }
    p.y = it->topY + halfH;
    AABB2 b = footprint(p, rot);
    if (!within(b, it->bounds)) {
        why = "Сервер должен целиком помещаться на столе.";
        return false;
    }
    if (pcCarryOccupied(b)) {
        why = "Место занято системным блоком.";
        return false;
    }
    return workshopServerDockFree(id, b, why);
}
void relocate(int id, Vector3 p, int r) {
    const int d = serverMoveDev();
    if (d < 0)
        return;
    dockCenter = p;
    supportId = id;
    rotation = r;
    gDevs[d].body = p;
    gDevs[d].labelPos = local(p, r, {0, .385f, -.42f});
    // Integrated strip moves with chassis, preserving port order, MAC/IP/VLAN/links.
    for (int pi : gDevs[d].ports) {
        if (pi < 0 || pi >= (int)gPorts.size())
            continue;
        auto &port = gPorts[pi];
        if (port.parent >= 0)
            continue;
        const float x = port.name == "eth1" ? .18f : -.18f;
        port.pos = local(p, r, {x, .245f, -.403f});
        port.normal = turn({0, 0, -1}, r);
    }
}
Preview aim() {
    Preview out;
    out.rot = carriedRotation;
    if (!carrying)
        return out;
    Camera3D c = playerCamera();
    Vector3 f = playerForward();
    Ray ray{c.position, f};
    float closest = reach + .001f;
    for (auto &s : supports()) {
        float dist = 0;
        Vector3 p;
        if (s.rack) {
            // Aim at the rack opening: placement snaps to reserved lower slot (original top slot).
            float bot = s.id == ServerOriginalRack ? 1.39f : .28f,
                  top = s.id == ServerOriginalRack ? 1.90f : .78f;
            RayCollision h =
                GetRayCollisionBox(ray, {{s.bounds.x0, bot, s.bounds.z0}, {s.bounds.x1, top, s.bounds.z1}});
            const Vector3 front = turn({0, 0, -1}, s.rotation);
            if (!h.hit || vdot(vsub(c.position, s.center), front) <= .1f ||
                plugSightBlocked(c.position, h.point, .07f))
                continue;
            dist = h.distance;
            p = s.center;
        } else {
            if (f.y >= -.025f)
                continue;
            dist = (s.topY - c.position.y) / f.y;
            if (dist <= 0 || dist > reach)
                continue;
            p = vadd(c.position, vmul(f, dist));
            if (p.x < s.bounds.x0 || p.x > s.bounds.x1 || p.z < s.bounds.z0 || p.z > s.bounds.z1 ||
                plugSightBlocked(c.position, p, .04f))
                continue;
        }
        if (dist > 0 && dist < closest) {
            closest = dist;
            out.target = true;
            out.support = s.id;
            out.pos = p;
            out.rot = carriedRotation;
        }
    }
    if (out.target)
        out.valid = solve(out.support, out.pos, out.rot, out.reason);
    else
        out.reason = "Наведите на свободную стойку или стол.";
    return out;
}
void drawAssembly(Vector3 p, float yaw, bool held) {
    // Real rack-mount server with bracketed Ethernet strip. Connection plane moves with it.
    if (!drawAsset3D("server", p, ServerAssetSize, yaw)) {
        rlPushMatrix();
        rlTranslatef(p.x, p.y, p.z);
        rlRotatef(yaw, 0, 1, 0);
        DrawCube({0, 0, 0}, .94f, .17f, .70f, {46, 52, 64, 255});
        rlPopMatrix();
    }
    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(yaw, 0, 1, 0);
    const Color metal{69, 82, 89, 255};
    DrawCube({0, .18f, 0}, .98f, .04f, .76f, metal);
    for (float x : {-.43f, .43f})
        DrawCube({x, .13f, -.30f}, .046f, .16f, .055f, metal);
    DrawCube({0, .245f, -.34f}, .95f, .09f, .12f, {40, 48, 55, 255});
    for (float x : {-.18f, .18f}) {
        DrawCube({x, .245f, -.402f}, .062f, .044f, .008f, {110, 122, 127, 255});
        DrawCube({x, .245f, -.407f}, .046f, .031f, .005f, {27, 33, 38, 255});
    }
    DrawCube({0, .277f, -.402f}, .34f, .014f, .004f, {164, 175, 177, 255});
    rlPopMatrix();
    if (!held)
        artContactShadow({p.x, p.y - halfH + .002f, p.z}, .48f, .36f, .18f);
}
void drawGhost(const Preview &q) {
    Vector3 s{.98f, .40f, .81f};
    if (q.rot % 2)
        std::swap(s.x, s.z);
    Color c = q.valid ? NC_GREEN : NC_RED;
    Vector3 p = vadd(q.pos, {0, .115f, 0});
    DrawCubeV(p, s, ColorAlpha(c, .16f));
    DrawCubeWiresV(p, s, c);
    Vector3 top = vadd(p, {0, .22f, 0});
    DrawLine3D(top, vadd(top, turn({0, 0, -.52f}, q.rot)), c);
}
} // namespace
int serverMoveDev() { return findDevice("srv1"); }
void serverMoveReset() {
    supportId = ServerOriginalRack;
    rotation = carriedRotation = 3;
    carrying = false;
    dockCenter = ServerOriginalCenter;
    preview = {};
    pickupAnchor = {};
    pickupAt = -1;
}
bool serverMoveActive() { return carrying && validServer(); }
bool serverMoveIsHeld(int d) { return serverMoveActive() && d == serverMoveDev(); }
bool serverMoveIsOriginal() { return !carrying && supportId == ServerOriginalRack; }
int serverMoveDock() { return carrying ? -1 : supportId; }
int serverMoveRotation() { return carrying ? carriedRotation : rotation; }
Vector3 serverMoveCenter() { return dockCenter; }
bool serverMoveOccupied(AABB2 rect) {
    return validServer() && !carrying && deskId(supportId) && overlaps(rect, footprint(dockCenter, rotation));
}
bool serverMoveBegin(std::string *reason) {
    if (!validServer() || carrying || pcCarryActive() || parcelHeldSku() >= 0) {
        report(reason, "Сначала освободите руки.");
        return false;
    }
    std::string why;
    const int d = serverMoveDev();
    if (!workshopServerCarryAllowed(d, why)) {
        report(reason, why);
        return false;
    }
    for (int pi : gDevs[d].ports)
        if (pi >= 0 && pi < (int)gPorts.size() && gPorts[pi].link >= 0) {
            report(reason, "Отсоедините все Ethernet-кабели сервера.");
            return false;
        }
    carrying = true;
    carriedRotation = rotation;
    pickupAnchor = dockCenter;
    pickupAt = gTime;
    preview = {};
    gHover = gHoverDev = gPending = -1;
    cablingReset();
    return true;
}
bool serverMovePlace(int id, Vector3 p, int rot, std::string *reason) {
    std::string why;
    if (!carrying) {
        report(reason, "Сервер не находится в руках.");
        return false;
    }
    if (!solve(id, p, rot, why)) {
        report(reason, why);
        return false;
    }
    relocate(id, p, rot);
    carrying = false;
    preview = {};
    return true;
}
bool serverMoveHandleG() {
    if (serverMoveActive()) {
        preview = aim();
        std::string why;
        if (preview.valid && serverMovePlace(preview.support, preview.pos, preview.rot, &why))
            addToast("SRV-1 установлен. Подключите питание и Ethernet.", NC_GREEN);
        else
            addToast(why.empty() ? preview.reason : why, NC_AMBER);
        return true;
    }
    if (!validServer())
        return false;
    Camera3D c = playerCamera();
    Ray ray{c.position, playerForward()};
    float closest = reach + .001f;
    Vector3 first{};
    auto test = [&](Vector3 localPos, Vector3 size) {
        Vector3 p = local(dockCenter, rotation, localPos);
        if (rotation % 2)
            std::swap(size.x, size.z);
        RayCollision hit = GetRayCollisionBox(ray, {vsub(p, vmul(size, .5f)), vadd(p, vmul(size, .5f))});
        if (hit.hit && hit.distance < closest) {
            closest = hit.distance;
            first = hit.point;
        }
    };
    test({0, 0, 0}, ServerAssetSize);
    test({0, .18f, 0}, {.98f, .04f, .76f});
    test({0, .245f, -.34f}, {.95f, .09f, .12f});
    for (float x : {-.43f, .43f})
        test({x, .13f, -.30f}, {.046f, .16f, .055f});
    if (closest > reach || plugSightBlocked(c.position, first, .038f))
        return false;
    std::string why;
    if (serverMoveBegin(&why))
        addToast("SRV-1 в руках. G установить, R повернуть.", NC_GREEN);
    else
        addToast(why, NC_AMBER);
    return true;
}
void serverMoveUpdate() {
    if (!serverMoveActive())
        return;
    if (IsKeyPressed(KEY_R))
        carriedRotation = (carriedRotation + 1) % 4;
    preview = aim();
}
void serverMoveDrawWorld() {
    if (!validServer())
        return;
    if (!carrying) {
        drawAssembly(dockCenter, rotation * 90.f, false);
        return;
    }
    if (preview.target)
        drawGhost(preview);
    Camera3D c = playerCamera();
    Vector3 f = playerForward();
    Vector3 h{f.x, 0, f.z};
    if (vlen(h) < .01f)
        h = {0, 0, -1};
    h = vmul(h, 1.f / vlen(h));
    Vector3 right{-h.z, 0, h.x};
    Vector3 p = vadd(c.position, vadd(vmul(h, .93f), vadd(vmul(right, .22f), {0, -.53f, 0})));
    float k = clampf(float((gTime - pickupAt) / .24), 0, 1);
    k = k * k * (3 - 2 * k);
    p = vadd(vmul(p, k), vmul(pickupAnchor, 1 - k));
    float yaw = atan2f(h.x, h.z) * RAD2DEG + carriedRotation * 90.f;
    drawAssembly(p, yaw, true);
}
void serverMoveDrawHud() {
    if (!carrying)
        return;
    float w = GetScreenWidth(), h = GetScreenHeight();
    DrawCircle((int)(w * .5f), (int)(h * .5f), 3, NC_WHITE);
    PillStyle p;
    p.border = preview.valid ? NC_GREEN : NC_AMBER;
    DrawPillC(gFontBold, 17, "В руках: SRV-1  |  G - установить  /  R - повернуть на столе", w * .5f, h - 84,
              p);
    DrawPillC(gFontReg, 15,
              preview.valid ? "Место подходит. В стойке направление фиксировано." : preview.reason, w * .5f,
              h - 43, p);
}
void serverMoveWrite(std::ostream &out) {
    if (!validServer())
        return;
    if (carrying) {
        out << "workshop_server_move held " << carriedRotation << '\n';
        return;
    }
    if (serverMoveIsOriginal())
        return;
    out << "workshop_server_move dock " << supportId << ' ' << rotation << ' ' << std::setprecision(9)
        << dockCenter.x << ' ' << dockCenter.y << ' ' << dockCenter.z << '\n';
}
bool serverMoveRead(const std::string &line) {
    std::istringstream in(line);
    std::string key, mode;
    if (!(in >> key >> mode) || key != "workshop_server_move" || !validServer())
        return false;
    if (mode == "held") {
        int r;
        if (!(in >> r) || r < 0 || r > 3 || pcCarryActive() || carrying)
            return false;
        carrying = true;
        carriedRotation = r;
        pickupAnchor = dockCenter;
        pickupAt = gTime - .24;
        return true;
    }
    if (mode != "dock")
        return false;
    int id, r;
    Vector3 p{};
    if (!(in >> id >> r >> p.x >> p.y >> p.z))
        return false;
    std::string why;
    if (!solve(id, p, r, why))
        return false;
    relocate(id, p, r);
    return true;
}
int serverMoveTests() {
    int fail = 0;
    auto check = [&](bool ok, const char *s) {
        std::printf("%s server move: %s\n", ok ? "PASS" : "FAIL", s);
        if (!ok)
            ++fail;
    };
    buildScene();
    int d = serverMoveDev(), eth = findPort("srv1", "eth0"), eth1 = findPort("srv1", "eth1");
    std::string why;
    check(d >= 0 && eth >= 0 && eth1 >= 0 && !serverMoveBegin(&why),
          "energized original server cannot be carried");
    workshopRead(fmt("workshop_machine %d -1 0 0 1 1 1 1 1 1 1 1 1 1 1 1", d));
    check(!serverMoveBegin(&why), "unplugged server still cannot move while Ethernet is connected");
    const auto oldIp = gPorts[eth].ip;
    const auto oldMac = gPorts[eth].mac;
    disconnectPort(eth);
    check(serverMoveBegin() && serverMoveIsHeld(d) && !serverMoveIsOriginal(),
          "take same original server in hands after disconnecting");
    check(!serverMovePlace(PcDeskService, {3, 0, -4.25f}, 0) && serverMoveActive(),
          "outside support is refused without losing carried server");
    check(workshopRead("workshop_object 15 -10 -3.6 0 -1") && serverMovePlace(0, {-10, 0, -3.6f}, 3) &&
              serverMoveRotation() == 2 && serverMoveDock() == 0,
          "mount server into dynamic rotated rack, inherits rack orientation");
    const Vector3 placed = serverMoveCenter(),
                  expectedLabel = local(placed, serverMoveRotation(), {0, .385f, -.42f});
    check(findDevice("srv1") == d && findPort("srv1", "eth0") == eth && findPort("srv1", "eth1") == eth1 &&
              gPorts[eth].ip == oldIp && gPorts[eth].mac == oldMac && gPorts[eth].normal.z > .9f &&
              vlen(vsub(gDevs[d].body, placed)) < .001f &&
              vlen(vsub(gDevs[d].labelPos, expectedLabel)) < .001f &&
              vlen(vsub(gPorts[eth1].pos, local(placed, 2, {.18f, .245f, -.403f}))) < .001f,
          "same node/ports/MAC/IP and transformed body, label and both jack anchors");
    using K = CableJackKind;
    std::vector<CableJack> jacks;
    workshopCableJacks(jacks);
    int outlet = -1;
    float best = 3.0f;
    for (auto &j : jacks)
        if (j.kind == K::Outlet && j.linkedKind == K::None) {
            float dist = vlen(vsub(placed, j.pos));
            if (dist < best) {
                best = dist;
                outlet = j.id;
            }
        }
    const bool powered = outlet >= 0 && workshopCableConnect(K::DeviceAC, d, K::Outlet, outlet) &&
                         workshopCablePower(K::DevicePower, d);
    check(powered && connectByName("srv1", "eth0", "sw1", "p2") && connectByName("sw1", "p3", "r1", "lan2") &&
              workshopOnline(d) && ipTrace(d, ipMake(192, 168, 20, 1)).ok,
          "relocated server reconnected to real mains, Ethernet and reaches gateway");
    check(configSave(gConfigPath) && configLoad(gConfigPath) && serverMoveDock() == 0 &&
              serverMoveRotation() == 2 && vlen(vsub(serverMoveCenter(), placed)) < .001f &&
              gPorts[eth].ip == oldIp && gPorts[eth].mac == oldMac && workshopOnline(d) &&
              ipTrace(d, ipMake(192, 168, 20, 1)).ok,
          "cold configuration reload preserves relocated rack, power and live static-IP route");
    check(!serverMoveBegin(), "relocated connected server cannot be carried");
    workshopCablePower(K::DevicePower, d);
    workshopCableDisconnect(K::DeviceAC, d);
    disconnectPort(eth);
    check(serverMoveBegin() && serverMovePlace(PcDeskService, {.60f, 0, -4.25f}, 1) &&
              serverMoveDock() == PcDeskService && serverMoveRotation() == 1 &&
              serverMoveOccupied({.3f, -4.5f, .9f, -4.f}),
          "mount movable server on worktop with independent rotation and occupied footprint");
    check(serverMoveBegin(), "server can be lifted from worktop once disconnected");
    std::ostringstream held;
    serverMoveWrite(held);
    serverMoveReset();
    check(serverMoveRead(held.str()) && serverMoveActive(),
          "held server reload remains in hands, no duplicated chassis");
    check(serverMovePlace(ServerOriginalRack, {}, 0) && serverMoveIsOriginal() &&
              std::abs(gPorts[eth].pos.y - 1.76f) < .001f &&
              vlen(vsub(gDevs[d].body, ServerOriginalCenter)) < .001f,
          "return same functional server to original vacant upper rack slot");
    buildScene();
    return fail;
}

void serverMoveCableGeometry(std::vector<CableSupport> *supports, std::vector<CableObstacle> *obstacles) {
    if (!validServer() || carrying)
        return;
    auto box = [&](Vector3 offset, Vector3 size) {
        Vector3 p = local(dockCenter, rotation, offset);
        if (rotation % 2)
            std::swap(size.x, size.z);
        AABB2 b{p.x - size.x * .5f, p.z - size.z * .5f, p.x + size.x * .5f, p.z + size.z * .5f};
        if (supports)
            supports->push_back({b, p.y + size.y * .5f});
        if (obstacles)
            obstacles->push_back({b, p.y - size.y * .5f, p.y + size.y * .5f});
    };
    box({0, 0, 0}, ServerAssetSize);
    box({0, .18f, 0}, {.98f, .04f, .76f});
    box({0, .245f, -.34f}, {.95f, .09f, .12f});
}
