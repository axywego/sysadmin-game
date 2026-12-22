#pragma once
#include <raylib.h>
// Original Y-up file models, centered on their measured bounds, with independent
// dimensions in metres. Only a missing/corrupt asset returns false (primitive fallback).
bool drawAsset3D(const char* key,Vector3 center,Vector3 size,float yawDeg=0.f,Color tint=WHITE);
void unloadAssets3D();
void artContactShadow(Vector3 center,float radiusX,float radiusZ,float opacity=0.16f);
int runArtAcceptance(const char* galleryPath);
