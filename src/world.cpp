#include "plug_visibility.hpp"
#include "player.hpp"
#include "ui.hpp"
// world.cpp — сборка сцены и вся 3D-отрисовка офиса (комната, мебель, железо, порты, кабели).
#include "world.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"
#include "assets3d.hpp"
#include "window_decor.hpp"
#include "flex_cable.hpp"
#include "app.hpp"
#include "workshop.hpp"
#include "render.hpp"
#include <rlgl.h>

void worldDrawDesk(Vector3 floorCenter, float width, float depth, float topY, float yaw) {
    Vector3 center={floorCenter.x,topY*.5f,floorCenter.z};
    const bool sideways=std::abs(std::sin(yaw*DEG2RAD))>.7f;
    artContactShadow({floorCenter.x,.002f,floorCenter.z},(sideways?depth:width)*.56f,(sideways?width:depth)*.62f,.18f);
    if(drawAsset3D("desk",center,{width,topY,depth},yaw)) return;
    rlPushMatrix();rlTranslatef(floorCenter.x,0,floorCenter.z);rlRotatef(yaw,0,1,0);
    DrawCube({0,topY-.035f,0},width,.07f,depth,{156,108,66,255});
    for(float x:{-width*.45f,width*.45f}) for(float z:{-depth*.40f,depth*.40f})
        DrawCube({x,(topY-.07f)*.5f,z},.08f,topY-.07f,.08f,{44,50,62,255});
    rlPopMatrix();
}
void worldDrawMonitor(Vector3 panel, float width, float topY, float yaw, bool powered, bool booted, Color light, Color foreground) {
    // Logical monitor screen faces local +Z, while the mesh's screen faces -Z.
    const float h=std::max(.50f,(panel.y-topY)/.684f), dep=.24f;
    const float r=yaw*DEG2RAD, sn=sinf(r), cs=cosf(r);
    auto location=[&](Vector3 q){return vadd(panel,{q.x*cs+q.z*sn,q.y,-q.x*sn+q.z*cs});};
    const Vector3 center=location({0,-h*.184f,.03f-dep*.499f});
    const bool modeled=drawAsset3D("monitor",center,{width,h,dep},yaw+180.f);
    rlPushMatrix();rlTranslatef(panel.x,panel.y,panel.z);rlRotatef(yaw,0,1,0);
    if(!modeled){
        DrawCube({0,0,0},width,.48f,.07f,{31,37,44,255});
        DrawCube({0,-(panel.y-topY)*.70f,0},.08f,.28f,.08f,{42,48,55,255});
        DrawCube({0,topY-panel.y+.014f,0},.35f,.028f,.20f,{42,48,55,255});
    }
    const Color bg=powered?(booted?Color{14,39,58,255}:Color{61,43,20,255}):Color{12,14,20,255};
    const Color ink=booted?foreground:NC_AMBER;
    const float sh=modeled?h*.505f:.40f, sw=width*(modeled?.86f:.90f), faceZ=.038f;
    DrawCube({0,0,faceZ},sw,sh,.004f,bg);
    if(powered){
        DrawCube({0,sh*.40f,faceZ+.004f},sw*.94f,.023f,.003f,Shade(ink,.55f));
        for(int i=0;i<5;i++){
            float w=sw*(.36f+((i*3)%5)*.11f);
            DrawCube({-sw*.42f+w*.5f,sh*.25f-i*sh*.15f,faceZ+.006f},w,.011f,.003f,Shade(ink,(i%2)?.75f:1.f));
        }
    }
    (void)light; // physical power lamp is owned by cablingDrawWorld.
    rlPopMatrix();
}

Vector3 worldEthernetOffset(bool router,int portIndex,Vector3 size) {
    // Measured model bounds, normalized authored socket origins and 180 degree asset yaw.
    // Physical numbering follows the visible left-to-right row seen from the service aisle.
    const float mx=router?.195f-.14f*portIndex:.349f-.107f*portIndex;
    const float x=-mx*size.x/(router?.96f:1.f);
    const float y=(router?(-.01f-.0275f)/.935f:-.025f/.92f)*size.y;
    return {x,y,size.z*.5f+.003f};
}
namespace {
Vector3 quarter(Vector3 v,int r) {
    switch((r%4+4)%4){case 1:return {v.z,v.y,-v.x};case 2:return {-v.x,v.y,-v.z};case 3:return {-v.z,v.y,v.x};default:return v;}
}
AABB2 localBounds(Vector3 root,Vector3 offset,Vector3 size,int rot=0) {
    const Vector3 p=vadd(root,quarter(offset,rot));
    if(rot%2)std::swap(size.x,size.z);
    return {p.x-size.x*.5f,p.z-size.z*.5f,p.x+size.x*.5f,p.z+size.z*.5f};
}
void addSupport(std::vector<CableSupport>* out,Vector3 root,Vector3 offset,Vector3 size,int rot,float top) {
    if(out)out->push_back({localBounds(root,offset,size,rot),top});
}
void addObstacle(std::vector<CableObstacle>* out,Vector3 root,Vector3 offset,Vector3 size,int rot,float bottom,float top) {
    if(out)out->push_back({localBounds(root,offset,size,rot),bottom,top});
}
}
void worldDeskCableGeometry(Vector3 p,float w,float dep,float h,int r,std::vector<CableSupport>* supports,std::vector<CableObstacle>* obstacles) {
    addSupport(supports,p,{}, {w,0,dep},r,h);
    // Authored tabletop, 4 metal legs with rubber feet and side/back apron; no phantom solid desk volume.
    addObstacle(obstacles,p,{}, {w,0,dep},r,h*.875f,h);
    for(float x:{-.40f,.40f})for(float z:{-.38f,.38f}) {
        addObstacle(obstacles,p,{x*w,0,z*dep},{w*.075f,0,dep*.075f},r,h*.05f,h*.89f);
        addObstacle(obstacles,p,{x*w,0,z*dep},{w*.14f,0,dep*.14f},r,0,h*.07f);
    }
    addObstacle(obstacles,p,{0,0,.375f*dep},{w*.79f,0,dep*.045f},r,h*.37f,h*.85f);
}
void worldRackCableGeometry(Vector3 p,float w,float dep,int r,std::vector<CableSupport>* supports,std::vector<CableObstacle>* obstacles) {
    addSupport(supports,p,{}, {w,0,dep},r,2.f);
    addSupport(supports,p,{}, {w*.84f,0,dep*.98f},r,.32f);
    for(float x:{-.46f,.46f}) {
        addObstacle(obstacles,p,{x*w,0,-.03f*dep},{w*.08f,0,dep*.90f},r,.12f,1.88f);
        addObstacle(obstacles,p,{x*w,0,.43f*dep},{w*.065f,0,dep*.07f},r,.08f,1.92f);
    }
    addObstacle(obstacles,p,{0,0,-.465f*dep},{w*.84f,0,dep*.03f},r,.1f,1.9f);
    addObstacle(obstacles,p,{}, {w,0,dep},r,0,.14f);
    addObstacle(obstacles,p,{}, {w,0,dep},r,1.86f,2.f);
}
void worldMonitorCableGeometry(Vector3 p,float w,float tabletop,int r,std::vector<CableObstacle>& obstacles) {
    const float h=std::max(.50f,(p.y-tabletop)/.684f), dep=.24f;
    const float mz=.030f-dep*.499f;
    addObstacle(&obstacles,p,{0,0,mz+.405f*dep},{w*.98f,0,dep*.15f},r,p.y-h*.324f,p.y+h*.316f);
    addObstacle(&obstacles,p,{0,0,mz+.02f*dep},{w*.12f,0,dep*.12f},r,tabletop+h*.08f,p.y-h*.28f);
    addObstacle(&obstacles,p,{0,0,mz-.05f*dep},{w*.58f,0,dep*.9f},r,tabletop,tabletop+h*.105f);
}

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
    const float sign=variant==0?-1.f:1.f, dcx=sign*4.3f, monX=dcx+sign*.48f;
    const int d=findDevice(variant==0?"pc1":"pc2");
    worldDrawDesk({dcx,0,-3.7f},2.7f,1.18f,.79f,0);
    worldDrawMonitor({monX,1.31f,-3.83f},.86f,.79f,0,workshopDisplayOnline(variant),
        workshopDisplayBooted(variant),workshopMonitorLight(variant),variant==0?Color{86,178,255,255}:Color{96,232,142,255});
    // One authoritative model/size/paint for original, moved, carried and newly ordered cases.
    if(d>=0&&!pcCarryManaged(d))workshopPcDrawTower(d,gDevs[d].body,pcCarryRotation(d));
    if(!drawAsset3D("keyboard",{monX,.813f,-3.2f},{.52f,.046f,.17f},180.f))
        drawBoxShaded({monX,.813f,-3.2f},{.52f,.046f,.17f},{56,62,74,255});
    if(!drawAsset3D("mouse",{monX-sign*.42f,.813f,-3.2f},{.07f,.046f,.11f},180.f))
        drawBoxShaded({monX-sign*.42f,.813f,-3.2f},{.07f,.046f,.11f},{70,74,86,255});
    float mugX=dcx+sign*1.f;
    DrawCylinder({mugX,.79f,-3.48f},.046f,.04f,.11f,12,variant==0?Color{224,96,70,255}:Color{236,178,72,255});
    DrawCylinder({mugX,.89f,-3.48f},.034f,.034f,.012f,12,{38,24,18,255});
}

void drawChair(float cx, float cz) {
    artContactShadow({cx,.002f,cz},.38f,.44f,.14f);
    if(drawAsset3D("chair",{cx,.575f,cz},{.64f,1.15f,.70f},0.f))return;
    const Color fab  = {52, 66, 88, 255};
    const Color dark = {26, 30, 38, 255};
    DrawCube({cx, 0.035f, cz}, 0.56f, 0.07f, 0.56f, dark);
    DrawCylinder({cx, 0.07f, cz}, 0.035f, 0.048f, 0.39f, 10, {40, 44, 54, 255});
    drawBoxShaded({cx, 0.50f, cz}, {0.56f, 0.09f, 0.56f}, fab);
    drawBoxShaded({cx, 0.87f, cz + 0.27f}, {0.54f, 0.56f, 0.08f}, fab);
    DrawCube({cx, 0.81f, cz + 0.225f}, 0.34f, 0.11f, 0.02f, {224, 130, 62, 255});
}

void drawWindow(float sx) {
    constexpr float cy=(RoomDecor::windowBottom+RoomDecor::windowTop)*.5f;
    constexpr float cz=RoomDecor::windowZ,w=RoomDecor::windowWidth,h=RoomDecor::windowTop-RoomDecor::windowBottom;
    // The side wall has a real opening. Glass is only a single lightly tinted transparent plane.
    if(RoomDecor::possiblyVisible(sx,playerCamera())) RoomDecor::glass(sx);
    const Color frame{128,139,145,255},seal{75,87,90,255};
    const float fx=sx*11.96f;
    // Recessed outer sill and double frame casing leave the opening visible, including the exterior geometry.
    for(float side:{-1.f,1.f}) {
        DrawCube({fx,cy+side*(h*.5f+.026f),cz},.13f,.073f,w+.15f,frame);
        DrawCube({fx,cy,cz+side*(w*.5f+.026f)},.13f,h,.073f,frame);
        DrawCube({sx*12.165f,cy+side*(h*.5f-.023f),cz},.07f,.045f,w,seal);
        DrawCube({sx*12.165f,cy,cz+side*(w*.5f-.023f)},.07f,h,.045f,seal);
    }
    DrawCube({fx,cy,cz},.115f,h,.065f,frame);
    DrawCube({fx,cy+.05f,cz},.105f,.052f,w,frame);
    DrawCube({sx*11.91f,RoomDecor::windowBottom-.066f,cz},.28f,.055f,w+.27f,{182,192,185,255});
    DrawCube({sx*11.883f,RoomDecor::windowBottom-.103f,cz},.12f,.025f,w+.26f,{133,146,144,255});
}
void drawSideWall(float sx,Color wallCol) {
    // Four solid wall segments surround an actual hole, instead of drawing a faux window on a solid cube.
    // World collision is unchanged; the player never crosses the exterior boundary.
    constexpr float zmin=-6.3f,zmax=6.3f,ymin=0.f,ymax=3.4f;
    constexpr float a=RoomDecor::windowZ-RoomDecor::windowWidth*.5f,b=RoomDecor::windowZ+RoomDecor::windowWidth*.5f;
    constexpr float low=RoomDecor::windowBottom,high=RoomDecor::windowTop;
    const float x=sx*12.1f;
    drawBoxShaded({x,(ymin+ymax)*.5f,(zmin+a)*.5f},{.2f,ymax-ymin,a-zmin},wallCol);
    drawBoxShaded({x,(ymin+ymax)*.5f,(b+zmax)*.5f},{.2f,ymax-ymin,zmax-b},wallCol);
    drawBoxShaded({x,(ymin+low)*.5f,(a+b)*.5f},{.2f,low-ymin,b-a},wallCol);
    drawBoxShaded({x,(high+ymax)*.5f,(a+b)*.5f},{.2f,ymax-high,b-a},wallCol);
}

void drawServerRack() {
    // Fixed rack and five decorative units remain; the functional sixth chassis and
    // its attached I/O strip are owned and rendered by server_move.cpp.
    if(drawAsset3D("rack",{-7.42f,1.f,-1.2f},{1.10f,2.f,.78f},-90.f)) {
        for(int i=0;i<5;i++){float y=.29f+i*.245f;if(!drawAsset3D("server",{-7.40f,y,-1.2f},{.94f,.17f,.70f},-90.f))DrawCube({-7.40f,y,-1.2f},.70f,.17f,.94f,{46,52,64,255});}
        DrawCube({-7.41f,1.410f,-1.2f},.76f,.04f,1.0f,{66,76,82,255});
        for(float z:{-1.70f,-.70f})DrawCube({-7.00f,.98f,z},.038f,1.80f,.034f,{64,75,82,255});return;
    }
    drawBoxShaded({-7.42f,1.0f,-1.2f},{.78f,2.f,1.10f},{26,29,37,255});
    for(int i=0;i<5;i++)DrawCube({-7.40f,.29f+i*.245f,-1.2f},.70f,.17f,.94f,{46,52,64,255});
    DrawCube({-7.41f,1.410f,-1.2f},.76f,.04f,1.f,{66,76,82,255});
}

void drawWallEquipmentShelf(Vector3 p,Vector3 size) {
    const float top=p.y-size.y*.5f,w=size.x+.10f,front=p.z+size.z*.5f+.045f;
    DrawCube({p.x,top-.020f,(-5.985f+front)*.5f},w,.04f,front+5.985f,{72,84,86,255});
    for(float x:{p.x-w*.36f,p.x+w*.36f}) {
        DrawCube({x,top-.12f,-5.965f},.036f,.20f,.032f,{59,70,74,255});
        DrawCube({x,top-.053f,(-5.965f+front)*.5f},.036f,.052f,front+5.965f,{59,70,74,255});
    }
}
void drawSwitch() {
    drawWallEquipmentShelf(StaticSwitchCenter,StaticSwitchSize);
    if(!drawAsset3D("switch",{0,1.45f,-5.86f},{1.f,.17f,.26f},180.f))
        drawBoxShaded({0,1.45f,-5.86f},{1.f,.17f,.26f},{28,33,42,255});
}
void drawRouter() {
    drawWallEquipmentShelf(StaticRouterCenter,StaticRouterSize);
    if(!drawAsset3D("router",{6.1f,1.48f,-5.86f},{.74f,.15f,.26f},180.f))
        drawBoxShaded({6.1f,1.48f,-5.86f},{.74f,.15f,.26f},{30,34,44,255});
}
void drawIsp() {
    drawWallEquipmentShelf(StaticIspCenter,StaticIspSize);
    if(!drawAsset3D("router",{7.f,1.62f,-5.86f},{.34f,.22f,.22f},180.f))
        drawBoxShaded({7.f,1.62f,-5.86f},{.34f,.22f,.22f},{34,38,48,255});
}
void drawPrinter() {
    drawBoxShaded({6.35f, 0.545f, 4.3f}, {1.0f, 1.09f, 0.7f}, {58, 64, 78, 255});
    drawBoxShaded({6.35f, 1.12f, 4.3f}, {1.06f, 0.05f, 0.76f}, {140, 98, 60, 255});
    for (int k = 0; k < 2; k++)
        DrawCube({6.35f, 0.80f - k * 0.34f, 3.944f}, 0.22f, 0.02f, 0.012f, {190, 192, 200, 255});
    if(!drawAsset3D("printer",{6.30f,1.345f,4.30f},{.64f,.40f,.46f},0.f)) {
        drawBoxShaded({6.3f, 1.345f, 4.3f}, {0.64f, 0.40f, 0.46f}, {205, 210, 218, 255});
        DrawCube({6.3f, 1.40f, 4.065f}, 0.44f, 0.035f, 0.015f, {24, 26, 32, 255});
        DrawCube({6.3f, 1.552f, 4.3f}, 0.44f, 0.012f, 0.30f, {238, 240, 244, 255});
        DrawCube({6.58f, 1.465f, 4.064f}, 0.05f, 0.018f, 0.012f, workshopBooted(findDevice("prn1")) ? NC_GREEN : Shade(NC_DIM,.4f));
    }
    DrawCube({6.3f, 1.19f, 4.075f}, 0.56f, 0.03f, 0.03f, {150, 156, 168, 255});
}

void drawRoom() {
    const Camera3D decorCamera=playerCamera();
    RoomDecor::drawOutside(-1.f,decorCamera);
    RoomDecor::drawOutside( 1.f,decorCamera);
    // Factory-finished neutral tiles and a woven runner, each batched in one
    // textured mesh; visually ground machines without a dark checkerboard.
    if(!drawAsset3D("lab_floor",{0,-.024f,0},{24.0f,.048f,12.0f}))
        DrawCube({0,-.024f,0},24,.048f,12,{112,126,126,255});
    if(!drawAsset3D("runner",{0,.008f,.9f},{3.86f,.015f,2.38f}))
        DrawCube({0,.008f,.9f},3.86f,.015f,2.38f,{81,105,101,255});

    // стены, потолок
    const Color wallCol = {170, 186, 183, 255};
    drawBoxShaded({0, 1.7f, -6.1f}, {24.6f, 3.4f, 0.2f}, wallCol);
    drawBoxShaded({0, 1.7f,  6.1f}, {24.6f, 3.4f, 0.2f}, wallCol);
    drawSideWall(-1.f,wallCol);
    drawSideWall( 1.f,wallCol);
    drawBoxShaded({0, 3.3f, 0}, {24.6f, 0.2f, 12.6f}, {176, 187, 178, 255});

    // плинтусы
    const Color trim = {74, 87, 87, 255};
    DrawCube({0, 0.07f, -5.955f}, 23.88f, 0.14f, 0.03f, trim);
    DrawCube({0, 0.07f,  5.955f}, 23.88f, 0.14f, 0.03f, trim);
    DrawCube({-11.955f, 0.07f, 0}, 0.03f, 0.14f, 11.94f, trim);
    DrawCube({ 11.955f, 0.07f, 0}, 0.03f, 0.14f, 11.94f, trim);

    // нижняя панель стен (свой "ремонт" в офисе) + молдинг
    const Color wains = {103, 128, 125, 255};
    const Color mould = {148, 166, 157, 255};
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
            if(!drawAsset3D("light",{lx,3.125f,lz},{2.6f,.11f,.72f})) {
                DrawCube({lx,3.135f,lz},2.6f,.05f,.72f,{44,50,62,255});
                DrawCube({lx,3.105f,lz},2.48f,.03f,.60f,{255,246,220,255});
            }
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
    drawAsset3D("heater",{-11.84f,.47f,1.6f},{2.35f,.70f,.20f},-90.f);
    drawAsset3D("heater",{ 11.84f,.47f,1.6f},{2.35f,.70f,.20f},90.f);

    // дверь на передней стене
    if(!drawAsset3D("door",{-4.8f,1.15f,5.935f},{1.16f,2.30f,.11f},0.f)) {
        const Color doorCol = {92, 62, 40, 255};
        drawBoxShaded({-4.8f, 1.06f, 5.97f}, {0.98f, 2.12f, 0.05f}, doorCol);
        DrawCube({-4.8f, 1.62f, 5.94f}, 0.62f, 0.72f, 0.012f, {74, 50, 33, 255});
        DrawCube({-4.8f, 0.66f, 5.94f}, 0.62f, 0.72f, 0.012f, {74, 50, 33, 255});
        DrawCube({-5.335f, 1.12f, 5.965f}, 0.09f, 2.3f, 0.09f, {54, 62, 78, 255});
        DrawCube({-4.265f, 1.12f, 5.965f}, 0.09f, 2.3f, 0.09f, {54, 62, 78, 255});
        DrawCube({-4.8f, 2.28f, 5.965f}, 1.16f, 0.09f, 0.09f, {54, 62, 78, 255});
        DrawSphere({-4.42f, 1.05f, 5.92f}, 0.035f, {214, 176, 90, 255});

    }

    // Original patterned woven rug hung on the front wall, clear of the door and whiteboard.
    RoomDecor::drawRug(decorCamera);

    // белая доска со стикерами
    if(!drawAsset3D("whiteboard",{1.2f,1.75f,5.94f},{3.3f,1.5f,.07f},0.f)) {
        DrawCube({1.2f,1.75f,5.955f},3.3f,1.5f,.04f,{118,128,146,255});
        DrawCube({1.2f,1.75f,5.94f},3.15f,1.35f,.05f,{234,239,245,255});
    }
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
    DrawCube({0, 0.8475f, -5.975f}, 0.09f, 1.225f, 0.04f, {48, 56, 70, 255});

    // растение в углу
    if(!drawAsset3D("plant",{7.2f,.68f,-5.2f},{.80f,1.36f,.80f})) {
        DrawCylinder({7.2f, 0.0f, -5.2f}, 0.22f, 0.16f, 0.42f, 12, {124, 78, 54, 255});
        DrawCylinder({7.2f, 0.42f, -5.2f}, 0.2f, 0.2f, 0.02f, 12, {46, 32, 24, 255});
        DrawCylinder({7.2f, 0.44f, -5.2f}, 0.025f, 0.03f, 0.4f, 8, {70, 50, 34, 255});
        const Color leafA = {46, 118, 72, 255}, leafB = {62, 142, 86, 255};
        DrawSphere({7.2f, 0.82f, -5.2f}, 0.28f, leafA);
        DrawSphere({6.98f, 1.02f, -5.12f}, 0.20f, leafB);
        DrawSphere({7.40f, 1.05f, -5.28f}, 0.22f, leafA);
        DrawSphere({7.22f, 1.22f, -5.2f}, 0.17f, leafB);
    }
}

void drawPorts3D(float time,int hover,int pending) {
    const float pulse=.5f+.5f*sinf(time*6.f);
    for(int i=0;i<(int)gPorts.size();i++) {
        const Port& p=gPorts[i];
        if(p.parent>=0||pcCarryIsHeld(p.dev)||serverMoveIsHeld(p.dev))continue;
        const bool zf=std::abs(p.normal.z)>std::abs(p.normal.x);
        const Vector3 base=vadd(p.pos,vmul(p.normal,.003f));
        // Small matte metal RJ45 recess at the authoritative physical jack, not a floating block.
        DrawCube(base,zf?.037f:.008f,.028f,zf?.008f:.037f,{72,80,87,255});
        Vector3 recess=vadd(base,vmul(p.normal,.004f));
        DrawCube(recess,zf?.029f:.004f,.020f,zf?.004f:.029f,{8,12,16,255});
        const bool up=portHasCable(i);
        const bool traffic=up&&i<(int)gPortTrafficUntil.size()&&gTime<gPortTrafficUntil[i];
        const Color ledc=traffic&&fmodf((float)gTime*9.f+i*.37f,1.f)<.5f?NC_WHITE:
            up?Color{111,220,150,255}:p.link>=0?Color{180,75,68,255}:Color{45,54,62,255};
        const Vector3 led=vadd(recess,{0,.020f,0});
        DrawCube(led,zf?.008f:.004f,.005f,zf?.004f:.008f,ledc);
        // Optimized cable renderer supplies the actual connected plug; legacy gets a simple plug.
        if(gRenderLegacyGeometry&&p.link>=0) {
            DrawCube(vadd(p.pos,vmul(p.normal,.016f)),zf?.040f:.026f,.030f,zf?.026f:.040f,{198,204,214,255});
            DrawCube(vadd(p.pos,vmul(p.normal,.030f)),zf?.046f:.016f,.034f,zf?.016f:.046f,p.linkColor);
        }
        if(i==hover||i==pending) {
            const float s=.006f*pulse;
            const Color accent=i==pending?NC_AMBER:NC_CYAN;
            DrawCubeWires(vadd(recess,vmul(p.normal,.005f)),zf?.044f+s:.016f,.034f+s,zf?.016f:.044f+s,accent);
        }
    }
}
void drawCables3D() {
    for(int i=0;i<(int)gPorts.size();i++) {
        const Port& a=gPorts[i];const int j=a.link;
        if(j<=i||j>=(int)gPorts.size()||pcCarryIsHeld(a.dev)||pcCarryIsHeld(gPorts[j].dev)||serverMoveIsHeld(a.dev)||serverMoveIsHeld(gPorts[j].dev))continue;
        const Port& b=gPorts[j];
        if(gRenderLegacyGeometry) drawCable(vadd(a.pos,vmul(a.normal,.036f)),vadd(b.pos,vmul(b.normal,.036f)),a.linkColor);
        else drawFlexCable(a.pos,a.normal,b.pos,b.normal,FlexCableKind::Ethernet,a.linkColor);
    }
}
}  // namespace

// ═══════════════════════════ СБОРКА СЦЕНЫ ═══════════════════════════
void buildScene() {
    resetPlugVisibility();
    pcCarryReset();serverMoveReset();
    resetTopology();
    gColliders.clear();
    gToasts.clear();
    gPending = -1; gHover = -1; gHoverDev = -1; gNextColor = 0;

    // --- устройства и их порты ---
    // У настольных PC ровно один Ethernet-порт (eth0) прямо на передней панели системника.
    addDevice("pc1", "PC-1", "pc", {-4.78f, 1.62f, -3.85f}, {86, 200, 255, 255});
    addPort("pc1", "eth0", vadd({-3.42f,1.05f,-3.55f},PcTowerEthernetOffset), {0, 0, 1});

    addDevice("pc2", "PC-2", "pc", {4.78f, 1.62f, -3.85f}, {96, 232, 142, 255});
    addPort("pc2", "eth0", vadd({3.42f,1.05f,-3.55f},PcTowerEthernetOffset), {0, 0, 1});

    addDevice("sw1", "SW-1", "switch", {0.0f, 1.88f, -5.80f}, {70, 190, 255, 255});
    for (int i = 0; i < 8; i++) {
        addPort("sw1",fmt("p%d",i+1).c_str(),vadd(StaticSwitchCenter,worldEthernetOffset(false,i,StaticSwitchSize)),{0,0,1});
    }

    addDevice("r1", "R-1", "router", {6.1f, 2.35f, -5.82f}, {181, 140, 255, 255});
    const char* rnames[4] = {"wan", "lan1", "lan2", "lan3"};
    for (int i = 0; i < 4; i++) {
        addPort("r1",rnames[i],vadd(StaticRouterCenter,worldEthernetOffset(true,i,StaticRouterSize)),{0,0,1});
    }

    addDevice("srv1", "SRV-1", "server", {-6.95f, 2.44f, -1.2f}, {255, 194, 71, 255});
    addPort("srv1", "eth0", {-6.997f,1.76f,-1.38f}, {1, 0, 0});
    addPort("srv1", "eth1", {-6.997f,1.76f,-1.02f}, {1, 0, 0});

    addDevice("prn1", "PRN-1", "printer", {6.3f, 1.84f, 4.3f}, {255, 107, 181, 255});
    addPort("prn1", "eth0", {6.50f,1.27f,4.535f}, {0, 0, 1});

    addDevice("isp1", "ISP", "isp", {7.0f, 2.10f, -5.82f}, {120, 214, 170, 255});
    addPort("isp1","eth0",vadd(StaticIspCenter,worldEthernetOffset(true,0,StaticIspSize)),{0,0,1});

    // якоря корпусов (по ним тоже ловится устройство под прицелом)
    gDevs[findDevice("pc1")].body  = {-3.42f, 1.05f, -3.55f};
    gDevs[findDevice("pc2")].body  = { 3.42f, 1.05f, -3.55f};
    gDevs[findDevice("sw1")].body  = StaticSwitchCenter;
    gDevs[findDevice("r1")].body   = StaticRouterCenter;
    gDevs[findDevice("srv1")].body = ServerOriginalCenter;
    gDevs[findDevice("srv1")].labelPos = {-6.98f,1.900f,-1.20f};
    gDevs[findDevice("prn1")].body = { 6.30f, 1.345f, 4.3f};
    gDevs[findDevice("isp1")].body = StaticIspCenter;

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
    pcCarryDrawWorld();serverMoveDrawWorld();
    drawPorts3D(time, hover, pending);
    drawCables3D();
    // Portable diagnostic laptop is taken out in first person using L.
    if(uiLaptopOpen()) {
        auto cam=playerCamera();auto f=playerForward();Vector3 pos={cam.position.x+f.x*.48f,cam.position.y-.29f+f.y*.27f,cam.position.z+f.z*.48f};
        drawAsset3D("laptop",pos,{.39f,.23f,.27f},180.f-gPlayer.yaw*RAD2DEG);
    }
}

namespace {
void staticWallShelfGeometry(Vector3 p,Vector3 size,std::vector<CableSupport>* supports,std::vector<CableObstacle>* obstacles) {
    const float top=p.y-size.y*.5f,w=size.x+.10f,front=p.z+size.z*.5f+.045f;
    const AABB2 b{p.x-w*.5f,-5.985f,p.x+w*.5f,front};
    if(supports)supports->push_back({b,top});
    if(obstacles){
        obstacles->push_back({b,top-.04f,top});
        // Solid gear chassis only, not the free air below the shelf.
        obstacles->push_back({localBounds(p,{},size),p.y-size.y*.5f,p.y+size.y*.5f});
    }
}
}
void worldCableSupports(std::vector<CableSupport>& out) {
    out.clear();
    out.push_back({{-ROOM_HX,-ROOM_HZ,ROOM_HX,ROOM_HZ},0.f});
    // Exact top of the visual woven runner and the service ESD mat. These
    // are raised layers above their supports, not separate suspended desks.
    out.push_back({{-1.93f,-.29f,1.93f,2.09f},.0155f,true});
    out.push_back({{PcServiceDesk.x-.12f,PcServiceDesk.z-.46f,
                    PcServiceDesk.x+1.08f,PcServiceDesk.z+.46f},PcServiceDesk.y+.013f,true});
    worldDeskCableGeometry({-4.3f,0,-3.7f},2.7f,1.18f,.79f,0,&out,nullptr);
    worldDeskCableGeometry({ 4.3f,0,-3.7f},2.7f,1.18f,.79f,0,&out,nullptr);
    worldDeskCableGeometry(PcServiceDesk,2.45f,1.10f,PcServiceDesk.y,0,&out,nullptr);
    out.push_back({{5.82f,3.92f,6.88f,4.68f},1.145f}); // printer cabinet top
    worldRackCableGeometry({-7.42f,0,-1.2f},1.10f,.78f,1,&out,nullptr);
    out.push_back({{-7.79f,-1.70f,-7.03f,-.70f},1.430f});
    for(int i=0;i<5;i++)out.push_back({{-7.75f,-1.67f,-7.05f,-.73f},.29f+i*.245f+.085f});
    serverMoveCableGeometry(&out,nullptr);
    staticWallShelfGeometry(StaticSwitchCenter,StaticSwitchSize,&out,nullptr);
    staticWallShelfGeometry(StaticRouterCenter,StaticRouterSize,&out,nullptr);
    staticWallShelfGeometry(StaticIspCenter,StaticIspSize,&out,nullptr);
    workshopCableSupports(out);
}
void worldCableObstacles(std::vector<CableObstacle>& out) {
    out.clear();
    worldDeskCableGeometry({-4.3f,0,-3.7f},2.7f,1.18f,.79f,0,nullptr,&out);
    worldDeskCableGeometry({ 4.3f,0,-3.7f},2.7f,1.18f,.79f,0,nullptr,&out);
    worldDeskCableGeometry(PcServiceDesk,2.45f,1.10f,PcServiceDesk.y,0,nullptr,&out);
    worldRackCableGeometry({-7.42f,0,-1.2f},1.10f,.78f,1,nullptr,&out);
    out.push_back({{-7.79f,-1.70f,-7.03f,-.70f},1.390f,1.430f});
    for(int i=0;i<5;i++)out.push_back({{-7.75f,-1.67f,-7.05f,-.73f},.29f+i*.245f-.085f,.29f+i*.245f+.085f});
    serverMoveCableGeometry(nullptr,&out);
    out.push_back({{5.85f,3.95f,6.85f,4.65f},0.f,1.09f});
    out.push_back({{5.82f,3.92f,6.88f,4.68f},1.095f,1.145f});
    out.push_back({{5.98f,4.07f,6.62f,4.53f},1.145f,1.545f});
    for(float x:{-4.3f,4.3f}) {
        out.push_back({{x-.32f,-2.90f,x+.32f,-2.20f},0.f,.11f});
        out.push_back({{x-.32f,-2.90f,x+.32f,-2.20f},.44f,1.15f});
    }
    out.push_back({{6.92f,-5.48f,7.48f,-4.92f},0.f,.35f});
    staticWallShelfGeometry(StaticSwitchCenter,StaticSwitchSize,nullptr,&out);
    staticWallShelfGeometry(StaticRouterCenter,StaticRouterSize,nullptr,&out);
    staticWallShelfGeometry(StaticIspCenter,StaticIspSize,nullptr,&out);
    // Real case body follows carry/docking state, independent of old furniture seed records.
    for(int d=0;d<(int)gDevs.size();++d) if(gDevs[d].kind=="pc"&&!pcCarryIsHeld(d)) {
        const Vector3 p=gDevs[d].body;
        out.push_back({localBounds(p,{}, {.27f,.52f,.49f},pcCarryRotation(d)),p.y-.26f,p.y+.26f});
    }
    workshopCableObstacles(out);
}
int worldCableGeometryTests() {
    int errors=0;auto check=[&](bool ok,const char* msg){std::printf("%s support: %s\n",ok?"PASS":"FAIL",msg);if(!ok)++errors;};
    buildScene(); std::vector<CableSupport> surfaces; std::vector<CableObstacle> obstacles;
    worldCableSupports(surfaces); worldCableObstacles(obstacles);
    auto on=[&](float x,float z,float y){return std::any_of(surfaces.begin(),surfaces.end(),[&](const CableSupport& v){return std::abs(v.topY-y)<.002f && x>=v.bounds.x0 && x<=v.bounds.x1 && z>=v.bounds.z0 && z<=v.bounds.z1;});};
    check(on(-4.3f,-3.7f,.79f)&&on(4.3f,-3.7f,.79f)&&on(0,-4.25f,PcServiceDesk.y),"desk and bench surfaces use rendered tabletop heights");
    check(on(StaticSwitchCenter.x,StaticSwitchCenter.z,StaticSwitchCenter.y-StaticSwitchSize.y*.5f),"wall switch shelf physically supports housing");
    check(on(0,0,0)&&on(6.35f,4.3f,1.145f),"floor and printer stand present");
    bool caseCovered=false;Vector3 pcBody=gDevs[findDevice("pc1")].body;
    for(const auto& b:obstacles)if(pcBody.x>=b.bounds.x0&&pcBody.x<=b.bounds.x1&&pcBody.z>=b.bounds.z0&&pcBody.z<=b.bounds.z1&&std::abs(b.topY-pcBody.y-.26f)<.002f)caseCovered=true;
    check(caseCovered,"solid case obstacle uses current physical position");
    const int sw=findPort("sw1","p1"),r=findPort("r1","wan"),isp=findPort("isp1","eth0"),srv=findPort("srv1","eth0");
    check(sw>=0&&r>=0&&isp>=0&&vlen(vsub(gPorts[sw].pos,vadd(StaticSwitchCenter,worldEthernetOffset(false,0,StaticSwitchSize))))<.001f&&vlen(vsub(gPorts[r].pos,vadd(StaticRouterCenter,worldEthernetOffset(true,0,StaticRouterSize))))<.001f,"gear jacks follow measured model face");
    check(srv>=0&&std::abs(gPorts[srv].pos.y-1.76f)<.001f&&on(-7.10f,-1.38f,1.715f),"rack Ethernet jacks mount on patch panel above real shelf");
    check(workshopRead("workshop_object 15 -10 -3.6 1 -1")&&workshopRead("workshop_object 16 -10 -3.6 1 0"),"rotated rack and switch loaded");
    worldCableSupports(surfaces); const int placed=(int)gDevs.size()-1;
    if(placed>=0&&gDevs[placed].kind=="switch") {
        const Vector3 p=gDevs[placed].body;const int pi=findDevPortByName(placed,"p1");
        check(on(p.x,p.z,1.315f)&&pi>=0&&vlen(vsub(gPorts[pi].pos,vadd(p,quarter(worldEthernetOffset(false,0,{1,.17f,.27f}),1))))<.001f,"rotated dynamic equipment has actual shelf and face-locked jacks");
    } else check(false,"rotated dynamic equipment exists");
    buildScene();return errors;
}
