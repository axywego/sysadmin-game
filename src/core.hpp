// core.hpp — базовые типы, математика, строки, цвета и константы.
// Ничего не знает про состояние игры: только raylib-типы и мелкие утилиты.
#pragma once

#include <raylib.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <string>
#include <vector>
#include <utility>
#include <algorithm>
#include <initializer_list>

// ─────────────────────────── константы мира ───────────────────────────
static const float ROOM_HX = 12.0f;   // половина ширины комнаты (X)
static const float ROOM_HZ = 6.0f;   // половина глубины комнаты (Z)
static const float ROOM_H  = 3.2f;
static const float EYE     = 1.68f;  // высота глаз
static const float PLR_R   = 0.32f;  // радиус игрока
static const float SENS    = 0.0009f; // 0.0022f
static const float REACH   = 4.8f;   // с какого расстояния можно дотянуться до порта/устройства

// ─────────────────────────── общие для всех модулей мелочи ───────────────────────────
inline double gTime = 0.0;        // время с начала кадра (GetTime)
inline bool   gShotMode = false;  // запуск ради скриншота: без курсора и авто-выход

struct NetLine { std::string text; Color color; };
struct Toast   { std::string text; double born = 0; Color color{}; };
struct AABB2   { float x0, z0, x1, z1; };

// ─────────────────────────── векторная математика ───────────────────────────
static inline Vector3 vadd(Vector3 a, Vector3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vector3 vsub(Vector3 a, Vector3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vector3 vmul(Vector3 a, float s)    { return {a.x * s, a.y * s, a.z * s}; }
static inline float   vdot(Vector3 a, Vector3 b)  { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float   vlen(Vector3 a)             { return sqrtf(vdot(a, a)); }
static inline float   clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

// ─────────────────────────── цвет ───────────────────────────
static inline Color Shade(Color c, float k) {
    auto f = [&](unsigned char v) { return (unsigned char)std::min(255.0f, v * k); };
    return {f(c.r), f(c.g), f(c.b), c.a};
}

// Палитра кабелей и цвета терминала
static const Color CABLE_PALETTE[7] = {
    {58, 209, 255, 255},   // cyan
    {255, 194, 71, 255},   // amber
    {94, 240, 138, 255},   // green
    {255, 107, 181, 255},  // pink
    {181, 140, 255, 255},  // purple
    {255, 138, 76, 255},   // orange
    {232, 238, 247, 255},  // white
};
static const Color NC_WHITE = {226, 236, 246, 255};
static const Color NC_DIM   = {132, 150, 172, 255};
static const Color NC_GREEN = {112, 240, 152, 255};
static const Color NC_AMBER = {255, 200, 90, 255};
static const Color NC_RED   = {255, 122, 112, 255};
static const Color NC_CYAN  = {110, 230, 255, 255};
static const Color NC_VIOL  = {186, 150, 255, 255};

// ─────────────────────────── строки ───────────────────────────
static inline std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return std::string(buf);
}

static inline std::string strTrim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

static inline std::string strLower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static inline std::vector<std::string> splitWs(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (isspace((unsigned char)c)) { if (!cur.empty()) { out.push_back(cur); cur.clear(); } }
        else cur.push_back(c);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

static inline std::string padRight(std::string s, size_t w) {
    while (s.size() < w) s.push_back(' ');
    return s;
}
