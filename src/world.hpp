// world.hpp — офис: сборка сцены (устройства, порты, кабели, коллизии) и 3D-отрисовка.
#pragma once

#include "core.hpp"
#include "network.hpp"

void buildScene();                               // сбросить топологию и собрать офис заново
void resolveCollisions(float& x, float& z);      // упереть игрока в стены и мебель
void drawWorld(float time, int hover, int pending);  // вся 3D-сцена

// Static room bounds, fixed furniture and wall-service clearances.
bool worldPlacementFree(float x0, float z0, float x1, float z1);

void worldDrawCable(Vector3 a, Vector3 b, Color color);

void worldDrawDesk(Vector3 floorCenter, float width, float depth, float topY, float yaw);
void worldDrawMonitor(Vector3 panel, float width, float topY, float yaw, bool powered, bool booted, Color light, Color foreground = NC_CYAN);

// Geometry shared by mesh placement, physical jack anchors and supported cable routing.
inline constexpr float RackDeviceDepthCenter = .22f;
inline constexpr Vector3 StaticSwitchCenter{0.f,1.45f,-5.86f}, StaticSwitchSize{1.f,.17f,.26f};
inline constexpr Vector3 StaticRouterCenter{6.1f,1.48f,-5.86f}, StaticRouterSize{.74f,.15f,.26f};
inline constexpr Vector3 StaticIspCenter{7.f,1.62f,-5.86f}, StaticIspSize{.34f,.22f,.22f};
Vector3 worldEthernetOffset(bool router,int portIndex,Vector3 size);
struct CableSupport;
struct CableObstacle;
void worldDeskCableGeometry(Vector3 floorCenter,float width,float depth,float topY,int rotation,
                            std::vector<CableSupport>* supports,std::vector<CableObstacle>* obstacles);
void worldRackCableGeometry(Vector3 floorCenter,float width,float depth,int rotation,
                            std::vector<CableSupport>* supports,std::vector<CableObstacle>* obstacles);
void worldMonitorCableGeometry(Vector3 panel,float width,float topY,int rotation,std::vector<CableObstacle>& obstacles);
void workshopCableSupports(std::vector<CableSupport>& out);
void workshopCableObstacles(std::vector<CableObstacle>& out);
int worldCableGeometryTests();
