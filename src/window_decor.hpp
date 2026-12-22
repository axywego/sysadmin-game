#pragma once
#include "core.hpp"
#include "assets3d.hpp"
#include <rlgl.h>
#include <filesystem>

// Original fixed world-space art. The outside is a real 3D mesh, not a projected image.
namespace RoomDecor {
inline constexpr float windowZ=1.6f,windowWidth=2.8f,windowBottom=1.20f,windowTop=2.70f;
inline constexpr Vector3 rugCenter{-8.65f,1.79f,5.91f};
inline constexpr float rugWidth=3.10f,rugHeight=2.06f;
inline Texture2D rugTexture{};
inline bool textureAttempted=false;

inline bool visibleAt(Vector3 center,float radius,Camera3D cam) {
    const Vector3 forwardRaw=vsub(cam.target,cam.position);
    const float length=vlen(forwardRaw);
    if(length<.001f)return true;
    const Vector3 f=vmul(forwardRaw,1.f/length);
    Vector3 right={f.z,0,-f.x};
    const float horizontal=vlen(right);if(horizontal>.001f)right=vmul(right,1.f/horizontal);else return true;
    const Vector3 delta=vsub(center,cam.position);
    const float depth=vdot(delta,f);
    if(depth<-radius)return false;
    const float aspect=static_cast<float>(std::max(1,GetScreenWidth()))/std::max(1,GetScreenHeight());
    const float spread=tanf(cam.fovy*DEG2RAD*.5f)*aspect;
    return std::abs(vdot(delta,right))<=std::max(0.f,depth)*spread+radius*(1+spread);
}
inline bool possiblyVisible(float sx,Camera3D cam) {
    return visibleAt({sx*12.1f,(windowBottom+windowTop)*.5f,windowZ},1.75f,cam);
}
inline void sky(float sx) {
    // A broad distant sky colour field, with 3D scenery always in front of it.
    const float x=sx*82.f;
    const Color low{207,214,220,255},high{122,166,200,255};
    const Vector3 a{x,-5,-190},b{x,-5,190},c{x,77,190},d{x,77,-190};
    rlCheckRenderBatchLimit(4);rlSetTexture(0);rlBegin(RL_QUADS);rlNormal3f(-sx,0,0);
    auto vertex=[](Vector3 v,Color col){rlColor4ub(col.r,col.g,col.b,col.a);rlVertex3f(v.x,v.y,v.z);};
    if(sx>0){vertex(a,low);vertex(b,low);vertex(c,high);vertex(d,high);}
    else{vertex(b,low);vertex(a,low);vertex(d,high);vertex(c,high);}
    rlEnd();
}
inline void drawOutside(float sx,Camera3D camera) {
    if(!possiblyVisible(sx,camera))return;
    sky(sx);
    // Original mesh bounds x[0,60], y[-1.05,14.11], z[-40,40]. Place the nearest
    // geometry outside the 20 cm wall. The other window looks at a mirrored courtyard.
    if(drawAsset3D("window_courtyard",{sx*42.2f,6.53f,windowZ},{60.f,15.16f,80.f},sx>0?0.f:180.f))return;
    // Graceful missing-file fallback still has real depth and parallax.
    DrawCube({sx*42.2f,-1.0f,1.6f},60,.1f,80,{103,128,112,255});
    for(int i=0;i<4;i++)DrawCube({sx*(25.f+8.f*(i%2)),2.8f+float(i),-16.f+12.f*i},5.f,8.f+2.f*i,9.f,{140,150,155,255});
}
inline void glass(float sx) {
    // One transparent pane (one quad, no depth write or duplicate coplanar surface).
    const float x=sx*12.065f,z0=windowZ-windowWidth*.5f+.045f,z1=windowZ+windowWidth*.5f-.045f;
    const float a=windowBottom+.045f,b=windowTop-.045f;
    rlDrawRenderBatchActive();rlDisableDepthMask();rlSetTexture(0);rlBegin(RL_QUADS);
    rlNormal3f(-sx,0,0);rlColor4ub(178,215,228,15);
    if(sx>0){rlVertex3f(x,a,z0);rlVertex3f(x,a,z1);rlVertex3f(x,b,z1);rlVertex3f(x,b,z0);}
    else{rlVertex3f(x,a,z1);rlVertex3f(x,a,z0);rlVertex3f(x,b,z0);rlVertex3f(x,b,z1);}
    rlEnd();rlDrawRenderBatchActive();rlEnableDepthMask();
}
inline void loadRug() {
    if(textureAttempted||!IsWindowReady())return;textureAttempted=true;
    auto file=std::filesystem::u8path(GetApplicationDirectory())/"assets"/"decor"/"wall_rug.png";
    if(FileExists(file.u8string().c_str())){
        rugTexture=LoadTexture(file.u8string().c_str());
        if(rugTexture.id){GenTextureMipmaps(&rugTexture);SetTextureFilter(rugTexture,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(rugTexture,TEXTURE_WRAP_CLAMP);}
    }
}
inline void unload() {
    if(rugTexture.id)UnloadTexture(rugTexture);
    rugTexture={};textureAttempted=false;
}
inline void drawRug(Camera3D camera) {
    if(!visibleAt(rugCenter,2.0f,camera))return;
    loadRug();const Vector3 p=rugCenter;const float w=rugWidth,h=rugHeight;
    const Color backing{83,39,43,255},metal{113,83,56,255},thread{193,163,116,255};
    // Real hanging textile thickness, positioned in front of the plaster and lower moulding.
    DrawCube(vadd(p,{0,0,.026f}),w,h,.022f,backing);
    if(rugTexture.id){
        constexpr int nx=32,ny=18;rlCheckRenderBatchLimit(nx*ny*4);rlSetTexture(rugTexture.id);rlBegin(RL_QUADS);rlColor4ub(255,255,255,255);rlNormal3f(0,0,-1);
        auto vertex=[&](int i,int j){
            float u=static_cast<float>(i)/nx,v=static_cast<float>(j)/ny;
            const float ripples=.0045f*sinf(u*19.f)+.003f*sinf(u*43.f+v*1.9f);
            rlTexCoord2f(.001f+u*.998f,.001f+v*.998f);
            rlVertex3f(p.x-w*.5f+u*w,p.y+h*.5f-v*h,p.z+ripples);
        };
        for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){
            vertex(i,j);vertex(i+1,j);vertex(i+1,j+1);vertex(i,j+1);
        }
        rlEnd();rlSetTexture(0);
    }else DrawCube(p,w,h,.014f,{114,39,45,255});
    // Dark walnut/brass rod and small fabric loops are spatial objects, not painted pixels.
    const float top=p.y+h*.5f,bottom=p.y-h*.5f;
    DrawCylinderEx({p.x-w*.5f-.13f,top+.085f,p.z-.018f},{p.x+w*.5f+.13f,top+.085f,p.z-.018f},.018f,.018f,12,metal);
    for(float side:{-1.f,1.f})DrawSphereEx({p.x+side*(w*.5f+.135f),top+.085f,p.z-.018f},.028f,5,10,metal);
    for(int i=0;i<10;i++){
        float x=p.x-w*.46f+i*w*.92f/9;
        DrawCube({x,top+.038f,p.z-.003f},.037f,.105f,.014f,backing);
    }
    DrawCube({p.x,bottom+.006f,p.z-.004f},w,.016f,.012f,thread);
    // Individual knotted tassel groups vary in length but remain attached to the binding.
    for(int i=0;i<80;i++){
        float x=p.x-w*.495f+(i+.5f)*w*.99f/80;
        float l=.068f+.022f*sinf(i*2.35f)+.011f*sinf(i*.71f);
        Color col=Shade(thread,.90f+.10f*sinf(i*1.6f));
        DrawCylinderEx({x,bottom,p.z-.005f},{x+.006f*sinf(i*.91f),bottom-l,p.z-.007f},.005f,.0027f,4,col);
    }
}
}
inline void unloadWindowDecor(){RoomDecor::unload();}
