#pragma once
#include "core.hpp"

void workshopReset();
void workshopUpdate();
bool workshopIsOpen();
void workshopDrawOverlay();
void workshopDrawWorld();
bool workshopOnline(int dev);
bool workshopBooted(int dev);
bool workshopDisplayOnline(int monitor);
bool workshopPlacementFree(float x0, float z0, float x1, float z1);
void workshopResolveCollisions(float &x, float &z);
int workshopTests();

#include <iosfwd>
void workshopWrite(std::ostream &out);
bool workshopRead(const std::string &line);
bool workshopDisplayReady(int pc);

void workshopOpenView(const std::string &view);

Color workshopPowerLight(int dev);
Color workshopMonitorLight(int index);

bool workshopDisplayBooted(int index);
