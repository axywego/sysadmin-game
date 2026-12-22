#include "plug_visibility.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"
// player.cpp — камера от первого лица, движение, коллизии и выбор цели под прицелом.
#include "player.hpp"
#include "settings.hpp"
#include "world.hpp"
#include "ui.hpp"

void playerSuppressLook(double seconds) {
    double until = GetTime() + seconds;
    if (until > gPlayer.lookResumeAt) gPlayer.lookResumeAt = until;
}

Camera3D playerCamera() {
    Camera3D cam{};
    cam.position = {gPlayer.feet.x, EYE + sinf(gPlayer.bobT) * 0.018f * gPlayer.bobAmp, gPlayer.feet.z};
    cam.target = vadd(cam.position, playerForward());
    cam.up = {0, 1, 0};
    cam.fovy = settingsFov();
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}

Vector3 playerForward() {
    float cp = cosf(gPlayer.pitch);
    return {sinf(gPlayer.yaw) * cp, sinf(gPlayer.pitch), -cosf(gPlayer.yaw) * cp};
}

void playerSetPose(float x, float z, float lx, float ly, float lz) {
    gPlayer.feet.x = x;
    gPlayer.feet.z = z;
    resolveCollisions(gPlayer.feet.x, gPlayer.feet.z);
    float dx = lx - gPlayer.feet.x, dy = ly - EYE, dz = lz - gPlayer.feet.z;
    gPlayer.yaw = atan2f(dx, -dz);
    gPlayer.pitch = atan2f(dy, sqrtf(dx * dx + dz * dz));
}

void playerUpdate(float dt, bool allowLook, bool allowMove) {
    if (!allowLook) {
        // Курсор виден (окно устройства): сбрасываем накопленную дельту мыши.
        (void)GetMouseDelta();
    } else if (IsWindowFocused()) {
        Vector2 md = GetMouseDelta();
        // После выхода из окна с курсором DisableCursor() переставляет указатель в центр —
        // первый кадр даёт огромную дельту. Гасим её по времени, а не по числу кадров.
        if (GetTime() >= gPlayer.lookResumeAt) {
            gPlayer.yaw += md.x * settingsSensitivity();
            gPlayer.pitch = std::max(-1.35f, std::min(1.35f, gPlayer.pitch - md.y * settingsSensitivity()));
        }
    }
    bool moving = false;
    if (allowMove) {
        Vector3 fwdH = {sinf(gPlayer.yaw), 0.0f, -cosf(gPlayer.yaw)};
        Vector3 rgtH = {cosf(gPlayer.yaw), 0.0f,  sinf(gPlayer.yaw)};
        Vector3 mv{};
        if (IsKeyDown(settingsKey(GameAction::Forward))) mv = vadd(mv, fwdH);
        if (IsKeyDown(settingsKey(GameAction::Back))) mv = vsub(mv, fwdH);
        if (IsKeyDown(settingsKey(GameAction::Right))) mv = vadd(mv, rgtH);
        if (IsKeyDown(settingsKey(GameAction::Left))) mv = vsub(mv, rgtH);

        float speed = IsKeyDown(settingsKey(GameAction::Sprint)) ? 4.9f : 2.8f;
        float len = sqrtf(mv.x * mv.x + mv.z * mv.z);
        if (len > 0.001f) {
            float k = speed * dt / len;
            gPlayer.feet.x += mv.x * k;
            gPlayer.feet.z += mv.z * k;
            resolveCollisions(gPlayer.feet.x, gPlayer.feet.z);
            gPlayer.bobT += dt * (speed / 2.8f) * 9.0f;
            moving = true;
            if (uiHelpOpen()) uiCloseHelp();
        }
    }
    gPlayer.bobAmp += ((moving ? 1.0f : 0.0f) - gPlayer.bobAmp) * std::min(1.0f, dt * 8.0f);
}

// Ray-pick the real RJ45 face or its seated boot. An old constant pixel
// magnet could connect through the rear of a device and up to 30 cm away.
int pickHover(const Camera3D& cam, Vector3 fwd) {
    const float len=vlen(fwd);if(len<.001f)return -1;
    const Ray ray{cam.position,vmul(fwd,1.f/len)};
    float closest=2.40f;int result=-1;
    for(int i=0;i<static_cast<int>(gPorts.size());++i){
        const auto& p=gPorts[i]; if(p.dev<0||p.parent>=0||pcCarryIsHeld(p.dev)||serverMoveIsHeld(p.dev))continue;
        const Vector3 toward=vsub(p.pos,cam.position);
        if(vdot(toward,ray.direction)<=.02f||vdot(toward,toward)>2.45f*2.45f)continue;
        if(vdot(vsub(cam.position,p.pos),p.normal)<.004f)continue;
        const bool frontZ=std::fabs(p.normal.z)>.7f;
        const bool occupied=p.link>=0;
        const float thickness=occupied?.059f:.019f;
        const Vector3 c=vadd(p.pos,vmul(p.normal,thickness*.45f));
        const float w=.025f,h=.020f, d=thickness*.55f;
        const Vector3 half={frontZ?w:d,h,frontZ?d:w};
        const auto hit=GetRayCollisionBox(ray,{vsub(c,half),vadd(c,half)});
        if(hit.hit&&hit.distance<closest&&!plugSightBlocked(cam.position,hit.point)){
            closest=hit.distance;result=i;
        }
    }
    return result;
}

// Устройство под прицелом для окна F / консоли ноутбука: либо устройство порта под прицелом,
// либо устройство, чья подпись, корпус или порты проецируются ближе всего к центру экрана.
int pickHoverDevice(const Camera3D& cam, Vector3 fwd, int hoverPort) {
    if (hoverPort >= 0) return gPorts[hoverPort].dev;
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    const Vector2 c = {W * 0.5f, H * 0.5f};
    float thresh = std::max(54.0f, 74.0f * (H / 720.0f));
    float best = thresh * thresh;
    int bestDev = -1;
    for (int di = 0; di < (int)gDevs.size(); di++) {
        if(pcCarryIsHeld(di)||serverMoveIsHeld(di))continue;
        const DeviceInfo& d = gDevs[di];
        auto consider = [&](Vector3 p) {
            Vector3 rel = vsub(p, cam.position);
            float dist = vlen(rel);
            if (dist > REACH + 0.7f) return;
            if (vdot(rel, fwd) < 0.25f) return;
            Vector2 sp = GetWorldToScreen(p, cam);
            float dx = sp.x - c.x, dy = sp.y - c.y;
            float dsq = dx * dx + dy * dy;
            if (dsq < best) { best = dsq; bestDev = di; }
        };
        consider(d.labelPos);
        consider(d.body);
        for (int pi : d.ports) if (pi >= 0 && pi < (int)gPorts.size() && gPorts[pi].dev >= 0 && gPorts[pi].parent < 0) consider(gPorts[pi].pos);
    }
    return bestDev;
}
