// ui.hpp — интерфейс: шрифты, HUD, справка, окно устройства (обзор / приложения / терминал)
// и носимый ноутбук с консолью администратора.
#pragma once

#include "core.hpp"
#include "network.hpp"

// ── шрифты и отрисовка кадра ──
void uiLoadFonts();
void drawHud(const Camera3D& cam, Vector3 fwd);

// ── справка ──
bool uiHelpOpen();
void uiSetHelp(bool open);
void uiCloseHelp();
void uiToggleHelp();

// ── окно устройства (F) ──
bool uiPanelOpen();
int  uiPanelDev();
void uiOpenPanel(int dev);
void uiOpenMonitor(int monitor); // physical monitor ID; -2 = service bench monitor
int  uiPanelMonitor();
bool uiPanelDesktopReady();
void uiClosePanel();
void uiPanelSetTab(int tab);            // 0 Обзор · 1 Приложения · 2 Терминал
void uiPanelExecute(const std::string& cmd);
void uiUpdatePanel();

// ── ноутбук (L / ` / C на устройстве) ──
bool uiLaptopOpen();
bool uiLaptopConnected();
int  uiLaptopDev();
void uiOpenLaptop();
void uiCloseLaptop();
void uiToggleLaptop();
void uiLaptopExecute(const std::string& cmd);   // для ввода, скриптов и тестов
std::string uiLaptopLogText();                  // весь лог ноутбука текстом (для --selftest)
void uiUpdateLaptop();

bool uiRouterWebAvailable(int dev);
int uiLogicTests();

int worldLabelTests();
