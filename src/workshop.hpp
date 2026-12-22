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

bool workshopPlacementActive();
void workshopPlacementUpdate();
void workshopPlacementHud();

enum class MonitorState { Off, NoSignal, Bios, Desktop };
int workshopMonitorCount();
int workshopMonitorPc(int monitor);
int workshopMonitorForPc(int dev); // -1 missing, -2 service monitor
MonitorState workshopMonitorState(int monitor);
std::vector<std::string> workshopPcStatus(int dev);
bool workshopStoreSku(int item);
std::vector<std::pair<AABB2,float>> workshopPhysicalSurfaces();
bool workshopPcAtBench(int dev);
bool workshopServicePart(int dev,int item);
bool workshopServiceCaseOpen(int dev);
bool workshopServiceSetCase(int dev,bool open);
bool workshopServiceCanWork(int dev);
bool workshopServiceRemovePart(int dev,int item);
bool workshopServiceInstallPart(int dev,int item);
bool workshopServiceCableEnd(int dev,int item,int end);
bool workshopServiceSetCableEnd(int dev,int item,int end,bool connected);
Vector3 workshopServiceBenchPos();

bool workshopDeployHeldCase();
