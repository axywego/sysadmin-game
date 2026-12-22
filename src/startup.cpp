#include "startup.hpp"
#include "ui_draw.hpp"
#include <filesystem>
#include <array>

namespace {
const Color dark{15,25,29,255}, mint{128,221,202,255}, amber{235,178,87,255};
const Color white{227,239,235,255}, grey{141,166,165,255};
std::string iconPath(int px){
    namespace fs=std::filesystem;
    return (fs::u8path(GetApplicationDirectory())/"assets"/"branding"/("app_icon_"+std::to_string(px)+".png")).u8string();
}
bool usable(Image i){return i.data&&i.width>0&&i.height>0;}
void label(Font f,const std::string& text,float x,float y,float size,Color color,float spacing=1.f){
    DrawTextEx(f,text.c_str(),{x,y},size,spacing,color);
}
void right(Font f,const std::string& text,float x,float y,float size,Color color){
    const auto m=MeasureTextEx(f,text.c_str(),size,1.f);
    label(f,text,x-m.x,y,size,color);
}
void linePath(std::initializer_list<Vector2> points,Color color,float weight){
    if(points.size()<2)return;
    const auto* p=points.begin();
    for(size_t i=1;i<points.size();++i)DrawLineEx(p[i-1],p[i],weight,color);
}
void fallbackMark(Rectangle r) {
    // The tiny procedural fallback echoes the shipped original mark.
    DrawRectangleRounded(r,.20f,12,{27,52,55,255});
    const float q=r.width/180.f;
    float x=r.x,y=r.y;
    DrawRectangleRounded({x+32*q,y+26*q,70*q,128*q},.12f,8,mint);
    DrawRectangleRounded({x+37*q,y+31*q,60*q,118*q},.12f,8,dark);
    for(int i=0;i<2;++i){
        DrawRectangleRounded({x+45*q,y+(44+i*38)*q,43*q,28*q},.2f,6,{50,81,83,255});
        DrawCircleV({x+78*q,y+(62+i*38)*q},4*q,amber);
    }
    linePath({{x+72*q,y+133*q},{x+126*q,y+133*q},{x+126*q,y+84*q},{x+148*q,y+84*q}},mint,6*q);
    DrawCircleV({x+148*q,y+84*q},8*q,mint);DrawCircleV({x+148*q,y+133*q},8*q,amber);
}
}
StartupScreen::StartupScreen(std::string capturePath):capturePath_(std::move(capturePath)){
    if(!IsWindowReady())return;
    std::vector<Image> icons;
    for(int size:{16,24,32,48,64,128,256}){
        const auto path=iconPath(size);
        if(!FileExists(path.c_str()))continue;
        Image icon=LoadImage(path.c_str());
        if(!usable(icon)){if(icon.data)UnloadImage(icon);continue;}
        ImageFormat(&icon,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        icons.push_back(icon);
        if(size==256)logo_=LoadTextureFromImage(icon);
    }
    if(!icons.empty())SetWindowIcons(icons.data(),(int)icons.size());
    if(!logo_.id&&!icons.empty())logo_=LoadTextureFromImage(icons.back());
    if(logo_.id)SetTextureFilter(logo_,TEXTURE_FILTER_BILINEAR);
    for(auto icon:icons)UnloadImage(icon);
}
StartupScreen::~StartupScreen(){release();}
void StartupScreen::release(){if(logo_.id&&IsWindowReady())UnloadTexture(logo_);logo_={};}
void StartupScreen::fontsReady(){
    fonts_=gFontReg.texture.id!=0&&gFontBold.texture.id!=0&&
        GetGlyphInfo(gFontReg,0x041F).value==0x041F;
}
bool StartupScreen::frame(int stage,int done,int total,const std::string& detail,int fallbackCount){
    if(!IsWindowReady()||WindowShouldClose())return false;
    stage=std::clamp(stage,1,4);total=std::max(1,total);done=std::clamp(done,0,total);
    const float fraction=std::clamp((stage-1+done/(float)total)/4.f,0.f,1.f);
    const float W=(float)GetScreenWidth(),H=(float)GetScreenHeight();
    const float scale=std::max(.01f,std::min(W/1280.f,H/720.f));
    Camera2D canvas{};canvas.zoom=scale;canvas.offset={(W-1280*scale)*.5f,(H-720*scale)*.5f};
    const Font reg=fonts_?gFontReg:GetFontDefault();
    const Font bold=fonts_?gFontBold:GetFontDefault();
    const Font mono=fonts_&&gFontMono.texture.id?gFontMono:GetFontDefault();
    const std::array<const char*,4> ru={"Загрузка интерфейса","Восстановление лаборатории","Подготовка 3D-оборудования","Подготовка рабочего места"};
    const std::array<const char*,4> en={"Loading interface","Reconstructing laboratory","Preparing 3D equipment","Preparing workstation"};
    BeginDrawing();
    ClearBackground(dark);
    DrawRectangleGradientV(0,0,(int)W,(int)H,{24,45,48,255},{11,20,24,255});
    BeginMode2D(canvas);
    // Quiet printed circuit motif, aligned to the identity without hiding progress.
    linePath({{890,139},{1122,139},{1122,310},{1176,310},{1176,383}},{40,72,72,220},2);
    linePath({{950,164},{1085,164},{1085,345},{1150,345}},{43,78,77,200},2);
    linePath({{70,406},{90,406},{90,349},{122,349}},{39,75,73,200},2);
    DrawCircleV({890,139},4,{74,122,116,255});DrawCircleV({1176,383},5,{71,130,124,255});
    DrawCircleV({950,164},3,{75,127,121,255});DrawCircleV({1150,345},4,{211,165,93,255});
    for(int i=0;i<9;++i)DrawCircleV({1034.f+i*16.f,205.f},1.6f,{50,85,84,255});
    label(mono,"SYSADMIN / ENGINEERING LAB",68,42,16,mint,1.4f);
    right(mono,"LOCAL SIMULATION   //   STARTUP",1210,42,16,grey);
    DrawLineEx({68,80},{1212,80},1,{56,84,82,255});
    const Rectangle mark={110,166,186,186};
    if(logo_.id)DrawTexturePro(logo_,{0,0,(float)logo_.width,(float)logo_.height},mark,{0,0},0,WHITE);
    else fallbackMark(mark);
    label(bold,"SYSADMIN",335,171,66,white,2.f);
    label(mono,"TECHNOLAB",339,253,32,mint,5.f);
    label(reg,fonts_?"Аппаратная мастерская  •  Сетевой полигон":"Hardware workshop  /  Virtual networking",339,309,21,grey);
    // Real startup phase and substep indicator. Phase progress is count-based, never a fake ETA.
    Rectangle panel{110,422,1060,184};
    DrawRectangleRounded(panel,.075f,10,{13,24,28,246});
    DrawRectangleRoundedLinesEx(panel,.075f,10,1.2f,{53,83,82,255});
    label(mono,fonts_?"ПОДГОТОВКА ЛАБОРАТОРИИ":"LAB INITIALIZATION",138,444,14,mint,1.4f);
    right(mono,fmt("%02d / 04",stage),1142,444,16,grey);
    const auto phase=fonts_?ru[stage-1]:en[stage-1];
    label(bold,phase,138,482,24,white);
    right(mono,stage==3?fmt("%d / %d",done,total):fmt("%d%%",(int)std::round(fraction*100.f)),1142,486,19,mint);
    const Rectangle track{138,528,1004,12};
    DrawRectangleRounded(track,.65f,10,{39,59,61,255});
    if(fraction>0){
        Rectangle fill=track;fill.width*=fraction;DrawRectangleRounded(fill,.65f,10,mint);
        if(fill.width>9)DrawRectangleRounded({fill.x+fill.width-7,fill.y,7,fill.height},.7f,8,amber);
    }
    const std::string footer=detail.empty()?(fonts_?"Подготовка данных…":"Preparing data..."):detail;
    label(mono,footer,138,554,15,grey);
    if(fallbackCount>0)right(mono,fmt(fonts_?"Резервная геометрия: %d":"Geometry fallback: %d",fallbackCount),1142,554,15,amber);
    for(int i=1;i<=4;++i){
        const float x=138+(i-1)*258.f;
        DrawCircleV({x,585},3.6f,i<=stage?mint:Color{60,79,79,255});
    }
    label(reg,fonts_?"Виртуальная сеть не изменяет настройки ОС.":"Virtual networking does not change host OS settings.",110,638,15,grey);
    right(mono,"TECHNOLAB  /  READYING SYSTEM",1170,638,14,{89,127,125,255});
    EndMode2D();
    EndDrawing();  // swaps buffers and polls the window event queue each genuine step
    if(!captureAttempted_&&!capturePath_.empty()&&stage==3&&done>=total/2){
        captureAttempted_=true;
        Image image=LoadImageFromScreen();
        captureOk_=image.data&&ExportImage(image,capturePath_.c_str());
        if(image.data)UnloadImage(image);
    }
    return !WindowShouldClose();
}
