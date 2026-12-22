// player.hpp — игрок от первого лица: поза, камера, движение, прицеливание.
#pragma once

#include "core.hpp"
#include "network.hpp"

struct Player {
    Vector3 feet{0.0f, 0.0f, 3.9f};
    float yaw = 0.0f, pitch = 0.0f;
    float bobT = 0.0f, bobAmp = 0.0f;
    double lookResumeAt = 0.0;   // до этого времени поворот мышью игнорируется
};
inline Player gPlayer;

void     playerUpdate(float dt, bool allowLook, bool allowMove);   // мышь + WASD + коллизии
Camera3D playerCamera();
Vector3  playerForward();
void     playerSetPose(float x, float z, float lx, float ly, float lz);
void     playerSuppressLook(double seconds);                 // пауза мыши после прокрутки курсора

int pickHover(const Camera3D& cam, Vector3 fwd);              // порт под прицелом
int pickHoverDevice(const Camera3D& cam, Vector3 fwd, int hoverPort);  // устройство под прицелом
