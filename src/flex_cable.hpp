#pragma once
#include "core.hpp"

enum class FlexCableKind { AC, HDMI, Ethernet, Internal };

// Contacts a/b are physical port positions, normals point away from the
// appliance into the accessible workspace. supportY is the floor/board top.
std::vector<Vector3> buildFlexCablePath(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,
                                       FlexCableKind kind,float supportY=0.f,bool plugs=true);
void drawFlexCable(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,FlexCableKind kind,Color color,
                   float supportY=0.f,bool plugs=true);
int flexCableTests();
