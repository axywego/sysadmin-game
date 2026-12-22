// app.hpp — общее состояние взаимодействия (прицел, выбранный порт, тосты) и его обновление.
#pragma once

#include "core.hpp"
#include "network.hpp"

inline int gHover = -1;       // порт под прицелом
inline int gHoverDev = -1;    // устройство под прицелом (для F / консоли ноутбука)
inline int gPending = -1;     // выбранный первый порт
inline bool gQuit = false;    // запрошен выход из игры
inline std::vector<Toast> gToasts;

void addToast(const std::string& text, Color color);
void updateInteraction();     // клавиши мира: порты, F, ноутбук, справка

void gameInputTick(float dt);
