#pragma once
#include "core.hpp"
#include "flex_cable.hpp"
#include <iosfwd>

// The functional SRV-1 chassis carries its integral upper Ethernet I/O strip.
inline constexpr int ServerOriginalRack = -20;
inline constexpr Vector3 ServerOriginalCenter{-7.40f, 1.515f, -1.20f};
inline constexpr Vector3 ServerAssetSize{.94f, .17f, .70f};
struct ServerSupport {
    int id = -1;
    AABB2 bounds{};
    Vector3 center{};
    float topY = .815f;
    int rotation = 0;
    bool rack = false;
};
// Workshop-owned authoritative hardware and furniture adapters.
bool workshopServerCarryAllowed(int dev, std::string &reason);
std::vector<ServerSupport> workshopServerSupports();
bool workshopServerDockFree(int support, AABB2 footprint, std::string &reason);
void serverMoveReset();
bool serverMoveActive();
bool serverMoveIsHeld(int dev);
bool serverMoveIsOriginal();
int serverMoveDev();
int serverMoveDock();
int serverMoveRotation();
Vector3 serverMoveCenter();
bool serverMoveOccupied(AABB2 rectangle);
bool serverMoveBegin(std::string *reason = nullptr);
bool serverMovePlace(int support, Vector3 position, int rotation, std::string *reason = nullptr);
bool serverMoveHandleG();
void serverMoveUpdate();
void serverMoveDrawWorld();
void serverMoveDrawHud();
void serverMoveWrite(std::ostream &out);
bool serverMoveRead(const std::string &line);
int serverMoveTests();

void serverMoveCableGeometry(std::vector<CableSupport> *supports, std::vector<CableObstacle> *obstacles);
