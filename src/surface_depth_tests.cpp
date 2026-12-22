#include "assets3d.hpp"
#include "flex_cable.hpp"
#include <raylib.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
namespace {
int countLead(const Camera3D& cam,bool shadow) {
    auto t=LoadRenderTexture(512,216);if(!t.id)return -1;
    BeginTextureMode(t);ClearBackground({28,31,34,255});BeginMode3D(cam);
    DrawCube({0,-.021f,0},2.4f,.042f,1.05f,{132,144,141,255});
    // Deliberately test the *old* 22 mm height; moving the real shadow closer
    // to the floor without disabling its depth write would hide this under a desk.
    if(shadow)artContactShadow({0,.022f,0},1.05f,.52f,.26f);
    DrawCylinderEx({-.72f,.0072f,0},{.72f,.0072f,0},.0065f,.0065f,10,{245,37,177,255});
    EndMode3D();EndTextureMode();Image im=LoadImageFromTexture(t.texture);Color* px=im.data?LoadImageColors(im):nullptr;
    int count=0;if(px){for(int i=0;i<im.width*im.height;i++)if(px[i].r>195&&px[i].g<85&&px[i].b>130)++count;UnloadImageColors(px);}
    if(im.data)UnloadImage(im);UnloadRenderTexture(t);return count;
}
// This runs the actual renderer over the two shipping OBJ surfaces. Project
// independently sampled path stations back onto screenshots, including the
// runner's centre. An offscreen, below-carpet or backface-culled tube fails.
bool wireAcrossRug(Camera3D cam,FlexCableKind kind){
    constexpr int w=1000,h=520;
    std::vector<CableSupport> top;worldCableSupports(top);
    const auto path=planFlexCablePath({-2.95f,.16f,.90f},{1,0,0},{2.95f,.16f,.90f},{-1,0,0},kind,top,{},0.f,false);
    auto t=LoadRenderTexture(w,h);if(!t.id||path.size()<3)return false;
    BeginTextureMode(t);ClearBackground({40,64,80,255});BeginMode3D(cam);
    drawAsset3D("lab_floor",{0,-.024f,0},{24.f,.048f,12.f});
    drawAsset3D("runner",{0,.008f,.9f},{3.86f,.015f,2.38f});
    artContactShadow({0,.023f,.91f},1.6f,.54f,.24f);
    drawFlexCableWaypoints(path,kind,{255,0,255,255});
    EndMode3D();EndTextureMode();Image im=LoadImageFromTexture(t.texture);ImageFlipVertical(&im);
    Color* pix=im.data?LoadImageColors(im):nullptr;
    int seen[2]={},stations[2]={};
    for(size_t i=1;i<path.size();++i){
        Vector3 seg=vsub(path[i],path[i-1]);int n=(int)std::floor(std::fabs(seg.x)/.055f);
        for(int j=0;j<n;j++){
            Vector3 p=vadd(path[i-1],vmul(seg,(j+.5f)/n));if(p.y>.04f||std::fabs(p.x)>2.70f)continue;
            int region=std::fabs(p.x)<1.73f?1:(std::fabs(p.x)>2.03f?0:-1);if(region<0)continue;
            auto at=GetWorldToScreenEx(p,cam,w,h);int x=(int)std::round(at.x),y=(int)std::round(at.y);
            if(x<3||x>w-4||y<3||y>h-4)continue;stations[region]++;
            bool ok=false;
            for(int dy=-1;dy<=1&&pix;dy++)for(int dx=-1;dx<=1;dx++){
                Color c=pix[(y+dy)*w+x+dx];
                ok|=(int)c.r>(int)c.g+18&&(int)c.b>(int)c.g+18;
            }
            seen[region]+=ok;
        }
    }
    if(pix)UnloadImageColors(pix);if(im.data)UnloadImage(im);UnloadRenderTexture(t);
    bool ok=stations[0]>=6&&stations[1]>=15&&seen[0]>=stations[0]*.91f&&seen[1]>=stations[1]*.91f;
    std::printf("%s GPU grounded route: tile=%d/%d runner=%d/%d\n",ok?"PASS":"FAIL",seen[0],stations[0],seen[1],stations[1]);
    return ok;
}
}
int runSurfaceDepthQA() {
    int errors=0;
    for(float side:{-.35f,.48f}) {
        Camera3D cam={{side,.55f,1.f},{0,0,0},{0,1,0},.84f,CAMERA_ORTHOGRAPHIC};
        const int base=countLead(cam,false),decals=countLead(cam,true);
        const bool ok=base>100 && std::abs(base-decals)<=std::max(3,base/100);
        std::printf("%s GPU depth mask: visible wire pixels plain=%d shadow=%d\n",ok?"PASS":"FAIL",base,decals);
        errors+=!ok;
    }
    for(Vector3 eye: {Vector3{.1f,1.58f,3.8f},Vector3{-1.2f,1.61f,5.9f},Vector3{.7f,1.64f,-3.0f}})
        if(!wireAcrossRug({eye,{0,.016f,.9f},{0,1,0},63.f,CAMERA_PERSPECTIVE},FlexCableKind::Ethernet))++errors;
    return errors;
}
