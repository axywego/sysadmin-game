#pragma once
#include "core.hpp"

enum class GameAction { Forward, Back, Left, Right, Sprint, Use, Cut, Cancel, Device, Laptop, Terminal, Count };
int settingsKey(GameAction a);
std::string settingsKeyName(GameAction a);
float settingsSensitivity();
float settingsFov();
int settingsTargetFps();
bool settingsVsync();
bool settingsServiceInvertX();
bool settingsServiceInvertY();
void settingsLoad();
void settingsApply();
void settingsOpen();
void settingsOpenKnowledge();
void settingsOpenView(const std::string &view);
void settingsUpdate();
bool settingsIsOpen();
void settingsDraw();
int settingsTests();
