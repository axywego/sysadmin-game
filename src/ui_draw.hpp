// ui_draw.hpp — общие кирпичики интерфейса: шрифты, текст, плашки, ввод с клавиатуры.
#pragma once

#include "core.hpp"
#include "network.hpp"

extern Font gFontReg, gFontBold, gFontMono;   // загружаются в uiLoadFonts()

struct PillStyle {
    Color bg{10, 14, 22, 215};
    Color border{70, 84, 104, 200};
    Color text{232, 240, 250, 255};
    float padX = 11, padY = 6;
    float line = 1.5f;
    float round = 0.45f;
};

Vector2   MeasureStr(Font f, float size, const std::string& s);
void      DrawStr(Font f, float size, const std::string& s, float x, float y, Color c);
void      DrawStrCentered(Font f, float size, const std::string& s, float cx, float cy, Color c);
Rectangle DrawPillC(Font f, float size, const std::string& s, float cx, float cy, const PillStyle& st);

bool      ruLayoutToLatin(int cp, char& out);   // русская раскладка ЙЦУКЕН → латиница
void      drainChars();                         // съесть буфер GetCharPressed
void      textEditTick(std::string& buf, size_t maxLen);                          // ввод символов
void      textHistoryTick(std::string& input, std::vector<std::string>& hist, int& histPos);  // + ↑/↓/Backspace

// определено в laptop.cpp
void      uiDrawLaptop();
