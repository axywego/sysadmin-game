#pragma once
#include <raylib.h>
#include <functional>
#include <string>
// Original Y-up file models, centered on their measured bounds, with independent
// dimensions in metres. Only a missing/corrupt asset returns false (primitive fallback).
bool drawAsset3D(const char* key,Vector3 center,Vector3 size,float yawDeg=0.f,Color tint=WHITE);
struct AssetPreloadProgress {
    int completed=0,total=0,loaded=0,failed=0;
    std::string item;
    bool cancelled=false;
};
// GPU uploads must happen on the window thread; callback pumps real input and
// may return false to stop between asset loads. Missing art uses normal fallback.
AssetPreloadProgress preloadAssets3D(const std::function<bool(const AssetPreloadProgress&)>& callback);
void unloadAssets3D();
void artContactShadow(Vector3 center,float radiusX,float radiusZ,float opacity=0.16f);
int runArtAcceptance(const char* galleryPath);

// QA probe: casts against actual triangles and the exact centered DrawModelEx transform.
// No magnet/axis-aligned proxy is used. Returns -1 if no surface hit.
float asset3DSurfaceRay(const char* key,Vector3 center,Vector3 size,float yawDeg,Ray ray);
