#pragma once
#include "core.hpp"

bool serviceOpen(int pc);
bool serviceActive();
Camera3D serviceCamera();
void serviceUpdate(float dt);
void serviceDrawWorld();
void serviceDrawHud();
void serviceReset();
int serviceTests();
// Physical socket targets, exposed so ray-based QA can aim the same geometry.
Vector3 servicePartTarget(int sku);
Vector3 serviceCableTarget(int sku, int end);
Vector3 serviceLooseCableTarget(int sku, int end);
Vector3 serviceLidTarget();

// Independent GPU-backed mount probes: same local coordinate system and actual draw dimensions.
struct ServiceMountProbe {
    const char *asset;
    Vector3 center, size, contact, normal;
    float yaw;
    int sku, end;
};
std::vector<ServiceMountProbe> serviceMountProbes();
