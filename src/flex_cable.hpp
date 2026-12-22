#pragma once
#include "core.hpp"
enum class FlexCableKind { AC, HDMI, Ethernet, Internal };

// Axis-aligned world rectangles (quarter-turn rotations are already applied)
// provided by the actual scene geometry, not an imaginary sag plane.
struct CableSupport { AABB2 bounds; float topY; bool overlay=false; }; // thin raised mats/runner are overlay surfaces
struct CableObstacle { AABB2 bounds; float bottomY,topY; };
void worldCableSupports(std::vector<CableSupport>& out);
void worldCableObstacles(std::vector<CableObstacle>& out);

// Pure explicit scene geometry for acceptance tests / route inspection.
std::vector<Vector3> planFlexCablePath(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,
                                      FlexCableKind kind,const std::vector<CableSupport>& supports,
                                      const std::vector<CableObstacle>& obstacles,
                                      float supportY=0.f,bool plugs=true);
std::vector<Vector3> buildFlexCablePath(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,
                                       FlexCableKind kind,float supportY=0.f,bool plugs=true);
void drawFlexCable(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,FlexCableKind kind,Color color,
                   float supportY=0.f,bool plugs=true);
float flexCableRadius(FlexCableKind kind);
void drawFlexCableWaypoints(const std::vector<Vector3>& path, FlexCableKind kind, Color color, float supportY=0.f);
int flexCableTests();
