// player.cpp — камера от первого лица, движение, коллизии и выбор цели под прицелом.
#include "player.hpp"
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
    cam.fovy = 80.0f; // 70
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
            gPlayer.yaw += md.x * SENS;
            gPlayer.pitch = std::max(-1.35f, std::min(1.35f, gPlayer.pitch - md.y * SENS));
        }
    }
    bool moving = false;
    if (allowMove) {
        Vector3 fwdH = {sinf(gPlayer.yaw), 0.0f, -cosf(gPlayer.yaw)};
        Vector3 rgtH = {cosf(gPlayer.yaw), 0.0f,  sinf(gPlayer.yaw)};
        Vector3 mv{};
        if (IsKeyDown(KEY_W)) mv = vadd(mv, fwdH);
        if (IsKeyDown(KEY_S)) mv = vsub(mv, fwdH);
        if (IsKeyDown(KEY_D)) mv = vadd(mv, rgtH);
        if (IsKeyDown(KEY_A)) mv = vsub(mv, rgtH);

        float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 4.9f : 2.8f;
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

// Выбор порта под прицелом: по экранному расстоянию от центра (так целиться сильно удобнее).
int pickHover(const Camera3D& cam, Vector3 fwd) {
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    const Vector2 c = {W * 0.5f, H * 0.5f};
    float thresh = std::max(30.0f, 38.0f * (H / 720.0f));
    float best = thresh * thresh;
    int bestIdx = -1;
    for (int i = 0; i < (int)gPorts.size(); i++) {
        const Port& p = gPorts[i];
        Vector3 rel = vsub(p.pos, cam.position);
        float d = vlen(rel);
        if (d > REACH) continue;
        if (vdot(rel, fwd) < 0.25f) continue;
        Vector2 sp = GetWorldToScreen(p.pos, cam);
        float dx = sp.x - c.x, dy = sp.y - c.y;
        float dsq = dx * dx + dy * dy;
        if (dsq < best) { best = dsq; bestIdx = i; }
    }
    return bestIdx;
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
        const DeviceInfo& d = gDevs[di];
        std::vector<Vector3> pts;
        pts.push_back(d.labelPos);
        pts.push_back(d.body);
        for (int pi : d.ports) pts.push_back(gPorts[pi].pos);
        for (const Vector3& p : pts) {
            Vector3 rel = vsub(p, cam.position);
            float dist = vlen(rel);
            if (dist > REACH + 0.7f) continue;
            if (vdot(rel, fwd) < 0.25f) continue;
            Vector2 sp = GetWorldToScreen(p, cam);
            float dx = sp.x - c.x, dy = sp.y - c.y;
            float dsq = dx * dx + dy * dy;
            if (dsq < best) { best = dsq; bestDev = di; }
        }
    }
    return bestDev;
}
