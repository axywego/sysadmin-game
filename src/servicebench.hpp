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
Vector3 serviceLidTarget();
