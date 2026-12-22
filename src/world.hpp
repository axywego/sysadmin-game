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
