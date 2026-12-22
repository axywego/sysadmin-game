// world.cpp — сборка сцены и вся 3D-отрисовка офиса (комната, мебель, железо, порты, кабели).
#include "world.hpp"
#include "pc_carry.hpp"
#include "app.hpp"
#include "workshop.hpp"
#include "render.hpp"
#include <rlgl.h>

namespace {
std::vector<AABB2> gColliders;

void addCollider(float x0, float z0, float x1, float z1) {
    gColliders.push_back({x0, z0, x1, z1});
}

// ─────────────────────────── 3D-примитивы ───────────────────────────
// Коробка с простым "запечённым" освещением по граням — выглядит сильно объёмнее обычного DrawCube.
void drawBoxShadedLegacy(Vector3 c, Vector3 s, Color base) {
    const float t = 0.008f;
    DrawCube({c.x, c.y, c.z + s.z * 0.5f - t * 0.5f}, s.x, s.y, t, Shade(base, 1.00f));
    DrawCube({c.x, c.y, c.z - s.z * 0.5f + t * 0.5f}, s.x, s.y, t, Shade(base, 0.76f));
    DrawCube({c.x + s.x * 0.5f - t * 0.5f, c.y, c.z}, t, s.y, s.z, Shade(base, 0.88f));
    DrawCube({c.x - s.x * 0.5f + t * 0.5f, c.y, c.z}, t, s.y, s.z, Shade(base, 0.66f));
    DrawCube({c.x, c.y + s.y * 0.5f - t * 0.5f, c.z}, s.x, t, s.z, Shade(base, 1.14f));
    DrawCube({c.x, c.y - s.y * 0.5f + t * 0.5f, c.z}, s.x, t, s.z, Shade(base, 0.48f));
}

void drawCableLegacy(Vector3 a, Vector3 b, Color col) {
    float dist = vlen(vsub(b, a));
    float sag  = std::min(0.62f, std::max(0.10f, dist * 0.14f));
    Vector3 mid  = vmul(vadd(a, b), 0.5f);
    Vector3 ctrl = {mid.x, mid.y - 2.0f * sag, mid.z};
    const int segs = 18;
    Vector3 prev = a;
    for (int i = 1; i <= segs; i++) {
        float t = (float)i / segs, u = 1.0f - t;
        Vector3 p = {
            u * u * a.x + 2 * u * t * ctrl.x + t * t * b.x,
            u * u * a.y + 2 * u * t * ctrl.y + t * t * b.y,
            u * u * a.z + 2 * u * t * ctrl.z + t * t * b.z,
        };
        if (p.y < 0.025f) p.y = 0.025f;
        DrawCylinderEx(prev, p, 0.011f, 0.011f, 8, col);
        prev = p;
    }
}
void face(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 normal, Color color) {
    rlColor4ub(color.r, color.g, color.b, color.a);
    rlNormal3f(normal.x, normal.y, normal.z);
    rlVertex3f(a.x, a.y, a.z); rlVertex3f(b.x, b.y, b.z); rlVertex3f(c.x, c.y, c.z);
    rlVertex3f(a.x, a.y, a.z); rlVertex3f(c.x, c.y, c.z); rlVertex3f(d.x, d.y, d.z);
}

void drawBoxShaded(Vector3 c, Vector3 s, Color base) {
    ++gRenderWork.boxes;
    gRenderWork.baselineTriangles += 72; // Six full thin cubes, each 12 triangles.
    if (gRenderLegacyGeometry) {
        gRenderWork.submittedTriangles += 72;
        drawBoxShadedLegacy(c, s, base);
        return;
    }
    gRenderWork.submittedTriangles += 12;
    const float l = c.x-s.x*.5f, r = c.x+s.x*.5f;
    const float b = c.y-s.y*.5f, t = c.y+s.y*.5f;
    const float n = c.z-s.z*.5f, f = c.z+s.z*.5f;
    const Vector3 lbn{l,b,n}, rbn{r,b,n}, rtn{r,t,n}, ltn{l,t,n};
    const Vector3 lbf{l,b,f}, rbf{r,b,f}, rtf{r,t,f}, ltf{l,t,f};
    // One cuboid; outward-facing CCW triangles, same colors as the original outer faces.
    rlCheckRenderBatchLimit(36);
    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    face(lbf,rbf,rtf,ltf,{0,0,1},Shade(base,1.00f));
    face(rbn,lbn,ltn,rtn,{0,0,-1},Shade(base,.76f));
    face(rbf,rbn,rtn,rtf,{1,0,0},Shade(base,.88f));
    face(lbn,lbf,ltf,ltn,{-1,0,0},Shade(base,.66f));
    face(ltf,rtf,rtn,ltn,{0,1,0},Shade(base,1.14f));
    face(lbn,rbn,rbf,lbf,{0,-1,0},Shade(base,.48f));
    rlEnd();
}

Vector3 cross3(Vector3 a, Vector3 b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
Vector3 unit3(Vector3 a, Vector3 fallback) {
    const float n = vlen(a);
    return n > 1e-6f ? vmul(a,1.0f/n) : fallback;
}

void drawCable(Vector3 a, Vector3 b, Color col) {
    const Vector3 delta = vsub(b,a);
    const float dist = vlen(delta);
    if (dist < 1e-4f) return;
    ++gRenderWork.cables;
    constexpr int oldSegments = 18, oldSides = 8;
    gRenderWork.baselineTriangles += oldSegments*oldSides*4; // Each closed cylinder had top/bottom caps.
    if (gRenderLegacyGeometry) {
        gRenderWork.submittedTriangles += oldSegments*oldSides*4;
        drawCableLegacy(a,b,col);
        return;
    }
    const float sag = std::min(.62f,std::max(.10f,dist*.14f));
    const Vector3 mid = vmul(vadd(a,b),.5f);
    const Vector3 ctrl = {mid.x,mid.y-2.0f*sag,mid.z};
    constexpr int maxSegments = 18, sides = 6;
    const int segs = std::clamp(static_cast<int>(std::ceil(dist*2.0f)), 8, maxSegments);
    // Shared rings form one continuous tube without the invisible cylinder end caps.
    const Vector3 axis = unit3({delta.z,0,-delta.x},{1,0,0});
    constexpr float h = .86602540378f;
    constexpr float cs[sides] = {1,.5f,-.5f,-1,-.5f,.5f};
    constexpr float sn[sides] = {0,h,h,0,-h,-h};
    Vector3 center[maxSegments+1], ring[maxSegments+1][sides], normals[maxSegments+1][sides];
    for (int i=0; i<=segs; ++i) {
        const float t = static_cast<float>(i)/segs, u = 1-t;
        center[i] = vadd(vadd(vmul(a,u*u),vmul(ctrl,2*u*t)),vmul(b,t*t));
        center[i].y = std::max(.025f,center[i].y);
    }
    for (int i=0; i<=segs; ++i) {
        const Vector3 d = unit3(vsub(center[std::min(i+1,segs)],center[std::max(i-1,0)]),unit3(delta,{0,0,1}));
        const Vector3 other = unit3(cross3(d,axis),{0,0,1});
        for (int j=0; j<sides; ++j) {
            normals[i][j] = vadd(vmul(axis,cs[j]),vmul(other,sn[j]));
            ring[i][j] = vadd(center[i],vmul(normals[i][j],.011f));
        }
    }
    gRenderWork.submittedTriangles += 2*sides*segs;
    rlCheckRenderBatchLimit(segs*sides*6);
    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r,col.g,col.b,col.a);
    auto vertex = [&](int i,int j) {
        const Vector3 n = normals[i][j], v = ring[i][j];
        rlNormal3f(n.x,n.y,n.z);
        rlVertex3f(v.x,v.y,v.z);
    };
    for (int i=0; i<segs; ++i) {
        for (int j=0; j<sides; ++j) {
            const int k = (j+1)%sides;
            vertex(i,j); vertex(i,k); vertex(i+1,k);
            vertex(i,j); vertex(i+1,k); vertex(i+1,j);
        }
    }
    rlEnd();
}

// ─────────────────────────── мебель и офис ───────────────────────────
void drawWorkstation(int variant) {
    float s   = (variant == 0) ? -1.0f : 1.0f;
    float dcx = s * 4.3f;
    const float topY = 0.79f;
    const Color wood  = {156, 108, 66, 255};
    const Color woodD = {118, 80, 49, 255};
    const Color metal = {44, 50, 62, 255};

    // стол
    drawBoxShaded({dcx, 0.76f, -3.7f}, {2.7f, 0.06f, 1.18f}, wood);
    drawBoxShaded({dcx - 1.29f, 0.365f, -3.72f}, {0.06f, 0.73f, 1.06f}, metal);
    drawBoxShaded({dcx + 1.29f, 0.365f, -3.72f}, {0.06f, 0.73f, 1.06f}, metal);
    // тумба с ящиками (со стороны, ближней к центру)
    float drX = dcx + s * 0.86f;
    drawBoxShaded({drX, 0.36f, -3.78f}, {0.42f, 0.62f, 0.9f}, woodD);
    for (int k = 0; k < 3; k++)
        DrawCube({drX, 0.55f - k * 0.19f, -3.325f}, 0.2f, 0.018f, 0.012f, {214, 208, 196, 255});

    // монитор
    float monX = dcx + s * 0.48f;
    DrawCube({monX, 0.90f, -3.86f}, 0.10f, 0.22f, 0.07f, {36, 40, 48, 255});
    drawBoxShaded({monX, 0.805f, -3.78f}, {0.42f, 0.03f, 0.24f}, {40, 44, 54, 255});
    drawBoxShaded({monX, 1.31f, -3.83f}, {0.86f, 0.52f, 0.055f}, {28, 31, 38, 255});
    Color scrBg = (variant == 0) ? Color{13, 38, 68, 255} : Color{11, 42, 30, 255};
    Color scrFg = (variant == 0) ? Color{86, 178, 255, 255} : Color{96, 232, 142, 255};
    if(!workshopDisplayOnline(variant)) { scrBg={12,14,20,255}; scrFg=scrBg; }
    else if(!workshopDisplayBooted(variant)) { scrBg={61,43,20,255};scrFg=NC_AMBER; }
    DrawCube({monX, 1.315f, -3.80f}, 0.78f, 0.44f, 0.012f, scrBg);
    DrawCube({monX + .36f,1.08f,-3.79f},.025f,.012f,.008f,workshopMonitorLight(variant));
    DrawCube({monX, 1.505f, -3.793f}, 0.78f, 0.035f, 0.012f, Shade(scrFg, 0.55f));
    const float widths[7] = {0.46f, 0.30f, 0.56f, 0.22f, 0.40f, 0.52f, 0.34f};
    for (int k = 0; k < 7; k++) {
        float w = widths[(k + variant * 3) % 7];
        float indent = (k % 3 == 1) ? 0.06f : ((k % 4 == 2) ? 0.12f : 0.0f);
        DrawCube({monX - 0.35f + indent + w * 0.5f, 1.455f - k * 0.047f, -3.793f},
                 w, 0.016f, 0.012f, Shade(scrFg, (k % 2) ? 0.75f : 1.0f));
    }

    if (!pcCarryManaged(findDevice(variant == 0 ? "pc1" : "pc2"))) {
        // системник
        float twX = dcx - s * 0.88f;
        drawBoxShaded({twX, 1.02f, -3.55f}, {0.24f, 0.46f, 0.48f}, {36, 40, 49, 255});
        DrawCube({twX, 1.02f, -3.303f}, 0.225f, 0.44f, 0.012f, {48, 54, 66, 255});
        DrawCube({twX, 1.14f, -3.296f}, 0.16f, 0.022f, 0.01f, {18, 20, 26, 255});
        DrawCube({twX, 1.085f, -3.296f}, 0.16f, 0.022f, 0.01f, {18, 20, 26, 255});
        DrawCube({twX, 1.205f, -3.294f}, 0.03f, 0.012f, 0.012f,
                 workshopPowerLight(findDevice(variant == 0 ? "pc1" : "pc2")));

        // сетевой порт на морде системника: рамка карты + подпись-точка.
        // Координаты совпадают с pc1:eth0 / pc2:eth0 из buildScene (единственный Ethernet-порт).
        float nicX = twX - s * 0.04f;
        DrawCube({nicX, 0.90f, -3.300f}, 0.105f, 0.070f, 0.006f, {126, 136, 152, 255});
        DrawCube({nicX, 0.90f, -3.297f}, 0.090f, 0.058f, 0.006f, {26, 30, 38, 255});
        DrawCube({nicX - s * 0.034f, 0.928f, -3.294f}, 0.012f, 0.010f, 0.004f,
                 portHasCable(findPort(variant == 0 ? "pc1" : "pc2", "eth0")) ? NC_GREEN : Shade(NC_DIM,.4f));

    }

    // клавиатура и мышь
    drawBoxShaded({monX, 0.805f, -3.2f}, {0.52f, 0.028f, 0.17f}, {56, 62, 74, 255});
    DrawCube({monX, 0.821f, -3.21f}, 0.46f, 0.006f, 0.11f, {86, 94, 110, 255});
    drawBoxShaded({monX - s * 0.42f, 0.812f, -3.2f}, {0.07f, 0.034f, 0.11f}, {70, 74, 86, 255});

    // кружка
    float mugX = dcx + s * 1.0f;
    DrawCylinder({mugX, topY, -3.48f}, 0.046f, 0.040f, 0.11f, 12,
                 variant == 0 ? Color{224, 96, 70, 255} : Color{236, 178, 72, 255});
    DrawCylinder({mugX, topY + 0.10f, -3.48f}, 0.034f, 0.034f, 0.012f, 12, {38, 24, 18, 255});
}

void drawChair(float cx, float cz) {
    const Color fab  = {52, 66, 88, 255};
    const Color dark = {26, 30, 38, 255};
    DrawCube({cx, 0.035f, cz}, 0.56f, 0.07f, 0.56f, dark);
    DrawCylinder({cx, 0.07f, cz}, 0.035f, 0.048f, 0.39f, 10, {40, 44, 54, 255});
    drawBoxShaded({cx, 0.50f, cz}, {0.56f, 0.09f, 0.56f}, fab);
    drawBoxShaded({cx, 0.87f, cz + 0.27f}, {0.54f, 0.56f, 0.08f}, fab);
    DrawCube({cx, 0.81f, cz + 0.225f}, 0.34f, 0.11f, 0.02f, {224, 130, 62, 255});
}

void drawWindow(float sx) {
    const float cy = 1.95f, cz = 1.6f, w = 2.8f, h = 1.5f;
    float gx = sx * 11.985f;
    DrawCube({gx, cy, cz}, 0.02f, h, w, {18, 32, 62, 255});
    // огоньки ночного города
    for (int i = 0; i < 16; i++) {
        float lz = cz - w * 0.5f + 0.2f + fmodf(i * 0.6180339f, 1.0f) * (w - 0.4f);
        float ly = cy - h * 0.5f + 0.2f + fmodf(i * 0.381966f + 0.13f, 1.0f) * (h - 0.4f);
        float lw = 0.05f + 0.05f * fmodf(i * 0.27f, 1.0f);
        Color lc = (i % 3 == 0) ? Color{255, 214, 130, 255}
                 : (i % 3 == 1) ? Color{140, 200, 255, 255}
                                : Color{255, 170, 90, 255};
        DrawCube({gx - sx * 0.012f, ly, lz}, 0.008f, 0.035f, lw, lc);
    }
    const Color frame = {104, 114, 132, 255};
    float fx = sx * 11.96f;
    DrawCube({fx, cy + h * 0.5f + 0.035f, cz}, 0.07f, 0.07f, w + 0.14f, frame);
    DrawCube({fx, cy - h * 0.5f - 0.035f, cz}, 0.07f, 0.07f, w + 0.14f, frame);
    DrawCube({fx, cy, cz - w * 0.5f - 0.035f}, 0.07f, h, 0.07f, frame);
    DrawCube({fx, cy, cz + w * 0.5f + 0.035f}, 0.07f, h, 0.07f, frame);
    DrawCube({fx, cy, cz}, 0.055f, h, 0.045f, frame);
    DrawCube({fx, cy + 0.05f, cz}, 0.055f, 0.045f, w, frame);
    DrawCube({sx * 11.90f, cy - h * 0.5f - 0.085f, cz}, 0.16f, 0.04f, w + 0.24f, {140, 150, 166, 255});
}

void drawServerRack() {
    drawBoxShaded({-7.42f, 1.0f, -1.2f}, {0.78f, 2.0f, 1.1f}, {26, 29, 37, 255});
    DrawCube({-7.022f, 1.0f, -1.2f}, 0.03f, 1.92f, 1.04f, {38, 43, 54, 255});
    DrawCube({-7.0f, 1.0f, -1.685f}, 0.03f, 1.92f, 0.03f, {72, 82, 100, 255});
    DrawCube({-7.0f, 1.0f, -0.715f}, 0.03f, 1.92f, 0.03f, {72, 82, 100, 255});
    for (int r = 0; r < 8; r++) {
        float y = 0.25f + r * 0.21f;
        DrawCube({-7.0f, y, -1.2f}, 0.025f, 0.16f, 0.92f,
                 (r % 2) ? Color{46, 52, 64, 255} : Color{40, 46, 58, 255});
        DrawCube({-6.982f, y, -0.98f}, 0.012f, 0.045f, 0.42f, {20, 23, 30, 255});
        for (int k = 0; k < 3; k++) {
            bool on = workshopBooted(findDevice("srv1")) && ((r * 3 + k) % 4) != 0;
            Color lc = (k == 0) ? Color{90, 255, 150, 255}
                     : (k == 1) ? Color{255, 200, 80, 255}
                                : Color{80, 190, 255, 255};
            if (!on) lc = Shade(lc, 0.3f);
            DrawCube({-6.978f, y + 0.035f, -1.48f + k * 0.09f}, 0.012f, 0.022f, 0.022f, lc);
        }
    }
    // патч-панель наверху
    DrawCube({-6.998f, 1.915f, -1.2f}, 0.03f, 0.09f, 1.0f, {22, 26, 34, 255});
    DrawCube({-6.98f, 1.955f, -1.2f}, 0.012f, 0.012f, 0.96f, {90, 100, 120, 255});
}

void drawSwitch() {
    drawBoxShaded({0.0f, 1.45f, -5.86f}, {1.0f, 0.17f, 0.26f}, {28, 33, 42, 255});
    DrawCube({0.0f, 1.45f, -5.722f}, 0.96f, 0.13f, 0.02f, {40, 47, 60, 255});
    DrawCube({0.0f, 1.50f, -5.714f}, 0.96f, 0.012f, 0.012f, workshopBooted(findDevice("sw1")) ? NC_CYAN : Shade(NC_DIM,.4f));
    DrawCube({-0.43f, 1.455f, -5.71f}, 0.03f, 0.018f, 0.012f, workshopBooted(findDevice("sw1")) ? NC_GREEN : Shade(NC_DIM,.4f));
}

void drawRouter() {
    drawBoxShaded({6.1f, 1.48f, -5.86f}, {0.74f, 0.15f, 0.26f}, {30, 34, 44, 255});
    DrawCube({6.1f, 1.48f, -5.722f}, 0.70f, 0.11f, 0.02f, {46, 52, 66, 255});
    DrawCube({6.1f, 1.415f, -5.714f}, 0.70f, 0.01f, 0.012f, workshopBooted(findDevice("r1")) ? NC_VIOL : Shade(NC_DIM,.4f));
    DrawCylinderEx({5.82f, 1.55f, -5.95f}, {5.74f, 1.90f, -5.95f}, 0.013f, 0.010f, 8, {18, 20, 26, 255});
    DrawCylinderEx({6.38f, 1.55f, -5.95f}, {6.46f, 1.90f, -5.95f}, 0.013f, 0.010f, 8, {18, 20, 26, 255});
}

void drawIsp() {
    drawBoxShaded({7.0f, 1.62f, -5.86f}, {0.34f, 0.22f, 0.22f}, {34, 38, 48, 255});
    DrawCube({7.0f, 1.62f, -5.746f}, 0.30f, 0.18f, 0.012f, {48, 54, 68, 255});
    for (int i = 0; i < 3; i++)
        DrawCube({6.90f + i * 0.045f, 1.70f, -5.738f}, 0.022f, 0.014f, 0.008f,
                 !workshopBooted(findDevice("isp1")) ? Shade(NC_DIM,.4f) : (i == 0 ? Color{96, 240, 150, 255} : (i == 1 ? Color{255, 190, 80, 255} : Color{110, 200, 255, 255})));
}

void drawPrinter() {
    drawBoxShaded({6.35f, 0.545f, 4.3f}, {1.0f, 1.09f, 0.7f}, {58, 64, 78, 255});
    drawBoxShaded({6.35f, 1.12f, 4.3f}, {1.06f, 0.05f, 0.76f}, {140, 98, 60, 255});
    for (int k = 0; k < 2; k++)
        DrawCube({6.35f, 0.80f - k * 0.34f, 3.944f}, 0.22f, 0.02f, 0.012f, {190, 192, 200, 255});
    drawBoxShaded({6.3f, 1.345f, 4.3f}, {0.64f, 0.40f, 0.46f}, {205, 210, 218, 255});
    DrawCube({6.3f, 1.40f, 4.065f}, 0.44f, 0.035f, 0.015f, {24, 26, 32, 255});
    DrawCube({6.3f, 1.552f, 4.3f}, 0.44f, 0.012f, 0.30f, {238, 240, 244, 255});
    DrawCube({6.58f, 1.465f, 4.064f}, 0.05f, 0.018f, 0.012f, workshopBooted(findDevice("prn1")) ? NC_GREEN : Shade(NC_DIM,.4f));
    DrawCube({6.3f, 1.19f, 4.075f}, 0.56f, 0.03f, 0.03f, {150, 156, 168, 255});
}

void drawRoom() {
    // пол-плитка
    DrawCube({0, -0.035f, 0}, 24.6f, 0.05f, 12.6f, {10, 13, 19, 255});
    for (int ix = 0; ix < 24; ix++)
        for (int iz = 0; iz < 12; iz++) {
            Color tc = ((ix + iz) & 1) ? Color{40, 50, 66, 255} : Color{34, 43, 58, 255};
            DrawCube({-12.0f + ix + 0.5f, -0.012f, -6.0f + iz + 0.5f}, 0.975f, 0.024f, 0.975f, tc);
        }
    // ковёр
    DrawCube({0.0f, 0.006f, 0.9f}, 3.9f, 0.012f, 2.4f, {104, 72, 54, 255});
    DrawCube({0.0f, 0.010f, 0.9f}, 3.5f, 0.010f, 2.0f, {58, 46, 46, 255});

    // стены, потолок
    const Color wallCol = {60, 74, 102, 255};
    drawBoxShaded({0, 1.7f, -6.1f}, {24.6f, 3.4f, 0.2f}, wallCol);
    drawBoxShaded({0, 1.7f,  6.1f}, {24.6f, 3.4f, 0.2f}, wallCol);
    drawBoxShaded({-12.1f, 1.7f, 0}, {0.2f, 3.4f, 12.6f}, wallCol);
    drawBoxShaded({ 12.1f, 1.7f, 0}, {0.2f, 3.4f, 12.6f}, wallCol);
    drawBoxShaded({0, 3.3f, 0}, {24.6f, 0.2f, 12.6f}, {52, 62, 80, 255});

    // плинтусы
    const Color trim = {24, 30, 40, 255};
    DrawCube({0, 0.07f, -5.985f}, 24.0f, 0.14f, 0.03f, trim);
    DrawCube({0, 0.07f,  5.985f}, 24.0f, 0.14f, 0.03f, trim);
    DrawCube({-11.985f, 0.07f, 0}, 0.03f, 0.14f, 12.0f, trim);
    DrawCube({ 11.985f, 0.07f, 0}, 0.03f, 0.14f, 12.0f, trim);

    // нижняя панель стен (свой "ремонт" в офисе) + молдинг
    const Color wains = {44, 56, 80, 255};
    const Color mould = {78, 96, 128, 255};
    drawBoxShaded({0, 0.50f, -5.985f}, {24.0f, 1.00f, 0.03f}, wains);
    drawBoxShaded({0, 0.50f,  5.985f}, {24.0f, 1.00f, 0.03f}, wains);
    drawBoxShaded({-11.985f, 0.50f, 0}, {0.03f, 1.00f, 12.0f}, wains);
    drawBoxShaded({ 11.985f, 0.50f, 0}, {0.03f, 1.00f, 12.0f}, wains);
    DrawCube({0, 1.015f, -5.975f}, 24.0f, 0.035f, 0.05f, mould);
    DrawCube({0, 1.015f,  5.975f}, 24.0f, 0.035f, 0.05f, mould);
    DrawCube({-11.975f, 1.015f, 0}, 0.05f, 0.035f, 12.0f, mould);
    DrawCube({ 11.975f, 1.015f, 0}, 0.05f, 0.035f, 12.0f, mould);

    // потолочные светильники
    for (float lx : {-9.5f,-3.8f, 3.8f,9.5f})
        for (float lz : {-3.5f, 0.0f, 3.5f}) {
            DrawCube({lx, 3.135f, lz}, 2.6f, 0.05f, 0.72f, {44, 50, 62, 255});
            DrawCube({lx, 3.105f, lz}, 2.48f, 0.03f, 0.6f, {255, 246, 220, 255});
        }

    // плакаты-схемы на задней стене (по бокам от SW-1)
    for (int s = 0; s < 2; s++) {
        float px = (s == 0) ? -2.15f : 2.15f;
        Color acc = (s == 0) ? Color{86, 200, 255, 255} : Color{181, 140, 255, 255};
        Color ln  = {122, 142, 172, 255};
        DrawCube({px, 1.98f, -5.985f}, 1.06f, 0.80f, 0.03f, {96, 106, 126, 255});
        DrawCube({px, 1.98f, -5.965f}, 0.96f, 0.70f, 0.03f, {26, 34, 50, 255});
        DrawCube({px - 0.27f, 2.10f, -5.943f}, 0.17f, 0.10f, 0.012f, acc);
        DrawCube({px + 0.24f, 2.13f, -5.943f}, 0.17f, 0.10f, 0.012f, {232, 238, 246, 255});
        DrawCube({px + 0.22f, 1.83f, -5.943f}, 0.20f, 0.08f, 0.012f, {255, 194, 71, 255});
        DrawCube({px - 0.29f, 1.82f, -5.943f}, 0.13f, 0.07f, 0.012f, {94, 240, 138, 255});
        DrawCube({px - 0.08f, 2.08f, -5.938f}, 0.26f, 0.016f, 0.01f, ln);
        DrawCube({px + 0.19f, 1.99f, -5.938f}, 0.016f, 0.19f, 0.01f, ln);
        DrawCube({px - 0.14f, 1.875f, -5.938f}, 0.15f, 0.016f, 0.01f, ln);
        DrawCube({px + 0.06f, 1.88f, -5.938f}, 0.016f, 0.10f, 0.01f, ln);
    }

    // окна
    drawWindow(-1.0f);
    drawWindow( 1.0f);

    // дверь на передней стене
    const Color doorCol = {92, 62, 40, 255};
    drawBoxShaded({-4.8f, 1.06f, 5.97f}, {0.98f, 2.12f, 0.05f}, doorCol);
    DrawCube({-4.8f, 1.62f, 5.94f}, 0.62f, 0.72f, 0.012f, {74, 50, 33, 255});
    DrawCube({-4.8f, 0.66f, 5.94f}, 0.62f, 0.72f, 0.012f, {74, 50, 33, 255});
    DrawCube({-5.335f, 1.12f, 5.965f}, 0.09f, 2.3f, 0.09f, {54, 62, 78, 255});
    DrawCube({-4.265f, 1.12f, 5.965f}, 0.09f, 2.3f, 0.09f, {54, 62, 78, 255});
    DrawCube({-4.8f, 2.28f, 5.965f}, 1.16f, 0.09f, 0.09f, {54, 62, 78, 255});
    DrawSphere({-4.42f, 1.05f, 5.92f}, 0.035f, {214, 176, 90, 255});

    // белая доска со стикерами
    DrawCube({1.2f, 1.75f, 5.955f}, 3.3f, 1.5f, 0.04f, {118, 128, 146, 255});
    DrawCube({1.2f, 1.75f, 5.94f}, 3.15f, 1.35f, 0.05f, {234, 239, 245, 255});
    const Color notes[6] = {{255, 214, 90, 255}, {255, 130, 150, 255}, {120, 220, 255, 255},
                            {150, 240, 150, 255}, {255, 170, 90, 255}, {200, 160, 255, 255}};
    for (int i = 0; i < 6; i++) {
        float nx = 0.2f + (i % 3) * 0.42f + (i / 3) * 1.35f;
        float ny = 2.05f - (i % 2) * 0.42f - (i / 3) * 0.12f;
        DrawCube({nx, ny, 5.905f}, 0.15f, 0.15f, 0.01f, notes[i]);
    }
    for (int k = 0; k < 4; k++)
        DrawCube({0.62f, 1.85f - k * 0.12f, 5.908f}, 0.46f - (k % 2) * 0.14f, 0.022f, 0.01f, {70, 80, 96, 255});
    DrawCube({1.2f, 0.985f, 5.90f}, 3.2f, 0.04f, 0.08f, {118, 128, 146, 255});

    // кабель-канал под SW-1
    DrawCube({0, 0.20f, -5.975f}, 13.0f, 0.07f, 0.04f, {48, 56, 70, 255});
    DrawCube({0, 0.82f, -5.975f}, 0.09f, 1.28f, 0.04f, {48, 56, 70, 255});

    // растение в углу
    DrawCylinder({7.2f, 0.0f, -5.2f}, 0.22f, 0.16f, 0.42f, 12, {124, 78, 54, 255});
    DrawCylinder({7.2f, 0.42f, -5.2f}, 0.2f, 0.2f, 0.02f, 12, {46, 32, 24, 255});
    DrawCylinder({7.2f, 0.44f, -5.2f}, 0.025f, 0.03f, 0.4f, 8, {70, 50, 34, 255});
    const Color leafA = {46, 118, 72, 255}, leafB = {62, 142, 86, 255};
    DrawSphere({7.2f, 0.82f, -5.2f}, 0.28f, leafA);
    DrawSphere({6.98f, 1.02f, -5.12f}, 0.20f, leafB);
    DrawSphere({7.40f, 1.05f, -5.28f}, 0.22f, leafA);
    DrawSphere({7.22f, 1.22f, -5.2f}, 0.17f, leafB);
}

void drawPorts3D(float time, int hover, int pending) {
    float pulse = 0.5f + 0.5f * sinf(time * 6.0f);

    for (int i = 0; i < (int)gPorts.size(); i++) {
        Port& p = gPorts[i];
        if (p.parent >= 0 || pcCarryIsHeld(p.dev)) continue;               // подинтерфейсы рисуются на месте родителя
        bool zf = fabsf(p.normal.z) > fabsf(p.normal.x);

        // гнездо
        if (zf) DrawCube(p.pos, 0.052f, 0.036f, 0.022f, {8, 10, 14, 255});
        else    DrawCube(p.pos, 0.022f, 0.036f, 0.052f, {8, 10, 14, 255});

        // светодиод над портом
        Vector3 base = vadd(p.pos, vmul(p.normal, 0.012f));
        Vector3 led  = {base.x, base.y + 0.042f, base.z};
        bool up = portHasCable(i);
        bool traffic = up && i < (int)gPortTrafficUntil.size() && gTime < gPortTrafficUntil[i];
        Color ledc;
        if (traffic) {
            bool blink = fmodf((float)gTime * 9.0f + i * 0.37f, 1.0f) < 0.5f;
            ledc = blink ? Color{235, 255, 240, 255} : Color{96, 255, 160, 255};
        }
        else if (pending == i)      ledc = {255, 205, 80, 255};
        else if (hover == i)        ledc = {120, 235, 255, 255};
        else if (up)                ledc = {95, 255, 155, 255};
        else if (p.link >= 0)       ledc = {255, 110, 96, 255};   // кабель есть, но порт выключен
        else                        ledc = {64, 72, 86, 255};
        bool bright = (up || hover == i || pending == i || traffic);
        if (gRenderLegacyGeometry) {
            DrawSphere(led, (bright || traffic) ? 0.013f : 0.009f, ledc);
            if (traffic) DrawSphere(led, 0.024f, Color{96, 255, 170, 55});
        } else {
            DrawSphereEx(led, (bright || traffic) ? 0.013f : 0.009f, 4, 8, ledc);
            if (traffic) DrawSphereEx(led, 0.024f, 4, 8, Color{96, 255, 170, 55});
        }

        // штекер с цветной манжетой
        if (p.link >= 0) {
            if (zf) {
                DrawCube(vadd(p.pos, vmul(p.normal, 0.016f)), 0.040f, 0.030f, 0.026f, {198, 204, 214, 255});
                DrawCube(vadd(p.pos, vmul(p.normal, 0.030f)), 0.046f, 0.034f, 0.016f, p.linkColor);
            } else {
                DrawCube(vadd(p.pos, vmul(p.normal, 0.016f)), 0.026f, 0.030f, 0.040f, {198, 204, 214, 255});
                DrawCube(vadd(p.pos, vmul(p.normal, 0.030f)), 0.016f, 0.034f, 0.046f, p.linkColor);
            }
        }
    }

    // подсветка выбранного/наведённого порта
    if (hover >= 0) {
        Port& p = gPorts[hover];
        DrawSphereWires(vadd(p.pos, vmul(p.normal, 0.03f)), 0.056f + 0.010f * pulse, 4, 8, {120, 235, 255, 255});
    }
    if (pending >= 0) {
        Port& p = gPorts[pending];
        DrawSphereWires(vadd(p.pos, vmul(p.normal, 0.03f)), 0.068f + 0.012f * pulse, 4, 8, {255, 205, 80, 255});
    }
}

void drawCables3D() {
    for (int i = 0; i < (int)gPorts.size(); i++) {
        int j = gPorts[i].link;
        if (j <= i) continue;
        Vector3 a = vadd(gPorts[i].pos, vmul(gPorts[i].normal, 0.036f));
        Vector3 b = vadd(gPorts[j].pos, vmul(gPorts[j].normal, 0.036f));
        drawCable(a, b, gPorts[i].linkColor);
    }
}
}  // namespace

// ═══════════════════════════ СБОРКА СЦЕНЫ ═══════════════════════════
void buildScene() {
    pcCarryReset();
    resetTopology();
    gColliders.clear();
    gToasts.clear();
    gPending = -1; gHover = -1; gHoverDev = -1; gNextColor = 0;

    // --- устройства и их порты ---
    // У настольных PC ровно один Ethernet-порт (eth0) прямо на передней панели системника.
    addDevice("pc1", "PC-1", "pc", {-4.78f, 1.62f, -3.85f}, {86, 200, 255, 255});
    addPort("pc1", "eth0", {-3.38f, 0.90f, -3.293f}, {0, 0, 1});

    addDevice("pc2", "PC-2", "pc", {4.78f, 1.62f, -3.85f}, {96, 232, 142, 255});
    addPort("pc2", "eth0", {3.38f, 0.90f, -3.293f}, {0, 0, 1});

    addDevice("sw1", "SW-1", "switch", {0.0f, 1.88f, -5.80f}, {70, 190, 255, 255});
    for (int i = 0; i < 8; i++) {
        float x = -0.3325f + i * 0.095f;
        addPort("sw1", fmt("p%d", i + 1).c_str(), {x, 1.43f, -5.708f}, {0, 0, 1});
    }

    addDevice("r1", "R-1", "router", {6.1f, 2.35f, -5.82f}, {181, 140, 255, 255});
    const char* rnames[4] = {"wan", "lan1", "lan2", "lan3"};
    for (int i = 0; i < 4; i++) {
        float x = 6.1f - 0.21f + i * 0.14f;
        addPort("r1", rnames[i], {x, 1.455f, -5.708f}, {0, 0, 1});
    }

    addDevice("srv1", "SRV-1", "server", {-6.95f, 2.44f, -1.2f}, {255, 194, 71, 255});
    addPort("srv1", "eth0", {-6.979f, 1.90f, -1.38f}, {1, 0, 0});
    addPort("srv1", "eth1", {-6.979f, 1.90f, -1.02f}, {1, 0, 0});

    addDevice("prn1", "PRN-1", "printer", {6.3f, 1.84f, 4.3f}, {255, 107, 181, 255});
    addPort("prn1", "eth0", {6.50f, 1.27f, 4.07f}, {0, 0, 1});

    addDevice("isp1", "ISP", "isp", {7.0f, 2.10f, -5.82f}, {120, 214, 170, 255});
    addPort("isp1", "eth0", {7.0f, 1.53f, -5.706f}, {0, 0, 1});

    // якоря корпусов (по ним тоже ловится устройство под прицелом)
    gDevs[findDevice("pc1")].body  = {-3.42f, 1.02f, -3.55f};
    gDevs[findDevice("pc2")].body  = { 3.42f, 1.02f, -3.55f};
    gDevs[findDevice("sw1")].body  = { 0.0f, 1.45f, -5.82f};
    gDevs[findDevice("r1")].body   = { 6.1f, 1.48f, -5.82f};
    gDevs[findDevice("srv1")].body = {-7.3f, 1.2f, -1.2f};
    gDevs[findDevice("prn1")].body = { 6.35f, 1.0f, 4.3f};
    gDevs[findDevice("isp1")].body = { 7.0f, 1.62f, -5.86f};

    // --- имена устройств и IP-план ---
    // LAN 192.168.10.0/24  (PC-1, PC-2, PRN-1, шлюз R-1.lan1, DHCP-пул .100–.199)
    // SRV 192.168.20.0/24  (SRV-1, шлюз R-1.lan2)
    gDevs[findDevice("pc1")].hostname = "pc-1";
    gDevs[findDevice("pc2")].hostname = "pc-2";
    gDevs[findDevice("sw1")].hostname = "sw-1";
    gDevs[findDevice("r1")].hostname = "r-1";
    gDevs[findDevice("srv1")].hostname = "srv-1";
    gDevs[findDevice("prn1")].hostname = "prn-1";
    gDevs[findDevice("isp1")].hostname = "isp";
    gDevs[findDevice("r1")].dhcpServer = true;
    gDevs[findDevice("r1")].dnsServer = true;
    gDevs[findDevice("r1")].dnsRecords.push_back({"gateway.office", ipMake(192, 168, 10, 1)});
    gDevs[findDevice("srv1")].dnsServer = true;
    gDevs[findDevice("srv1")].dnsRecords.push_back({"srv-1", ipMake(192, 168, 20, 10)});
    gDevs[findDevice("srv1")].dnsRecords.push_back({"files.office", ipMake(192, 168, 20, 10)});

    setNetCfg("pc1",  "eth0", "192.168.10.11", 24, "192.168.10.1");
    setNetCfg("pc2",  "eth0", "192.168.10.12", 24, "192.168.10.1");
    setNetCfg("prn1", "eth0", "192.168.10.20", 24, "192.168.10.1");
    setNetCfg("srv1", "eth0", "192.168.20.10", 24, "192.168.20.1");
    setNetCfg("r1", "lan1", "192.168.10.1", 24);
    setNetCfg("r1", "lan2", "192.168.20.1", 24);
    setNetCfg("r1", "lan3", "172.16.30.1", 24);
    setNetCfg("r1", "wan",  "10.0.0.2", 24, "10.0.0.1");
    setNetCfg("isp1", "eth0", "10.0.0.1", 24);

    // --- коллизии мебели (XZ-прямоугольники) ---
    addCollider(-5.70f, -4.32f, -2.90f, -3.08f);   // стол PC-1
    addCollider( 2.90f, -4.32f,  5.70f, -3.08f);   // стол PC-2
    addCollider(-4.64f, -2.90f, -3.96f, -2.20f);   // стул 1
    addCollider( 3.96f, -2.90f,  4.64f, -2.20f);   // стул 2
    addCollider(-7.85f, -1.78f, -6.92f, -0.62f);   // стойка SRV-1
    addCollider( 5.82f,  3.92f,  6.88f,  4.68f);   // столик с принтером
    addCollider( 6.94f, -5.52f,  7.52f, -4.92f);   // растение

    addCollider(PcServiceDesk.x-1.225f,PcServiceDesk.z-.55f,PcServiceDesk.x+1.225f,PcServiceDesk.z+.55f); // service bench

    // --- кабели "из коробки": PC-1 и SRV-1 к SW-1, R-1.wan к ISP ---
    workshopReset();
    connectByName("pc1", "eth0", "sw1", "p1", 0);
    connectByName("srv1", "eth0", "sw1", "p2", 1);
    connectByName("r1", "wan", "isp1", "eth0", 2);
    gNextColor = 3;
}

bool worldPlacementFree(float x0, float z0, float x1, float z1) {
    // Query only the fixed world. The workshop checks its own delivery table and furniture.
    if (!std::isfinite(x0) || !std::isfinite(z0) || !std::isfinite(x1) || !std::isfinite(z1)
        || x0 >= x1 || z0 >= z1) return false;
    constexpr float wallClearance = 0.05f;
    if (x0 < -ROOM_HX + wallClearance || x1 > ROOM_HX - wallClearance
        || z0 < -ROOM_HZ + wallClearance || z1 > ROOM_HZ - wallClearance) return false;
    auto overlaps = [&](const AABB2& b, float gap = 0.0f) {
        return x0 < b.x1 + gap && x1 > b.x0 - gap && z0 < b.z1 + gap && z1 > b.z0 - gap;
    };
    // Small service clearance preserves the access gap between the legacy furniture and new bays.
    for (const AABB2& b : gColliders) if (overlaps(b, 0.12f)) return false;
    // Wall-mounted equipment does not have a ground collision box for the player, but
    // tall furniture must not be built through it. Keep the entrance approach unobstructed.
    const AABB2 fixedNoBuild[] = {
        {-0.55f, -6.0f, 0.55f, -5.60f},       // SW-1
        {5.65f, -6.0f, 6.55f, -5.60f},        // R-1
        {6.76f, -6.0f, 7.24f, -5.60f},        // ISP
        {-5.65f, 5.15f, -3.95f, 6.0f},        // entrance approach
    };
    for (const AABB2& b : fixedNoBuild) if (overlaps(b)) return false;
    return true;
}

void resolveCollisions(float& x, float& z) {
    x = std::max(-ROOM_HX + PLR_R + 0.05f, std::min(ROOM_HX - PLR_R - 0.05f, x));
    z = std::max(-ROOM_HZ + PLR_R + 0.05f, std::min(ROOM_HZ - PLR_R - 0.05f, z));
    for (const AABB2& b : gColliders) {
        float x0 = b.x0 - PLR_R, x1 = b.x1 + PLR_R;
        float z0 = b.z0 - PLR_R, z1 = b.z1 + PLR_R;
        if (x > x0 && x < x1 && z > z0 && z < z1) {
            float dl = x - x0, dr = x1 - x, dn = z - z0, df = z1 - z;
            float m = std::min(std::min(dl, dr), std::min(dn, df));
            if (m == dl) x = x0;
            else if (m == dr) x = x1;
            else if (m == dn) z = z0;
            else z = z1;
        }
    }
    workshopResolveCollisions(x,z);
}

void worldDrawCable(Vector3 a, Vector3 b, Color c) { drawCable(a,b,c); }

void drawWorld(float time, int hover, int pending) {
    drawRoom();
    drawWorkstation(0);
    drawWorkstation(1);
    drawChair(-4.3f, -2.55f);
    drawChair( 4.3f, -2.55f);
    drawServerRack();
    drawSwitch();
    drawRouter();
    drawIsp();
    drawPrinter();
    workshopDrawWorld();
    pcCarryDrawWorld();
    drawPorts3D(time, hover, pending);
    drawCables3D();
}
