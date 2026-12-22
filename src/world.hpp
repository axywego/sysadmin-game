// world.hpp — офис: сборка сцены (устройства, порты, кабели, коллизии) и 3D-отрисовка.
#pragma once

#include "core.hpp"
#include "network.hpp"

void buildScene();                               // сбросить топологию и собрать офис заново
void resolveCollisions(float& x, float& z);      // упереть игрока в стены и мебель
void drawWorld(float time, int hover, int pending);  // вся 3D-сцена

void worldDrawCable(Vector3 a, Vector3 b, Color color);
