#include "assets3d.hpp"
#include <raymath.h>
#include <rlgl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <map>
#include <vector>

namespace {
namespace fs=std::filesystem;
struct Art { Model model{}; Vector3 center{}, extent{}; int triangles=0; bool ready=false; };
std::map<std::string,Art,std::less<>> catalog;
constexpr const char* requiredAssets[]={
        "bench_lid_flat", "bench_lid_upright", "bench_open", "box", "cable_coil", "chair", "cooler",
        "cpu", "desk", "door", "heater", "keyboard", "lab_floor", "laptop",
        "light", "monitor", "motherboard", "mouse", "nic", "pc_case", "pc_lid",
        "pc_open", "plant", "plug", "plug_ac", "plug_atx", "plug_atx_top", "plug_eps",
        "plug_eps_top", "plug_eth", "plug_fan", "plug_fan_top", "plug_hdmi", "plug_iec", "plug_sata_data",
        "plug_sata_data_top", "plug_sata_power", "plug_sata_power_top", "printer", "psu", "rack", "ram",
        "receptacle_iec", "receptacle_hdmi", "router", "runner", "server", "socket", "socket_atx", "socket_atx_top", "socket_eps", "socket_eps_top", "socket_fan", "socket_fan_top", "socket_sata_data", "socket_sata_data_top", "socket_sata_power", "socket_sata_power_top", "ssd", "switch", "whiteboard", "window_courtyard"};
Shader lighting{}; Texture2D atlas{}; bool initialized=false;
fs::path base;
std::string assetPath(const std::string& file){return (base/file).u8string();}
bool init(){
    if(initialized)return atlas.id!=0;
    if(!IsWindowReady())return false;
    initialized=true;
    base=fs::u8path(GetApplicationDirectory())/"assets"/"models";
    if(!FileExists(assetPath("materials.png").c_str())){TraceLog(LOG_WARNING,"ART: Missing packaged material atlas");return false;}
    atlas=LoadTexture(assetPath("materials.png").c_str());
    if(!atlas.id)return false;
    GenTextureMipmaps(&atlas);SetTextureFilter(atlas,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(atlas,TEXTURE_WRAP_CLAMP);
    lighting=LoadShader(assetPath("studio.vs").c_str(),assetPath("studio.fs").c_str());
    return true;
}
Art* resolve(const char* key){
    if(!init() || !key || !*key)return nullptr;
    auto found=catalog.find(key);if(found!=catalog.end())return found->second.ready?&found->second:nullptr;
    Art& a=catalog[key];
    const std::string path=assetPath(std::string(key)+".obj");
    if(!FileExists(path.c_str())){TraceLog(LOG_WARNING,"ART: missing model %s",key);return nullptr;}
    a.model=LoadModel(path.c_str());
    if(a.model.meshCount<1||a.model.materialCount<1)return nullptr;
    auto box=GetModelBoundingBox(a.model);
    a.extent=Vector3Subtract(box.max,box.min);a.center=Vector3Scale(Vector3Add(box.max,box.min),.5f);
    if(std::min({a.extent.x,a.extent.y,a.extent.z})<.00001f)return nullptr;
    for(int i=0;i<a.model.meshCount;++i)a.triangles+=a.model.meshes[i].triangleCount;
    if(a.triangles<8)return nullptr;
    for(int i=0;i<a.model.materialCount;++i) {
        auto& m=a.model.materials[i];m.maps[MATERIAL_MAP_DIFFUSE].texture=atlas;m.maps[MATERIAL_MAP_DIFFUSE].color=WHITE;
        if(lighting.id)m.shader=lighting;
    }
    a.ready=true;return &a;
}
}
bool drawAsset3D(const char* key,Vector3 c,Vector3 size,float yaw,Color tint){
    Art* a=resolve(key); if(!a)return false;
    Vector3 s=Vector3Divide(size,a->extent),shift=Vector3Multiply(a->center,s);
    shift=Vector3RotateByAxisAngle(shift,{0,1,0},yaw*DEG2RAD);
    DrawModelEx(a->model,Vector3Subtract(c,shift),{0,1,0},yaw,s,tint);return true;
}
AssetPreloadProgress preloadAssets3D(const std::function<bool(const AssetPreloadProgress&)>& callback){
    AssetPreloadProgress p;
    std::vector<std::string> names;
    names.reserve(std::size(requiredAssets)+16);
    for(const char* key:requiredAssets)names.emplace_back(key);
    // Installed extensions are preloaded too; known required assets remain in
    // the manifest even if their files are missing, so progress reports failures truthfully.
    const auto directory=fs::u8path(GetApplicationDirectory())/"assets"/"models";
    std::error_code ec;
    for(fs::directory_iterator it(directory,ec),end;!ec&&it!=end;it.increment(ec))
        if(it->path().extension()==".obj")names.push_back(it->path().stem().u8string());
    std::sort(names.begin(),names.end());
    names.erase(std::unique(names.begin(),names.end()),names.end());
    p.total=(int)names.size();p.item="materials / shaders";
    if(callback&&!callback(p)){p.cancelled=true;return p;}
    const bool ready=init();
    for(const auto& name:names){
        p.item=name;
        if(ready&&resolve(name.c_str()))++p.loaded;else ++p.failed;
        ++p.completed;
        if(callback&&!callback(p)){p.cancelled=true;return p;}
    }
    return p;
}
float asset3DSurfaceRay(const char* key,Vector3 c,Vector3 size,float yaw,Ray ray){
    Art* a=resolve(key); if(!a)return -1.f;
    Vector3 scale=Vector3Divide(size,a->extent),shift=Vector3RotateByAxisAngle(Vector3Multiply(a->center,scale),{0,1,0},yaw*DEG2RAD);
    Vector3 translation=Vector3Subtract(c,shift);
    Matrix transform=MatrixMultiply(MatrixMultiply(MatrixScale(scale.x,scale.y,scale.z),MatrixRotateY(yaw*DEG2RAD)),MatrixTranslate(translation.x,translation.y,translation.z));
    float nearest=100000.f;
    for(int i=0;i<a->model.meshCount;++i){
        auto hit=GetRayCollisionMesh(ray,a->model.meshes[i],transform);
        if(hit.hit && hit.distance>=0.f && hit.distance<nearest)nearest=hit.distance;
    }
    return nearest<99999.f?nearest:-1.f;
}
int runCableContactQA();
void unloadAssets3D(){
    for(auto& e:catalog){Art& a=e.second;
        if(a.model.meshCount<1)continue;
        // The texture and shader are shared by all material handles, not owned
        // separately by individual model files.
        for(int i=0;i<a.model.materialCount;++i){auto& m=a.model.materials[i];
            m.maps[MATERIAL_MAP_DIFFUSE].texture={};
            m.shader={rlGetShaderIdDefault(),rlGetShaderLocsDefault()};}
        UnloadModel(a.model);
    }catalog.clear();
    if(lighting.id && lighting.id!=rlGetShaderIdDefault())UnloadShader(lighting);
    if(atlas.id)UnloadTexture(atlas);lighting={};atlas={};initialized=false;
}
void artContactShadow(Vector3 c,float rx,float rz,float opacity){
    // Soft layered contact patch, flat on its support; never darkens a model's material.
    // Even the transparent outer pixels of this gradient used to write depth,
    // erasing cables and other low-profile objects rendered after the shadow.
    // Keep occlusion by opaque geometry, but never let a shadow become geometry.
    rlDrawRenderBatchActive();rlDisableDepthMask();
    constexpr int n=16;rlCheckRenderBatchLimit(3*n);rlSetTexture(0);rlBegin(RL_TRIANGLES);
    for(int j=0;j<n;++j){float a=-2*PI*j/n,b=-2*PI*(j+1)/n;
        rlColor4ub(21,27,29,(unsigned char)(255*opacity));rlVertex3f(c.x,c.y,c.z);
        rlColor4ub(21,27,29,0);rlVertex3f(c.x+rx*cosf(a),c.y,c.z+rz*sinf(a));rlVertex3f(c.x+rx*cosf(b),c.y,c.z+rz*sinf(b));
    }rlEnd();rlDrawRenderBatchActive();rlEnableDepthMask();
}
int runSurfaceDepthQA();
int runArtAcceptance(const char* galleryPath) {
    SetTraceLogLevel(LOG_WARNING);SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_ALWAYS_RUN|FLAG_MSAA_4X_HINT);
    InitWindow(1200,722,"SysAdmin - asset acceptance");if(!IsWindowReady())return 2;
    bool ok=init()&&lighting.id!=0&&lighting.id!=rlGetShaderIdDefault();

    int loaded=0;size_t triangles=0;
    for(auto key:requiredAssets){auto* a=resolve(key);bool valid=a&&a->model.meshCount>0&&a->triangles>=8;
        if(a)for(int j=0;j<a->model.meshCount;++j){const auto& m=a->model.meshes[j];valid&=m.vertices&&m.normals&&m.texcoords&&m.vboId;}
        if(!valid){std::printf("ART FAIL: %s\n",key);ok=false;}else ++loaded;
    }
    std::error_code ec;
    for(const auto& item:fs::directory_iterator(base,ec))if(item.path().extension()==".obj"){
        auto key=item.path().stem().u8string();auto* a=resolve(key.c_str());if(!a){ok=false;continue;}triangles+=a->triangles;
    }
    // Render actual in-game files, rather than thumbnails generated offline. Force
    // pixel readback for every selected mesh; a nonempty GPU upload alone is not visibility.
    struct Example{const char* id;const char* title;Vector3 size;Vector3 view;};
    const Example examples[]={
        {"pc_case","01  /  WORKSTATION",{.70f,1.36f,1.06f},{-2.7f,1.4f,-3.3f}},
        {"motherboard","02  /  MAINBOARD",{1.25f,.2f,1.35f},{1.4f,3.8f,-2.f}},
        {"cooler","03  /  CPU COOLER",{1.f,.50f,1.f},{-2.5f,3.f,-2.5f}},
        {"ram","04  /  MEMORY",{.14f,.5f,1.55f},{3.6f,1.35f,-.95f}},
        {"psu","05  /  POWER SUPPLY",{1.23f,.75f,1.1f},{2.5f,2.2f,-2.8f}},
        {"ssd","06  /  SSD",{1.37f,.18f,.89f},{1.5f,3.1f,-2.2f}},
        {"nic","07  /  NETWORK CARD",{1.4f,.55f,.52f},{-1.6f,1.5f,-3.5f}},
        {"switch","08  /  MANAGED SWITCH",{1.61f,.26f,.72f},{-1.2f,1.5f,-3.45f}},
        {"monitor","09  /  DISPLAY",{1.4f,1.02f,.42f},{-1.5f,1.0f,-3.7f}},
        {"box","10  /  DELIVERY",{1.f,.75f,.91f},{-2.7f,2.6f,-3.1f}},
        {"socket","11  /  AC OUTLET",{.95f,.95f,.24f},{-1.4f,1.0f,-3.2f}},
        {"cable_coil","12  /  PATCH LEAD",{1.35f,.2f,1.04f},{1.f,3.6f,-1.7f}}
    };
    constexpr int tw=280,th=166;
    std::array<RenderTexture2D,12> tiles{};
    Color back={210,217,212,255};
    for(size_t i=0;i<tiles.size();++i){
        auto& t=tiles[i];const auto& e=examples[i];t=LoadRenderTexture(tw,th);BeginTextureMode(t);ClearBackground(back);
        Camera3D cam={e.view,{0,0,0},{0,1,0},1.95f,CAMERA_ORTHOGRAPHIC};BeginMode3D(cam);
        bool drawn=drawAsset3D(e.id,{0,0,0},e.size);EndMode3D();EndTextureMode();
        Image snap=LoadImageFromTexture(t.texture); Color* pix=snap.data?LoadImageColors(snap):nullptr;
        int filled=0; if(pix){for(int j=0;j<tw*th;++j)if(std::abs((int)pix[j].r-back.r)+std::abs((int)pix[j].g-back.g)+std::abs((int)pix[j].b-back.b)>26)++filled;UnloadImageColors(pix);} if(snap.data)UnloadImage(snap);
        if(!drawn||filled<150){std::printf("ART FAIL: no visible mesh for %s (%d pixels)\n",e.id,filled);ok=false;}
    }
    if(galleryPath&&*galleryPath){
        RenderTexture2D page=LoadRenderTexture(1200,722);BeginTextureMode(page);ClearBackground({24,34,36,255});
        DrawText("BENCH / 01",22,14,30,{231,237,226,255});DrawText("SYSADMIN LAB   /   HARDWARE FIELD GUIDE",230,25,17,{149,197,173,255});
        for(size_t i=0;i<tiles.size();++i){int x=22+294*static_cast<int>(i%4),y=67+213*static_cast<int>(i/4);
            DrawTextureRec(tiles[i].texture,{0,0,(float)tw,-(float)th},{(float)x,(float)y},WHITE);
            DrawText(examples[i].title,x+1,y+174,17,{223,231,219,255});}
        EndTextureMode();Image im=LoadImageFromTexture(page.texture);ImageFlipVertical(&im);ok&=ExportImage(im,galleryPath);UnloadImage(im);UnloadRenderTexture(page);
    }
    ok &= runCableContactQA()==0;
    ok &= runSurfaceDepthQA()==0;
    std::printf("ART catalog=%zu mandatory=%d gallery_renders=%zu source_triangles=%zu status=%s\n",catalog.size(),loaded,tiles.size(),triangles,ok?"PASS":"FAIL");
    for(auto t:tiles)UnloadRenderTexture(t);unloadAssets3D();CloseWindow();return ok?0:1;
}
