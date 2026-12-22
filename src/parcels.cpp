#include "parcels.hpp"
#include "workshop.hpp"
#include "player.hpp"
#include "settings.hpp"
#include "ui_draw.hpp"
#include "app.hpp"
#include "assets3d.hpp"
#include "servicebench.hpp"
#include <sstream>
#include <iomanip>
#include <ostream>
#include <raymath.h>

namespace {
constexpr int skuCount = 18, capacity = 180;
constexpr float pickupReach = 3.0f;
const Vector3 delivery = {0, .815f, 4.35f};
const char *shortNames[] = {"Мат. плата", "CPU",     "Кулер", "RAM",    "SSD",        "БП",
                            "NIC",        "ATX",     "EPS",   "SATA-D", "SATA-P",     "FAN",
                            "ПК",         "Монитор", "Стол",  "Стойка", "Коммутатор", "Роутер"};
struct Parcel {
    int id = 0, sku = 0;
    bool boxed = true, held = false;
    Vector3 pos{}, vel{};
};
std::vector<Parcel> items;
int nextId = 1;
Vector3 sizeFor(int sku, bool box) {
    if (box)
        return {.30f, .19f, .30f};
    static const Vector3 sizes[] = {{.24f, .055f, .26f}, {.10f, .04f, .10f},  {.11f, .095f, .11f},
                                    {.15f, .03f, .05f},  {.14f, .035f, .09f}, {.17f, .11f, .14f},
                                    {.14f, .045f, .09f}, {.11f, .04f, .10f},  {.10f, .04f, .08f},
                                    {.11f, .035f, .09f}, {.11f, .04f, .09f},  {.09f, .035f, .07f},
                                    {.20f, .23f, .16f},  {.25f, .18f, .09f},  {.23f, .10f, .16f},
                                    {.14f, .24f, .13f},  {.24f, .06f, .12f},  {.19f, .07f, .11f}};
    return sizes[std::clamp(sku, 0, skuCount - 1)];
}
AABB2 footprint(const Parcel &p) {
    auto s = sizeFor(p.sku, p.boxed);
    return {p.pos.x - s.x * .5f, p.pos.z - s.z * .5f, p.pos.x + s.x * .5f, p.pos.z + s.z * .5f};
}
bool overlaps(AABB2 a, AABB2 b) { return a.x0 < b.x1 && a.x1 > b.x0 && a.z0 < b.z1 && a.z1 > b.z0; }
bool finite(Vector3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
int heldIndex() {
    for (int i = 0; i < (int)items.size(); i++)
        if (items[i].held)
            return i;
    return -1;
}
int aimedIndex() {
    const auto camera = playerCamera();
    Ray ray{camera.position, playerForward()};
    int result = -1;
    float best = pickupReach;
    for (int i = 0; i < (int)items.size(); i++) {
        auto &p = items[i];
        if (p.held)
            continue;
        auto s = sizeFor(p.sku, p.boxed);
        s = vadd(s, {.075f, .075f, .075f});
        RayCollision hit = GetRayCollisionBox(ray, {vsub(p.pos, vmul(s, .5f)), vadd(p.pos, vmul(s, .5f))});
        if (hit.hit && hit.distance < best) {
            result = i;
            best = hit.distance;
        }
    }
    return result;
}
Vector3 handPosition() {
    auto cam = playerCamera();
    auto f = playerForward();
    Vector3 r = {cosf(gPlayer.yaw), 0, sinf(gPlayer.yaw)};
    return vadd(cam.position, vadd(vmul(f, .75f), vadd(vmul(r, .27f), {0, -.22f, 0})));
}
void notify(const std::string &s, Color color = NC_DIM) { addToast(s, color); }
bool validSku(int sku) { return sku >= 0 && sku < skuCount; }
bool insert(int sku, Vector3 pos, bool box, bool held = false) {
    if (!validSku(sku) || !finite(pos) || items.size() >= capacity)
        return false;
    items.push_back({nextId++, sku, box, held, pos, {}});
    return true;
}
void drawItem(const Parcel &p) {
    auto s = sizeFor(p.sku, p.boxed);
    Color color = p.boxed ? Color{179, 133, 81, 255} : CABLE_PALETTE[p.sku % 7];
    const char *models[] = {"motherboard", "cpu",        "cooler",     "ram",        "ssd",
                            "psu",         "nic",        "cable_coil", "cable_coil", "cable_coil",
                            "cable_coil",  "cable_coil", "pc_case",    "monitor",    "desk",
                            "rack",        "switch",     "router"};
    if (!p.held)
        artContactShadow({p.pos.x, p.pos.y - s.y * .5f + .004f, p.pos.z}, s.x * .53f, s.z * .53f, .14f);
    bool shown = p.boxed      ? drawAsset3D("box", p.pos, s)
                 : p.sku == 3 ? drawAsset3D(models[p.sku], p.pos, {s.z, s.y, s.x}, 90)
                              : drawAsset3D(models[p.sku], p.pos, s);
    if (shown)
        return;
    DrawCube(p.pos, s.x, s.y, s.z, color);
    DrawCubeWires(p.pos, s.x, s.y, s.z, Shade(color, .58f));
    if (p.boxed) {
        DrawCube({p.pos.x, p.pos.y + s.y * .51f, p.pos.z}, s.x * .21f, .006f, s.z, {232, 202, 154, 255});
        DrawCube({p.pos.x + s.x * .19f, p.pos.y + s.y * .52f, p.pos.z + s.z * .17f}, s.x * .24f, .006f,
                 s.z * .24f, NC_WHITE);
    } else if (p.sku < 12) {
        DrawCube({p.pos.x, p.pos.y + s.y * .51f, p.pos.z}, s.x * .45f, .008f, s.z * .46f, {28, 43, 51, 255});
    }
}
} // namespace
void parcelsReset() {
    items.clear();
    nextId = 1;
}
bool parcelsOrder(int sku) {
    if (!validSku(sku) || items.size() >= capacity)
        return false;
    // Fifteen individually addressed positions, vertically stacked when all surface slots are occupied.
    const Vector3 s = sizeFor(sku, true);
    float bestY = 1e9f;
    Vector3 spawn{};
    for (int k = 0; k < 15; k++) {
        Vector3 p = {delivery.x - .76f + (k % 5) * .38f, delivery.y + s.y * .5f,
                     delivery.z - .38f + (k / 5) * .38f};
        Parcel candidate{0, sku, true, false, p, {}};
        auto b = footprint(candidate);
        for (const auto &item : items)
            if (!item.held && overlaps(b, footprint(item)) && fabsf(item.pos.x - p.x) < .38f &&
                fabsf(item.pos.z - p.z) < .38f)
                p.y = std::max(p.y, item.pos.y + sizeFor(item.sku, item.boxed).y * .5f + s.y * .5f + .006f);
        if (p.y < bestY) {
            bestY = p.y;
            spawn = p;
        }
    }
    if (bestY > 2.65f)
        return false;
    return insert(sku, spawn, true);
}
int parcelsDeliveredCount(int sku) {
    int n = 0;
    for (auto &p : items)
        if (p.sku == sku && p.boxed)
            n++;
    return n;
}
int parcelsPhysicalCount(int sku) {
    int n = 0;
    for (auto &p : items)
        if (p.sku == sku)
            n++;
    return n;
}
int parcelHeldSku() {
    int i = heldIndex();
    return i < 0 ? -1 : items[i].sku;
}
bool parcelConsumeHeld(int sku) {
    int i = heldIndex();
    if (i < 0 || items[i].sku != sku)
        return false;
    items.erase(items.begin() + i);
    return true;
}
bool parcelTrySpawnHeld(int sku) { return heldIndex() < 0 && insert(sku, handPosition(), false, true); }
bool parcelSpawnLoose(int sku, Vector3 pos) { return insert(sku, pos, false); }
bool parcelTakeNear(int sku, Vector3 pos, float reach) {
    for (auto i = items.begin(); i != items.end(); ++i)
        if (i->sku == sku && !i->boxed && !i->held && vlen(vsub(pos, i->pos)) <= reach) {
            items.erase(i);
            return true;
        }
    return false;
}
std::vector<ParcelLooseView> parcelLooseViews() {
    std::vector<ParcelLooseView> result;
    for (auto &p : items)
        if (!p.boxed && !p.held)
            result.push_back({p.id, p.sku, p.pos, sizeFor(p.sku, false)});
    return result;
}
bool parcelPickLoose(int id) {
    if (heldIndex() >= 0)
        return false;
    for (auto &p : items)
        if (p.id == id && !p.boxed && !p.held) {
            p.held = true;
            p.vel = {};
            return true;
        }
    return false;
}
bool parcelDropHeldAt(Vector3 pos) {
    int i = heldIndex();
    if (i < 0 || !finite(pos))
        return false;
    items[i].held = false;
    items[i].pos = pos;
    items[i].vel = {};
    return true;
}
bool parcelPositionForSku(int sku, bool boxed, Vector3 &pos) {
    for (auto &p : items)
        if (p.sku == sku && p.boxed == boxed && !p.held) {
            pos = p.pos;
            return true;
        }
    return false;
}
bool parcelOpenAimed() {
    int i = aimedIndex();
    if (i < 0 || !items[i].boxed)
        return false;
    auto &p = items[i];
    p.boxed = false;
    p.vel = {.35f, 1.8f, .17f};
    p.pos.y += .11f;
    notify(std::string("Распаковано: ") + shortNames[p.sku], NC_GREEN);
    return true;
}
bool parcelPickAimed() {
    int i = aimedIndex();
    if (i < 0 || items[i].boxed || heldIndex() >= 0)
        return false;
    return parcelPickLoose(items[i].id);
}
bool parcelDropHeld() {
    int i = heldIndex();
    if (i < 0)
        return false;
    auto &p = items[i];
    p.held = false;
    p.pos = handPosition();
    p.vel = vmul(playerForward(), 1.1f);
    p.vel.y = .2f;
    return true;
}
bool parcelStowHeld() {
    int i = heldIndex();
    if (i < 0 || !workshopStoreSku(items[i].sku))
        return false;
    items.erase(items.begin() + i);
    notify("Предмет убран в инвентарь.", NC_GREEN);
    return true;
}
bool parcelsInput() {
    if (IsKeyPressed(KEY_G)) {
        if (heldIndex() >= 0)
            return parcelDropHeld();
        return parcelPickAimed();
    }
    if (IsKeyPressed(KEY_B)) {
        if (!parcelStowHeld())
            notify("Возьмите предмет в руки или освободите место в инвентаре.");
        return true;
    }
    if (IsKeyPressed(settingsKey(GameAction::Use)) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (parcelOpenAimed())
            return true;
    }
    return false;
}
void parcelsTick(float dt) {
    if (!std::isfinite(dt) || dt <= 0)
        return;
    dt = std::min(dt, .05f);
    int sub = std::max(1, (int)ceilf(dt * 120));
    float h = dt / sub;
    auto surfaces = workshopPhysicalSurfaces();
    for (int k = 0; k < sub; k++)
        for (int i = 0; i < (int)items.size(); i++) {
            auto &p = items[i];
            if (p.held) {
                p.pos = handPosition();
                continue;
            }
            auto s = sizeFor(p.sku, p.boxed);
            float oldBottom = p.pos.y - s.y * .5f;
            p.vel.y -= 9.81f * h;
            p.pos = vadd(p.pos, vmul(p.vel, h));
            if (p.pos.x - s.x * .5f < -ROOM_HX || p.pos.x + s.x * .5f > ROOM_HX) {
                p.pos.x = clampf(p.pos.x, -ROOM_HX + s.x * .5f, ROOM_HX - s.x * .5f);
                p.vel.x *= -.25f;
            }
            if (p.pos.z - s.z * .5f < -ROOM_HZ || p.pos.z + s.z * .5f > ROOM_HZ) {
                p.pos.z = clampf(p.pos.z, -ROOM_HZ + s.z * .5f, ROOM_HZ - s.z * .5f);
                p.vel.z *= -.25f;
            }
            auto resolveSide = [&](AABB2 obstacle, float top, float bottom) {
                if (oldBottom >= top - .045f || p.pos.y + s.y * .5f <= bottom)
                    return;
                AABB2 box = footprint(p);
                if (!overlaps(box, obstacle))
                    return;
                float l = box.x1 - obstacle.x0, r = obstacle.x1 - box.x0, n = box.z1 - obstacle.z0,
                      f = obstacle.z1 - box.z0;
                float least = std::min({l, r, n, f});
                if (least == l) {
                    p.pos.x -= l + .001f;
                    p.vel.x = -fabsf(p.vel.x) * .22f;
                } else if (least == r) {
                    p.pos.x += r + .001f;
                    p.vel.x = fabsf(p.vel.x) * .22f;
                } else if (least == n) {
                    p.pos.z -= n + .001f;
                    p.vel.z = -fabsf(p.vel.z) * .22f;
                } else {
                    p.pos.z += f + .001f;
                    p.vel.z = fabsf(p.vel.z) * .22f;
                }
            };
            for (auto &surface : surfaces)
                resolveSide(surface.first, surface.second, 0);
            for (int j = 0; j < (int)items.size(); j++)
                if (i != j && !items[j].held) {
                    float half = sizeFor(items[j].sku, items[j].boxed).y * .5f;
                    resolveSide(footprint(items[j]), items[j].pos.y + half, items[j].pos.y - half);
                }
            float ground = 0;
            auto b = footprint(p);
            for (auto &surface : surfaces)
                if (overlaps(b, surface.first) && oldBottom >= surface.second - .045f &&
                    p.pos.y - s.y * .5f <= surface.second)
                    ground = std::max(ground, surface.second);
            for (int j = 0; j < (int)items.size(); j++)
                if (i != j && !items[j].held && overlaps(b, footprint(items[j]))) {
                    float top = items[j].pos.y + sizeFor(items[j].sku, items[j].boxed).y * .5f;
                    if (oldBottom >= top - .035f && p.pos.y - s.y * .5f <= top)
                        ground = std::max(ground, top);
                }
            if (p.pos.y - s.y * .5f <= ground) {
                p.pos.y = ground + s.y * .5f;
                p.vel.y = p.vel.y < -.65f ? -p.vel.y * .28f : 0.f;
                p.vel.x *= .86f;
                p.vel.z *= .86f;
            }
        }
}
void parcelsDrawWorld() {
    const bool servicing = serviceActive();
    auto cam = servicing ? serviceCamera() : playerCamera();
    auto f = servicing ? Vector3Normalize(vsub(cam.target, cam.position)) : playerForward();
    for (auto &p : items) {
        if (servicing && p.held)
            continue;
        if (p.held || vdot(vsub(p.pos, cam.position), f) > -.7f)
            drawItem(p);
    }
}
void parcelsDrawHud() {
    int i = aimedIndex(), held = heldIndex();
    if (i < 0 && held < 0)
        return;
    std::string txt;
    if (held >= 0)
        txt = std::string("В руках: ") + shortNames[items[held].sku] + "  | G — положить | B — в инвентарь";
    else
        txt = std::string(shortNames[items[i].sku]) +
              (items[i].boxed ? "  | E / ЛКМ — распаковать" : "  | G — взять");
    PillStyle p;
    p.border = NC_CYAN;
    DrawPillC(gFontBold, 17, txt, GetScreenWidth() * .5f, GetScreenHeight() * .5f + 44, p);
}
void parcelsWrite(std::ostream &out) {
    auto precision = out.precision();
    out << std::setprecision(9);
    for (auto &p : items)
        out << "workshop_parcel " << p.id << ' ' << p.sku << ' ' << p.boxed << ' ' << p.held << ' ' << p.pos.x
            << ' ' << p.pos.y << ' ' << p.pos.z << ' ' << p.vel.x << ' ' << p.vel.y << ' ' << p.vel.z << '\n';
    out.precision(precision);
}
bool parcelsRead(const std::string &line) {
    std::istringstream in(line);
    std::string key;
    Parcel p;
    int box, held;
    if (!(in >> key) || key != "workshop_parcel")
        return false;
    if (!(in >> p.id >> p.sku >> box >> held >> p.pos.x >> p.pos.y >> p.pos.z >> p.vel.x >> p.vel.y >>
          p.vel.z) ||
        !validSku(p.sku) || p.id < 1 || p.id > 100000000 || box < 0 || box > 1 || held < 0 || held > 1 ||
        (box && held) || !finite(p.pos) || !finite(p.vel) || fabsf(p.pos.x) > ROOM_HX + 1 ||
        fabsf(p.pos.z) > ROOM_HZ + 1 || p.pos.y < 0 || p.pos.y > 5 || vlen(p.vel) > 100 ||
        items.size() >= capacity || (held && heldIndex() >= 0))
        return false;
    for (auto &x : items)
        if (x.id == p.id)
            return false;
    p.boxed = box;
    p.held = held;
    items.push_back(p);
    nextId = std::max(nextId, p.id + 1);
    return true;
}
int parcelsTests() {
    int fails = 0;
    auto check = [&](bool ok, const char *name) {
        printf("[%s] parcel: %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok)
            fails++;
    };
    auto old = items;
    int oldId = nextId;
    parcelsReset();
    check(parcelsOrder(3) && parcelsOrder(3) && parcelsDeliveredCount(3) == 2 && items[0].id != items[1].id &&
              vlen(vsub(items[0].pos, items[1].pos)) > .1f,
          "two independent boxed orders of same SKU");
    check(parcelTrySpawnHeld(2) && parcelHeldSku() == 2 && !parcelTrySpawnHeld(3), "one occupied hand");
    check(!parcelConsumeHeld(3) && parcelConsumeHeld(2), "matching SKU only");
    check(parcelSpawnLoose(5, {1, 2, 1}), "loose item creation");
    const Player savedPlayer = gPlayer;
    playerSetPose(-9, -5, 1, 2, 1);
    check(!parcelPickAimed(), "distant targeted loose item cannot be picked");
    gPlayer = savedPlayer;
    items.back().vel = {.4f, 0, .2f};
    for (int i = 0; i < 180; i++)
        parcelsTick(1.f / 60);
    Vector3 pos;
    check(parcelPositionForSku(5, false, pos) && pos.y < 1.f && pos.y >= 0 && pos.x > 1.f,
          "gravity, horizontal movement and floor support");
    check(parcelSpawnLoose(4, {-9, .04f, 1}) && parcelSpawnLoose(4, {-9, 1.4f, 1}),
          "stack collision fixture");
    for (int i = 0; i < 180; i++)
        parcelsTick(1.f / 60.f);
    float a = items[items.size() - 2].pos.y, b = items.back().pos.y;
    check(b - a >= sizeFor(4, false).y - .01f, "loose objects collide and settle atop one another");
    parcelSpawnLoose(6, {ROOM_HX - .1f, .2f, 1});
    items.back().vel = {4, 0, 0};
    for (int i = 0; i < 10; i++)
        parcelsTick(1.f / 60.f);
    check(items.back().pos.x + sizeFor(6, false).x * .5f <= ROOM_HX + .001f && items.back().vel.x <= 0,
          "wall stops and rebounds loose parcel");
    check(parcelTrySpawnHeld(7), "hold item for save");
    std::ostringstream save;
    parcelsWrite(save);
    parcelsReset();
    std::istringstream in(save.str());
    std::string line;
    while (std::getline(in, line))
        parcelsRead(line);
    check(parcelsDeliveredCount(3) == 2 && parcelsPhysicalCount(5) == 1 && parcelHeldSku() == 7,
          "physical parcels and carried SKU survive serialization");
    check(parcelDropHeld() && parcelHeldSku() == -1 && parcelsPhysicalCount(7) == 1,
          "release held item without disappearance");
    items = old;
    nextId = oldId;
    return fails;
}

Vector3 parcelSkuSize(int sku) { return sizeFor(sku, false); }
