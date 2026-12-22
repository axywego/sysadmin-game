#pragma once
#include "core.hpp"

// Virtual cable endpoints: device IDs are indices into gDevs, outlet and
// monitor IDs into workshop's stable local collections. No host I/O.
enum class CableJackKind {
    None, Outlet, DeviceAC, MonitorAC, PCVideo, MonitorVideo, DevicePower, MonitorPower, MonitorScreen
};
struct CableJack {
    CableJackKind kind = CableJackKind::None;
    int id = -1;
    Vector3 pos{}, normal{};
    std::string label;
    CableJackKind linkedKind = CableJackKind::None;
    int linkedId = -1;
    bool powered = false;
};

// Workshop owns authoritative socket positions, occupancy and power state.
// These adapters return an immutable snapshot for picking/rendering and
// perform the same validated actions as the workshop's equipment controls.
void workshopCableJacks(std::vector<CableJack>& out);
// Actual rendered host transform for a device/monitor socket; outlets have dedicated backing housings.
bool workshopConnectorHost(const CableJack& jack,const char*& asset,Vector3& center,Vector3& size,float& yaw);
bool workshopCableConnect(CableJackKind a, int ai, CableJackKind b, int bi);
bool workshopCableDisconnect(CableJackKind kind, int id);
bool workshopCablePower(CableJackKind kind, int id);
bool workshopCableOpenDisplay(int monitorId);

void cablingReset();
bool cablingHasPending();
bool cablingTargetIs(CableJackKind kind, int id); // current world-ray target
// True when the cable context consumed the use/cut/cancel input. Call after
// Ethernet hover calculation; it coordinates both interaction contexts.
bool cablingUpdate(const Camera3D& cam, Vector3 forward, int ethernetHover, int ethernetPending);
void cablingDrawWorld();
void cablingDrawHud();
int cablingTests();
