#pragma once
#include "core.hpp"
#include <iosfwd>

// IDs of built-in desks and service table. Dynamic desk IDs are workshop furniture indices.
inline constexpr int PcDeskLeft = -10, PcDeskRight = -11, PcDeskService = -12;
inline constexpr Vector3 PcServiceDesk{0.0f, .81f, -4.25f};
inline constexpr Vector3 PcServiceMonitor{-.65f, 1.28f, -4.46f};
inline constexpr Vector3 PcServiceOutletA{.65f,.14f,-4.76f}, PcServiceOutletB{-.65f,.14f,-4.76f};
struct CarryDesk {
    int support = -1;
    AABB2 bounds{};
    float topY = .815f;
    int rotation = 0;
};

// Workshop adapters (implemented alongside machine state; no new device is created on move).
bool workshopPcCarryAllowed(int dev, std::string& reason); // unplug AC, video, power off, etc.
std::vector<CarryDesk> workshopPcCarryDesks(); // dynamic desks only
bool workshopPcCarryDockFree(int dev, int support, Vector3 body, int rotation, std::string& reason); // monitors & desktop accessories
void workshopPcDrawTower(int dev, Vector3 position, int rotation);

void pcCarryReset();
bool pcCarryActive();
bool pcCarryIsHeld(int dev);
bool pcCarryManaged(int dev); // hide legacy/dynamic duplicate tower; this module draws its new body
void pcCarryMarkSeedDetached(int dev); // materialize dynamic seed without blocking other restored objects
bool pcCarryOccupied(AABB2 rectangle, int exceptDev = -1); // active physical PC footprints
int pcCarryDock(int dev); // last successful support if managed, -1 if untouched/held
int pcCarryBenchDev();
int pcCarryRotation(int dev);
bool pcCarryAcceptNewCase(int dev); // newly registered empty case enters held state; no original dock
bool pcCarryBegin(int dev, std::string* reason = nullptr); // same validated gameplay transition, usable by tests
bool pcCarryPlace(int support, Vector3 body, int rotation, std::string* reason = nullptr);
bool pcCarryHandleG(); // true when G consumed; invoke after parcel pickup takes precedence
void pcCarryUpdate(); // call while held (preview + R)
void pcCarryDrawWorld();
void pcCarryDrawHud();
void pcCarryWrite(std::ostream& out);
bool pcCarryRead(const std::string& line);
int pcCarryTests();
