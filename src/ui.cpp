// ui.cpp — шрифты, HUD, справка и окно устройства (Обзор / Приложения / Терминал).
#include "ui.hpp"
#include "ui_draw.hpp"
#include "app.hpp"
#include "player.hpp"
#include "world.hpp"
#include "cli.hpp"
#include "tickets.hpp"
#include "settings.hpp"
#include "workshop.hpp"
#include "pc_carry.hpp"
#include "plug_visibility.hpp"
#include <filesystem>
#include <sstream>

Font gFontReg, gFontBold, gFontMono;

// ═══════════════════════════ ШРИФТЫ И ТЕКСТ ═══════════════════════════
namespace {
bool fileReadable(const char* p) {
    FILE* f = fopen(p, "rb");
    if (f) { fclose(f); return true; }
    return false;
}

Font loadGameFont(std::initializer_list<const char*> candidates, const std::vector<int>& cps) {
    for (const char* p : candidates) {
        const char* paths[3] = {p, nullptr, nullptr};
        std::string byExe, byExeUp;
        // путь относительно самого бинарника — чтобы запускать ./sao можно было из любой папки
        const char* dir = GetApplicationDirectory();
        if (dir && *dir && !std::filesystem::path(p).is_absolute()) {
            byExe = (std::filesystem::path(dir) / p).string();
            byExeUp = (std::filesystem::path(dir) / ".." / p).string();
            paths[1] = byExe.c_str(); paths[2] = byExeUp.c_str();
        }
        for (const char* pp : paths) {
            if (!pp || !fileReadable(pp)) continue;
            Font f = LoadFontEx(pp, 44, (int*)cps.data(), (int)cps.size());
            if (f.texture.id != 0) {
                SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
                return f;
            }
        }
    }
    TraceLog(LOG_WARNING, "TTF not found, using raylib default font (no Cyrillic!)");
    return GetFontDefault();
}
}  // namespace

Vector2 MeasureStr(Font f, float size, const std::string& s) {
    return MeasureTextEx(f, s.c_str(), size, 0.4f);
}

void DrawStr(Font f, float size, const std::string& s, float x, float y, Color c) {
    DrawTextEx(f, s.c_str(), {x, y}, size, 0.4f, c);
}

void DrawStrCentered(Font f, float size, const std::string& s, float cx, float cy, Color c) {
    Vector2 ts = MeasureStr(f, size, s);
    DrawStr(f, size, s, cx - ts.x * 0.5f, cy - ts.y * 0.5f, c);
}

Rectangle DrawPillC(Font f, float size, const std::string& s, float cx, float cy, const PillStyle& st) {
    Vector2 ts = MeasureStr(f, size, s);
    Rectangle r = {cx - ts.x * 0.5f - st.padX, cy - ts.y * 0.5f - st.padY,
                   ts.x + st.padX * 2, ts.y + st.padY * 2};
    if (st.bg.a) DrawRectangleRounded(r, st.round, 8, st.bg);
    if (st.border.a) DrawRectangleRoundedLinesEx(r, st.round, 8, st.line, st.border);
    DrawStr(f, size, s, r.x + st.padX, r.y + st.padY, st.text);
    return r;
}

void uiLoadFonts() {
    // кодовые точки: ASCII + кириллица + нужные символы
    std::vector<int> cps;
    for (int c = 32; c < 127; c++) cps.push_back(c);
    for (int c = 0x400; c <= 0x45F; c++) cps.push_back(c);
    for (int c : {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026,
                  0x2190, 0x2191, 0x2192, 0x2193, 0x2194, 0x2713,
                  0x00B7, 0x00AB, 0x00BB, 0x00D7, 0x2116, 0x20BD})
        cps.push_back(c);

    gFontReg  = loadGameFont({"assets/fonts/DejaVuSans.ttf", "../assets/fonts/DejaVuSans.ttf",
                              "/usr/share/fonts/TTF/DejaVuSans.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}, cps);
    gFontBold = loadGameFont({"assets/fonts/DejaVuSans-Bold.ttf", "../assets/fonts/DejaVuSans-Bold.ttf",
                              "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"}, cps);
    gFontMono = loadGameFont({"assets/fonts/DejaVuSansMono.ttf", "../assets/fonts/DejaVuSansMono.ttf",
                              "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"}, cps);
}

// ═══════════════════════════ ВВОД С КЛАВИАТУРЫ ═══════════════════════════
// Русская раскладка ЙЦУКЕН → латиница, чтобы команды можно было печатать не переключая язык.
bool ruLayoutToLatin(int cp, char& out) {
    if (cp >= 0x410 && cp <= 0x42F) cp += 0x20;   // А..Я → а..я
    if (cp == 0x401 || cp == 0x451) cp = 0x435;   // Ё/ё → е
    switch (cp) {
        case 0x439: out = 'q'; return true; case 0x446: out = 'w'; return true;
        case 0x443: out = 'e'; return true; case 0x43A: out = 'r'; return true;
        case 0x435: out = 't'; return true; case 0x43D: out = 'y'; return true;
        case 0x433: out = 'u'; return true; case 0x448: out = 'i'; return true;
        case 0x449: out = 'o'; return true; case 0x437: out = 'p'; return true;
        case 0x445: out = '['; return true; case 0x44A: out = ']'; return true;
        case 0x444: out = 'a'; return true; case 0x44B: out = 's'; return true;
        case 0x432: out = 'd'; return true; case 0x430: out = 'f'; return true;
        case 0x43F: out = 'g'; return true; case 0x440: out = 'h'; return true;
        case 0x43E: out = 'j'; return true; case 0x43B: out = 'k'; return true;
        case 0x434: out = 'l'; return true; case 0x436: out = ';'; return true;
        case 0x44D: out = '\''; return true;
        case 0x44F: out = 'z'; return true; case 0x447: out = 'x'; return true;
        case 0x441: out = 'c'; return true; case 0x43C: out = 'v'; return true;
        case 0x438: out = 'b'; return true; case 0x442: out = 'n'; return true;
        case 0x44C: out = 'm'; return true; case 0x431: out = ','; return true;
        case 0x44E: out = '.'; return true;
        default: return false;
    }
}

void drainChars() {
    while (GetCharPressed() > 0) {}
}

void textEditTick(std::string& buf, size_t maxLen) {
    int c;
    while ((c = GetCharPressed()) > 0) {
        if (buf.size() >= maxLen) continue;
        if (c >= 32 && c < 127) buf.push_back((char)c);
        else {
            char lat;
            if (ruLayoutToLatin(c, lat)) buf.push_back(lat);
        }
    }
}

void textHistoryTick(std::string& input, std::vector<std::string>& hist, int& histPos) {
    textEditTick(input, 90);
    if (IsKeyPressed(KEY_BACKSPACE) && !input.empty()) input.pop_back();
    if (IsKeyPressed(KEY_UP)) {
        if (!hist.empty()) {
            if (histPos < 0) histPos = (int)hist.size();
            if (histPos > 0) histPos--;
            input = hist[histPos];
        }
    }
    if (IsKeyPressed(KEY_DOWN)) {
        if (histPos >= 0) {
            histPos++;
            if (histPos >= (int)hist.size()) { histPos = -1; input.clear(); }
            else input = hist[histPos];
        }
    }
}

// ═══════════════════════════ СПРАВКА ═══════════════════════════
namespace {
bool sHelp = true;
}

bool uiHelpOpen() { return sHelp; }
void uiSetHelp(bool open) { sHelp = open; }
void uiCloseHelp() { sHelp = false; }
void uiToggleHelp() { sHelp = !sHelp; }

// ═══════════════════════════ ОКНО УСТРОЙСТВА: СОСТОЯНИЕ ═══════════════════════════
namespace {
const float TERM_LINE_H = 20.0f;

// A single logical coordinate space for every device panel. Older fixed-pixel cards
// spilled past the last row at 960x540; use the same transform for rendering AND picking.
float panelScale() {
    if (!IsWindowReady()) return 1.f;
    return std::max(.01f, std::min({1.f, GetScreenWidth() / 1120.f, GetScreenHeight() / 720.f}));
}
Vector2 panelMouse() {
    const auto p = GetMousePosition(); const float z = panelScale();
    return {p.x/z, p.y/z};
}
void panelScissor(float x, float y, float w, float h) {
    const float z = panelScale();
    BeginScissorMode((int)(x*z),(int)(y*z),(int)ceilf(w*z),(int)ceilf(h*z));
}
struct PanelLayout {
    Rectangle win{}, close{};
    Rectangle tabs[3]{};
    Rectangle body{};     // содержимое вкладки
    Rectangle term{};     // рамка терминала (лог + строка ввода)
    Rectangle termLog{};  // только лог
    Rectangle input{};    // строка ввода
};

PanelLayout panelLayout(float W, float H) {
    PanelLayout L{};
    float pw = std::min(W - 48.0f, 1040.0f);
    float ph = std::min(H - 36.0f, 664.0f);
    Rectangle r = {(W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph};
    L.win = r;
    L.close = {r.x + r.width - 152, r.y + 20, 128, 34};
    float ty = r.y + 84;
    L.tabs[0] = {r.x + 24, ty, 146, 36};
    L.tabs[1] = {L.tabs[0].x + 154, ty, 164, 36};
    L.tabs[2] = {L.tabs[1].x + 172, ty, 146, 36};
    L.body = {r.x + 24, r.y + 136, pw - 48, ph - 136 - 60};
    L.term = L.body;
    L.input = {L.term.x, L.term.y + L.term.height - 40, L.term.width, 40};
    L.termLog = {L.term.x, L.term.y + 8, L.term.width, L.term.height - 48};
    return L;
}

struct AppLayout {
    Rectangle back{};
    Rectangle ifaceBtn[8]{};
    int   nIfaces = 0;
    Rectangle btnManual{}, btnAuto{}, fieldIp{}, fieldGw{}, inputBar{}, btnRenew{};
    Rectangle btnDhcp{};
    Rectangle dhcpTabs[8]{};
    int   nDhcpTabs = 0;
    Rectangle poolStart{}, poolEnd{}, poolLease{}, poolGw{}, poolDns{}, btnPoolReset{};
    Rectangle ticketRow[8]{};
    float contentY = 0, fieldY = 0, statusY = 0;
};

AppLayout appsLayout(const PanelLayout& L, int dev) {
    AppLayout A{};
    const float bx = L.body.x + 20;
    float top = L.body.y + 16;
    A.back = {bx, top, 104, 30};
    A.contentY = top + 46;
    float y = A.contentY;
    int cnt = (dev >= 0) ? (int)gDevs[dev].ports.size() : 0;
    A.nIfaces = std::min(cnt, 8);
    for (int i = 0; i < A.nIfaces; i++) A.ifaceBtn[i] = {bx + i * 214.0f, y, 206, 36};
    y += 46;
    A.btnManual = {bx, y, 170, 40};
    A.btnAuto = {bx + 180, y, 250, 40};
    y += 54;
    A.fieldY = y;
    A.fieldIp = {bx, y, 366, 64};
    A.fieldGw = {bx + 382, y, 366, 64};
    A.inputBar = {bx, y + 80, L.body.width - 40, 38};
    A.btnRenew = {bx, y + 116, 250, 38};
    A.statusY = y + 166;
    A.btnDhcp = {bx, y, 330, 40};
    // вкладки интерфейсов и поля DHCP-пула (приложение «DHCP-сервер»)
    A.nDhcpTabs = 0;
    if (dev >= 0) {
        float ty = A.contentY;
        for (int pi : gDevs[dev].ports) {
            const Port& p = gPorts[pi];
            if (!p.ip || !p.mask || p.gw || p.dhcp || ipPrefix(p.mask) > 30) continue;
            if (A.nDhcpTabs >= 8) break;
            int col = A.nDhcpTabs % 4, row = A.nDhcpTabs / 4;
            A.dhcpTabs[A.nDhcpTabs++] = {bx + col * 170.0f, ty + row * 38.0f, 162, 32};
        }
    }
    A.btnDhcp = {bx, A.contentY + 44, 330, 38};
    float pw3 = (L.body.width - 40 - 20) / 3.0f;
    float py = A.contentY + 44 + 38 + 44;
    A.poolStart = {bx, py, pw3, 54};
    A.poolEnd = {bx + pw3 + 10, py, pw3, 54};
    A.poolLease = {bx + 2 * (pw3 + 10), py, pw3, 54};
    A.poolGw = {bx, py + 62, pw3, 54};
    A.poolDns = {bx + pw3 + 10, py + 62, pw3, 54};
    A.btnPoolReset = {bx + 2 * (pw3 + 10), py + 62, pw3, 54};
    for (int i = 0; i < (int)ticketsAll().size() && i < 8; i++)
        A.ticketRow[i] = {bx, A.contentY + i * 34.0f, L.body.width - 40, 30};
    return A;
}

Rectangle appCardRect(const PanelLayout& L, int idx) {
    return {L.body.x + 20, L.body.y + 56 + idx * 76.0f, L.body.width - 40, 66};
}
Rectangle desktopIconRect(const PanelLayout& L, int idx) {
    const float w = (L.body.width - 64.f) / 3.f;
    const float h = (L.body.height - 114.f) / 2.f;
    return {L.body.x + 20.f + (idx % 3) * (w + 12.f),
            L.body.y + 56.f + (idx / 3) * (h + 12.f), w, h};
}

float dhcpStatusY(const PanelLayout& L) { return L.body.y + L.body.height - 86; }

// состояние окна
bool sPanelOpen = false;
int  sPanelDev = -1;
int  sPanelMonitor = -1;    // -1: device console; -2: service bench monitor; others: physical monitors
MonitorState sLastSignal = MonitorState::Off;
int  sDesktopSelection = 0;
int  sPanelTab = 0;          // 0 Обзор · 1 Приложения · 2 Терминал
int  sAppScreen = 0;         // 0 список · 1 сети · 2 DHCP-сервер · 4 журнал DHCP · 5 веб-панель R-1 · 6 заявки
int  sAppIf = 0;             // выбранный интерфейс в «Сетевых настройках»
int  sDhcpIf = 0;            // выбранный интерфейс (пул) в приложении DHCP-сервер
int  sTicketSel = 0;         // выбранная заявка
int  sEditField = -1;        // 0 = IP, 1 = шлюз, 10..14 = поля DHCP-пула; -1 = не редактируем
std::string sEditBuf;
std::vector<NetLine> sAppOut; // последний результат применения (статус в приложении)

std::vector<NetLine> sTermLines;
int sTermScroll = 0;
std::string sInput;
std::vector<std::string> sHist;
int sHistPos = -1;

void termPush(const NetLine& l) {
    sTermLines.push_back(l);
    if (sTermLines.size() > 500) sTermLines.erase(sTermLines.begin(), sTermLines.begin() + 150);
}

int termVisibleLines(float logH) { return std::max(1, (int)(logH / TERM_LINE_H)); }

void clampTermScroll() {
    PanelLayout L = panelLayout(GetScreenWidth()/panelScale(), GetScreenHeight()/panelScale());
    int visible = termVisibleLines(L.termLog.height);
    int maxScroll = std::max(0, (int)sTermLines.size() - visible);
    sTermScroll = std::max(0, std::min(sTermScroll, maxScroll));
}

}  // namespace

bool uiRouterWebAvailable(int dev) {
    const int pi = findPort("r1","lan1");
    return pi >= 0 && gPorts[pi].ip && workshopBooted(gPorts[pi].dev) && ipTrace(dev, gPorts[pi].ip).ok;
}
bool uiPanelOpen() { return sPanelOpen; }
int  uiPanelDev() { return sPanelDev; }
int  uiPanelMonitor() { return sPanelMonitor; }

namespace {
bool localDesktop() { return sPanelMonitor != -1; }
bool panelInteractive() {
    if (!sPanelOpen || sPanelDev < 0 || sPanelDev >= (int)gDevs.size()) return false;
    if (localDesktop()) return workshopMonitorPc(sPanelMonitor) == sPanelDev &&
        workshopMonitorState(sPanelMonitor) == MonitorState::Desktop;
    return gDevs[sPanelDev].kind != "pc" && workshopBooted(sPanelDev);
}
void resetPanelContents(int dev) {
    sPanelDev = dev;
    sPanelTab = localDesktop() ? 1 : 0;
    sDesktopSelection = 0;
    sAppScreen = 0; sAppIf = 0; sEditField = -1; sEditBuf.clear(); sAppOut.clear();
    sTermLines.clear(); sTermScroll = 0; sInput.clear(); sHistPos = -1; sHist.clear();
    if (dev >= 0 && dev < (int)gDevs.size() && panelInteractive()) {
        termPush({fmt("%s · локальный терминал", gDevs[dev].label.c_str()), NC_CYAN});
        termPush({devIsEndDevice(dev)?"Терминал ПК: ipconfig, ping, nslookup. help — команды.":"CLI в стиле Cisco IOS: enable → configure terminal → interface <имя>. help — команды.", NC_DIM});
        termPush({"ipconfig — адреса и интерфейсы; show running-config — конфигурация.", NC_DIM});
        termPush({"", NC_WHITE});
    }
    if (IsWindowReady()) drainChars();
}
void refreshPanelSignal() {
    if (!localDesktop()) return;
    const auto now = workshopMonitorState(sPanelMonitor);
    const int pc = workshopMonitorPc(sPanelMonitor);
    if (now != sLastSignal || pc != sPanelDev) {
        sLastSignal = now;
        resetPanelContents(pc);
    }
}
} // namespace
bool uiPanelDesktopReady() { return localDesktop() && panelInteractive(); }

void uiClosePanel() {
    if (!sPanelOpen) return;
    sPanelOpen = false;
    sPanelDev = -1;
    sPanelMonitor = -1;
    sInput.clear();
    sHistPos = -1;
    sEditField = -1;
    sEditBuf.clear();
    // Возвращаем захват мыши. DisableCursor() переставляет указатель в центр экрана —
    // гасим возможный скачок камеры по времени (а не по числу кадров).
    if (!gShotMode && IsWindowReady()) {
        DisableCursor();
        playerSuppressLook(0.30);
    }
}

void uiOpenMonitor(int monitor) {
    if (monitor != -2 && (monitor < 0 || monitor >= workshopMonitorCount())) return;
    if (sPanelOpen) uiClosePanel();
    if (uiLaptopOpen()) uiCloseLaptop();
    sPanelOpen = true;
    sPanelMonitor = monitor;
    sLastSignal = workshopMonitorState(monitor);
    resetPanelContents(workshopMonitorPc(monitor));
    gPending = -1; gHover = -1; gHoverDev = -1; sHelp = false;
    if (!gShotMode && IsWindowReady()) EnableCursor();
}

void uiOpenPanel(int dev) {
    if (dev < 0 || dev >= (int)gDevs.size()) return;
    if (gDevs[dev].kind == "pc") {
        const int monitor = workshopMonitorForPc(dev);
        if (monitor == -1) {
            addToast("Нет подключённого монитора. Подключи питание и видеокабель в мастерской.", NC_AMBER);
            return;
        }
        uiOpenMonitor(monitor);
        return;
    }
    if (!workshopBooted(dev)) {
        addToast("Устройство не работает: проверь питание (H).", NC_AMBER);
        return;
    }
    if (sPanelOpen) uiClosePanel();
    if (uiLaptopOpen()) uiCloseLaptop();
    sPanelOpen = true; sPanelMonitor = -1;
    resetPanelContents(dev);
    gPending = -1; gHover = -1; gHoverDev = -1; sHelp = false;
    if (!gShotMode && IsWindowReady()) EnableCursor();
}
void uiPanelSetTab(int tab) {
    refreshPanelSignal();
    if (!panelInteractive()) return;
    sPanelTab = std::max(0, std::min(2, tab));
    if (localDesktop() && sPanelTab == 1) sAppScreen = 0;
    sEditField = -1;
    sEditBuf.clear();
    sAppOut.clear();
    drainChars();
    clampTermScroll();
}

void uiPanelExecute(const std::string& cmd) {
    refreshPanelSignal();
    if (!panelInteractive()) return;
    const std::string prompt = cliPrompt(sPanelDev) + cmd;
    bool clear = false, close = false;
    std::vector<NetLine> out;
    runCliCommand(sPanelDev, cmd, out, clear, close);
    if (clear) {
        sTermLines.clear();
    } else {
        termPush({prompt, {156, 176, 200, 255}});
        for (const NetLine& l : out) termPush(l);
        if (!strTrim(cmd).empty() && !close) termPush({"", NC_WHITE});
    }
    sTermScroll = 0;
    if (close) uiClosePanel();
}

// ═══════════════════════════ ПРИЛОЖЕНИЯ: ЛОГИКА ═══════════════════════════
namespace {
void cancelEdit() {
    sEditField = -1;
    sEditBuf.clear();
}

int selectedPort() {
    if (sPanelDev < 0) return -1;
    const DeviceInfo& D = gDevs[sPanelDev];
    if (D.ports.empty()) return -1;
    if (sAppIf < 0 || sAppIf >= (int)D.ports.size()) sAppIf = 0;
    return D.ports[sAppIf];
}

int selectedDhcpIface() {
    if (sPanelDev < 0) return -1;
    std::vector<int> v;
    for (int pi : gDevs[sPanelDev].ports) {
        const Port& p = gPorts[pi];
        if (!p.ip || !p.mask || p.gw || p.dhcp || ipPrefix(p.mask) > 30) continue;
        v.push_back(pi);
    }
    if (v.empty()) return -1;
    if (sDhcpIf < 0 || sDhcpIf >= (int)v.size()) sDhcpIf = 0;
    return v[sDhcpIf];
}

double webCheckedAt = -10.0;
int webCheckedDev = -1;
bool webCachedAvailable = false;

void setAppScreen(int screen) {
    webCheckedAt = -10.0;
    sAppScreen = screen;
    sEditField = -1; sEditBuf.clear(); sAppOut.clear();
    sDhcpIf = 0; sAppIf = 0; sTicketSel = 0;
    drainChars();
}

bool submitPoolEdit() {
    int pi = selectedDhcpIface();
    if (pi < 0) { cancelEdit(); return false; }
    const Port& sp = gPorts[pi];
    DhcpPool pool = dhcpPoolFor(sPanelDev, pi); // validate first; invalid entry must not mutate active configuration
    std::string spec = strTrim(sEditBuf);
    std::vector<NetLine> out;
    std::string err;

    bool ok = false;
    if (sEditField == 10 || sEditField == 11) {
        int h = 0;
        if (dhcpParseHost(pi, spec, h, err)) {
            if (sEditField == 10) pool.startHost = h; else pool.endHost = h;
            if (pool.startHost > pool.endHost) err = "Начало диапазона больше конца.";
            else {
                ok = true;
                out.push_back({fmt("Пул %s: диапазон %s.", sp.name.c_str(), dhcpRangeText(sp.ip, sp.mask, pool).c_str()), NC_GREEN});
            }
        }
    } else if (sEditField == 12) {
        if (spec == "auto" || spec == "none" || spec == "-" || spec == "0") {
            pool.gw = 0; ok = true;
            out.push_back({fmt("Пул %s: шлюз — адрес интерфейса (%s).", sp.name.c_str(), ipStr(sp.ip).c_str()), NC_GREEN});
        } else {
            uint32_t gw = 0;
            if (!parseIpv4(spec, gw) || gw == 0) err = "Неверный IP шлюза. Пример: 192.168.10.1 (или auto).";
            else if (!inSubnet(sp.ip, sp.mask, gw) || !isUsableHost(gw,sp.mask))
                err = fmt("Шлюз %s вне подсети интерфейса %s.", spec.c_str(), sp.name.c_str());
            else { pool.gw = gw; ok = true; out.push_back({fmt("Пул %s: шлюз для клиентов %s.", sp.name.c_str(), ipStr(gw).c_str()), NC_GREEN}); }
        }
    } else if (sEditField == 13) {
        if (spec == "auto" || spec == "none" || spec == "-" || spec == "0") {
            pool.dns = 0; ok = true;
            out.push_back({fmt("Пул %s: DNS — адрес интерфейса (%s).", sp.name.c_str(), ipStr(sp.ip).c_str()), NC_GREEN});
        } else {
            uint32_t d = 0;
            if (!parseIpv4(spec, d) || (d >> 24) == 0 || (d >> 24) == 127 || (d >> 24) >= 224) err = "Неверный IP DNS-сервера. Пример: 192.168.20.10 (или auto).";
            else { pool.dns = d; ok = true; out.push_back({fmt("Пул %s: DNS для клиентов %s.", sp.name.c_str(), ipStr(d).c_str()), NC_GREEN}); }
        }
    } else if (sEditField == 14) {
        bool digits = !spec.empty() && spec.size() <= 6;
        for (char c : spec) if (!isdigit((unsigned char)c)) digits = false;
        int m = digits ? atoi(spec.c_str()) : 0;
        if (m < 1 || m > 525600) err = "Время аренды — целое число минут (1–525600).";
        else { pool.leaseMin = m; ok = true; out.push_back({fmt("Пул %s: аренда %d мин.", sp.name.c_str(), m), NC_GREEN}); }
    }
    if (!ok) {
        sAppOut.clear();
        if (!err.empty()) sAppOut.push_back({err, NC_RED});
        return false;
    }
    dhcpPoolFor(sPanelDev, pi) = std::move(pool);
    dhcpRefreshAll();
    sAppOut = out;
    cancelEdit();
    return true;
}

void submitAppEdit() {
    if (sAppScreen == 2) { submitPoolEdit(); return; }
    int pi = selectedPort();
    if (pi < 0) return;
    std::string spec = strTrim(sEditBuf);
    if (spec.empty()) { cancelEdit(); sAppOut.clear(); return; }
    std::vector<NetLine> out;
    bool ok = (sEditField == 0) ? applyIp(sPanelDev, pi, spec, out) : applyGateway(sPanelDev, pi, spec, out);
    sAppOut = out;
    if (ok) cancelEdit();
}

void openDesktopIcon(int i) {
    if (!panelInteractive() || !localDesktop() || i < 0 || i > 5) return;
    sDesktopSelection = i;
    if (i == 1) { uiPanelSetTab(2); return; }
    if (i == 5) { uiPanelSetTab(0); return; }
    static const int screens[] = {1,0,4,6,5};
    setAppScreen(screens[i]);
}
void updateAppsMouse(const PanelLayout& L, Vector2 mp) {
    int dev = sPanelDev;
    if (dev < 0) return;
    AppLayout A = appsLayout(L, dev);

    if (sAppScreen == 0) {
        if (localDesktop()) {
            for (int i = 0; i < 6; ++i) if (CheckCollisionPointRec(mp, desktopIconRect(L,i))) {
                openDesktopIcon(i); return;
            }
            return;
        }
        int nApps = devIsSwitch(dev) ? 0 : 5;
        for (int i = 0; i < nApps; i++) {
            if (!CheckCollisionPointRec(mp, appCardRect(L, i))) continue;
            if (i == 1) { uiPanelSetTab(2); return; }
            int screen = 5;
            if (devIsRouter(dev)) screen = (i == 0) ? 2 : (i == 2 ? 4 : (i == 3 ? 6 : 5));
            else                  screen = (i == 0) ? 1 : (i == 2 ? 4 : (i == 3 ? 6 : 5));
            setAppScreen(screen);
            return;
        }
        return;
    }
    if (CheckCollisionPointRec(mp, A.back)) { setAppScreen(0); return; }

    if (sAppScreen == 1) {
        for (int i = 0; i < A.nIfaces; i++) {
            if (CheckCollisionPointRec(mp, A.ifaceBtn[i])) {
                sAppIf = i; cancelEdit(); sAppOut.clear();
                return;
            }
        }
        int pi = selectedPort();
        if (pi < 0) return;
        Port& p = gPorts[pi];
        if (CheckCollisionPointRec(mp, A.btnManual)) {
            cancelEdit();
            if (p.dhcp) { std::vector<NetLine> out; applyDhcp(dev, pi, false, out); sAppOut = out; }
            return;
        }
        if (CheckCollisionPointRec(mp, A.btnAuto)) {
            cancelEdit();
            if (!p.dhcp) { std::vector<NetLine> out; applyDhcp(dev, pi, true, out); sAppOut = out; }
            return;
        }
        if (!p.dhcp) {
            if (CheckCollisionPointRec(mp, A.fieldIp)) { sEditField = 0; sEditBuf.clear(); sAppOut.clear(); return; }
            if (CheckCollisionPointRec(mp, A.fieldGw)) { sEditField = 1; sEditBuf.clear(); sAppOut.clear(); return; }
        } else if (CheckCollisionPointRec(mp, A.btnRenew)) {
            dhcpRefreshAll();
            Port& q = gPorts[pi];
            sAppOut.clear();
            if (q.dhcp && q.ip)
                sAppOut.push_back({fmt("Аренда активна: %s, шлюз %s, DNS %s.", ipStrCidr(q.ip, q.mask).c_str(), ipStr(q.gw).c_str(), ipStr(gDevs[dev].dns).c_str()), NC_GREEN});
            else {
                sAppOut.push_back({"DHCP-сервер недоступен — адрес не получен.", NC_AMBER});
                sAppOut.push_back({"Проверь кабель до SW-1/маршрут VLAN и что R-1 раздаёт адреса (dhcp on).", NC_DIM});
            }
        }
        return;
    }
    if (sAppScreen == 2) {
        for (int i = 0; i < A.nDhcpTabs; i++) {
            if (CheckCollisionPointRec(mp, A.dhcpTabs[i])) { sDhcpIf = i; cancelEdit(); sAppOut.clear(); return; }
        }
        if (CheckCollisionPointRec(mp, A.btnDhcp)) {
            std::vector<NetLine> out;
            setDhcpServer(dev, !gDevs[dev].dhcpServer, out);
            sAppOut = out;
            return;
        }
        int pi = selectedDhcpIface();
        if (pi < 0) return;
        const Port& sp = gPorts[pi];
        DhcpPool& pool = dhcpPoolFor(dev, pi);
        if (CheckCollisionPointRec(mp, A.btnPoolReset)) {
            dhcpResetPool(dev, pi);
            dhcpRefreshAll();
            cancelEdit();
            sAppOut.clear();
            sAppOut.push_back({fmt("Пул %s сброшен: .100–.199, шлюз и DNS — %s, аренда 1440 мин.", sp.name.c_str(), ipStr(sp.ip).c_str()), NC_GREEN});
            return;
        }
        struct FieldHit { Rectangle r; int id; };
        const FieldHit hits[5] = {{A.poolStart, 10}, {A.poolEnd, 11}, {A.poolLease, 14}, {A.poolGw, 12}, {A.poolDns, 13}};
        for (const FieldHit& h : hits) {
            if (!CheckCollisionPointRec(mp, h.r)) continue;
            sEditField = h.id; sAppOut.clear();
            if (h.id == 10) sEditBuf = std::to_string(pool.startHost);
            else if (h.id == 11) sEditBuf = std::to_string(pool.endHost);
            else if (h.id == 14) sEditBuf = std::to_string(pool.leaseMin);
            else if (h.id == 12) sEditBuf = pool.gw ? ipStr(pool.gw) : "auto";
            else if (h.id == 13) sEditBuf = pool.dns ? ipStr(pool.dns) : "auto";
            return;
        }
        return;
    }
    if (sAppScreen == 5) {
        // Refresh retries connectivity immediately instead of waiting for the periodic check.
        const Rectangle refresh{L.body.x + L.body.width - 128, L.body.y + 90, 94, 24};
        if (CheckCollisionPointRec(mp,refresh)) webCheckedAt=-10.0;
        return;
    }
    if (sAppScreen == 6) {
        for (int i = 0; i < (int)ticketsAll().size() && i < 8; i++)
            if (CheckCollisionPointRec(mp, A.ticketRow[i])) { sTicketSel = i; return; }
    }
}
}  // namespace

// ═══════════════════════════ ОКНО УСТРОЙСТВА: ОБНОВЛЕНИЕ ═══════════════════════════
void uiUpdatePanel() {
    if (!sPanelOpen) return;
    refreshPanelSignal();
    if (!panelInteractive()) {
        const auto L = panelLayout(GetScreenWidth()/panelScale(), GetScreenHeight()/panelScale());
        if (IsKeyPressed(KEY_ESCAPE) || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            CheckCollisionPointRec(panelMouse(), L.close))) uiClosePanel();
        else drainChars();
        return;
    }
    const float W = GetScreenWidth()/panelScale(), H = GetScreenHeight()/panelScale();
    PanelLayout L = panelLayout(W, H);
    Vector2 mp = panelMouse();

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mp, L.close)) { uiClosePanel(); return; }
        bool tabHit = false;
        for (int i = 0; i < 3; i++)
            if (CheckCollisionPointRec(mp, L.tabs[i])) { uiPanelSetTab(i); tabHit = true; break; }
        if (!tabHit && sPanelTab == 1) {
            updateAppsMouse(L, mp);
            if (!sPanelOpen) return;
        }
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (sPanelTab == 1 && sEditField >= 0) { cancelEdit(); return; }
        if (sPanelTab == 1 && sAppScreen != 0) { setAppScreen(0); return; }
        if (localDesktop() && sPanelTab != 1) { uiPanelSetTab(1); setAppScreen(0); return; }
        uiClosePanel();
        return;
    }
    if (IsKeyPressed(KEY_TAB)) {
        uiPanelSetTab((sPanelTab + 1) % 3);
        return;
    }

    if (localDesktop() && sPanelTab == 1 && sAppScreen == 0) {
        for (int i = 0; i < 6; ++i) if (IsKeyPressed(KEY_ONE + i)) { openDesktopIcon(i); return; }
        if (IsKeyPressed(KEY_LEFT)) sDesktopSelection = (sDesktopSelection + 5) % 6;
        if (IsKeyPressed(KEY_RIGHT)) sDesktopSelection = (sDesktopSelection + 1) % 6;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_DOWN)) sDesktopSelection = (sDesktopSelection + 3) % 6;
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) openDesktopIcon(sDesktopSelection);
        drainChars();
        return;
    }
    if (sPanelTab == 2) {
        int wheel = (int)GetMouseWheelMove();
        if (wheel > 0) sTermScroll += 3;
        else if (wheel < 0) sTermScroll -= 3;
        if (IsKeyPressed(KEY_PAGE_UP)) sTermScroll += 6;
        if (IsKeyPressed(KEY_PAGE_DOWN)) sTermScroll -= 6;

        textHistoryTick(sInput, sHist, sHistPos);
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
            std::string cmd = strTrim(sInput);
            sInput.clear();
            sHistPos = -1;
            if (!cmd.empty()) {
                if (sHist.empty() || sHist.back() != cmd) sHist.push_back(cmd);
                uiPanelExecute(cmd);
                if (!sPanelOpen) return;
            } else {
                termPush({strTrim(cliPrompt(sPanelDev)), NC_WHITE});
                sTermScroll = 0;
            }
        }
    } else if (sPanelTab == 1) {
        if ((sAppScreen == 1 || sAppScreen == 2) && sEditField >= 0) {
            textEditTick(sEditBuf, 48);
            if (IsKeyPressed(KEY_BACKSPACE) && !sEditBuf.empty()) sEditBuf.pop_back();
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) submitAppEdit();
        } else {
            drainChars();
        }
    } else {
        drainChars();
    }
    clampTermScroll();
}

// ═══════════════════════════ ОКНО УСТРОЙСТВА: ОТРИСОВКА ═══════════════════════════
namespace {
std::string vlanListShort(const std::vector<int>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++) { if (i) s += ","; s += fmt("%d", v[i]); }
    return s;
}
void DrawDeviceOverview(const DeviceInfo& D, const PanelLayout& L) {
    float bx = L.body.x + 18, by = L.body.y + 16;
    float bw = L.body.width - 36;
    float tipY = L.body.y + L.body.height - 30;

    DrawStr(gFontBold, 14, "СЕТЕВЫЕ ИНТЕРФЕЙСЫ", bx, by, {136, 156, 182, 255});
    float y = by + 30;

    bool compact = (int)D.ports.size() > 4;   // свитч — компактные строки
    bool client = devIsEndDevice(gDevs.size() > 0 ? (int)(&D - gDevs.data()) : -1);
    for (int pi : D.ports) {
        const Port& p = gPorts[pi];
        bool linked = portHasCable(pi);
        std::string linkTxt = portCableText(pi);

        if (compact) {
            Rectangle row = {bx, y, bw, 30};
            DrawRectangleRounded(row, 0.25f, 6, linked ? Color{20, 27, 40, 255} : Color{16, 21, 31, 255});
            DrawRectangleRoundedLinesEx(row, 0.25f, 6, 1.0f, linked ? Color{46, 60, 82, 255} : Color{32, 42, 58, 255});
            DrawStr(gFontMono, 15, p.name, bx + 14, y + 5, linked ? NC_CYAN : NC_DIM);
            DrawCircle((int)(bx + 86), (int)(y + 15), 4.5f, linked ? Color{96, 240, 150, 255} : Color{72, 82, 98, 255});
            if (devIsSwitch(p.dev) && p.parent < 0) {
                std::string sw = p.trunk ? fmt("trunk native %d allowed %s", p.nativeVlan,
                                               p.trunkAllowed.empty() ? "all" : vlanListShort(p.trunkAllowed).c_str())
                                         : fmt("access vlan %d", p.accessVlan);
                linkTxt += "  ·  " + sw;
            }
            if (p.ip) linkTxt += fmt("  ·  %s", ipStrCidr(p.ip, p.mask).c_str());
            DrawStr(gFontReg, 13, linkTxt, bx + 102, y + 7, linked ? NC_WHITE : NC_DIM);
            std::string st = linked ? "линк есть" : "нет линка";
            DrawStr(gFontMono, 12, st, bx + bw - 90, y + 7, linked ? NC_GREEN : Color{104, 118, 138, 255});
            y += 34;
        } else {
            float ch = 80.0f;
            Rectangle card = {bx, y, bw, ch};
            DrawRectangleRounded(card, 0.16f, 6, linked ? Color{20, 27, 40, 255} : Color{16, 21, 31, 255});
            DrawRectangleRoundedLinesEx(card, 0.16f, 6, 1.2f, linked ? Color{46, 62, 86, 255} : Color{32, 42, 58, 255});
            // строка 1: имя интерфейса + состояние кабеля + режим
            DrawStr(gFontBold, 18, p.name, bx + 16, y + 8, p.ip ? NC_CYAN : NC_WHITE);
            float nw = MeasureStr(gFontBold, 18, p.name).x;
            DrawStr(gFontReg, 15, linkTxt, bx + 16 + nw + 18, y + 11, linked ? Color{196, 214, 232, 255} : NC_AMBER);
            if (client) {
                std::string mode = p.dhcp ? (p.ip ? "режим: авто (DHCP)" : "режим: авто (нет адреса)") : "режим: вручную";
                Color mc = p.dhcp ? (p.ip ? NC_GREEN : NC_AMBER) : Color{150, 170, 196, 255};
                float mw = MeasureStr(gFontMono, 13, mode).x;
                DrawStr(gFontMono, 13, mode, bx + bw - 18 - mw, y + 12, mc);
            }
            // строка 2: IP / шлюз — с честным статусом, если кабеля нет
            if (p.ip) {
                std::string gw = p.gw ? ipStr(p.gw) : std::string("не задан");
                if (linked) {
                    DrawStr(gFontMono, 15, fmt("IP %s", ipStrCidr(p.ip, p.mask).c_str()), bx + 16, y + 36, NC_GREEN);
                    DrawStr(gFontMono, 15, fmt("шлюз %s", gw.c_str()), bx + 250, y + 36, p.gw ? NC_GREEN : NC_AMBER);
                } else {
                    DrawStr(gFontMono, 15, fmt("IP настроен %s, но не активен — нет кабеля", ipStrCidr(p.ip, p.mask).c_str()),
                            bx + 16, y + 36, NC_AMBER);
                    DrawStr(gFontMono, 15, fmt("шлюз %s", gw.c_str()), bx + 560, y + 36, Color{150, 164, 184, 255});
                }
            } else if (p.dhcp) {
                DrawStr(gFontReg, 15, "IP не получен — DHCP-сервер недоступен или нет кабеля", bx + 16, y + 36, NC_AMBER);
            } else {
                DrawStr(gFontReg, 15, fmt("IP не назначен — в терминале: ip set %s <ip>/<prefix>", p.name.c_str()), bx + 16, y + 36, NC_AMBER);
            }
            // строка 3: MAC
            DrawStr(gFontMono, 12, fmt("MAC %s", p.mac.c_str()), bx + 16, y + 59, {122, 140, 164, 255});
            y += ch + 8;
        }
    }

    std::string tip = (D.kind == "switch")
        ? "L2-коммутатор с VLAN/trunk. Терминал (Tab): enable → configure terminal → vlan / interface switchport"
        : (D.kind == "router")
        ? "Приложения: DHCP-пулы, журнал, заявки, веб-панель · Терминал: enable → configure terminal → ip route / interface"
        : "Приложения: сетевые настройки, журнал DHCP, заявки, веб-браузер и терминал: ipconfig / ping / nslookup";
    if (y + 8 < tipY) DrawStr(gFontReg, 13, tip, bx, tipY, {118, 140, 166, 240});
}

void DrawAppCard(const PanelLayout& L, int idx, const std::string& badge, const std::string& title,
                 const std::string& sub, Color accent) {
    Rectangle r = appCardRect(L, idx);
    Vector2 mp = panelMouse();
    bool hov = CheckCollisionPointRec(mp, r);
    DrawRectangleRounded(r, 0.18f, 8, hov ? Color{22, 32, 48, 255} : Color{16, 22, 34, 255});
    DrawRectangleRoundedLinesEx(r, 0.18f, 8, hov ? 1.8f : 1.2f, hov ? Color{110, 230, 255, 255} : Color{44, 58, 82, 230});
    Rectangle ic = {r.x + 14, r.y + 11, 44, 44};
    DrawRectangleRounded(ic, 0.3f, 8, Shade(accent, 0.24f));
    DrawRectangleRoundedLinesEx(ic, 0.3f, 8, 1.2f, ColorAlpha(accent, 200));
    DrawStrCentered(gFontMono, 11, badge, ic.x + ic.width * 0.5f, ic.y + ic.height * 0.5f, accent);
    DrawStr(gFontBold, 18, title, r.x + 72, r.y + 8, {236, 244, 252, 255});
    DrawStr(gFontReg, 13, sub, r.x + 72, r.y + 35, {156, 174, 198, 255});
    const char* open = "открыть →";
    float ow = MeasureStr(gFontReg, 13, open).x;
    DrawStr(gFontReg, 13, open, r.x + r.width - 18 - ow, r.y + 24, hov ? NC_CYAN : Color{118, 140, 166, 235});
}

void DrawDesktopHome(const PanelLayout& L, int dev) {
    const auto& d = gDevs[dev];
    const Rectangle b = L.body;
    DrawRectangleGradientV((int)b.x,(int)b.y,(int)b.width,(int)b.height,
                           {27,56,75,255},{9,23,37,255});
    // A simple custom wallpaper, not an operating-system screenshot.
    DrawTriangle({b.x+b.width*.64f,b.y},{b.x+b.width,b.y+b.height*.58f},
                 {b.x+b.width,b.y},{25,72,81,120});
    DrawTriangle({b.x,b.y+b.height},{b.x+b.width*.44f,b.y+b.height},
                 {b.x,b.y+b.height*.24f},{20,64,78,100});
    DrawStr(gFontBold,20,"Рабочий стол",b.x+20,b.y+12,NC_WHITE);
    DrawStr(gFontReg,14,d.hostname+"  •  SYSADMIN-OS",b.x+200,b.y+16,NC_DIM);
    static const char* names[] = {"Настройки сети","Терминал","Журнал DHCP","Заявки","Веб-панель R-1","О компьютере"};
    static const char* glyphs[] = {"NET",">_","LOG","TKT","WEB","SYS"};
    static const char* hints[] = {"IPv4 / DHCP","Локальные команды","Аренды и события","Работа офиса","Виртуальный браузер","Комплектующие и статус"};
    static const Color colors[] = {NC_GREEN,NC_CYAN,NC_VIOL,NC_AMBER,NC_CYAN,NC_WHITE};
    const Vector2 mp = panelMouse();
    for (int i=0;i<6;++i) {
        const Rectangle r = desktopIconRect(L,i);
        const bool selected=i==sDesktopSelection, hover=CheckCollisionPointRec(mp,r);
        DrawRectangleRounded(r,.10f,8,selected?Color{29,65,84,255}:hover?Color{23,48,66,247}:Color{17,35,49,225});
        DrawRectangleRoundedLinesEx(r,.10f,8,selected?2.f:1.f,selected?NC_CYAN:Color{60,92,112,215});
        const float cx=r.x+r.width*.5f;
        const Rectangle ic={cx-24.f,r.y+13,48,40};
        DrawRectangleRounded(ic,.30f,8,Shade(colors[i],.25f));
        DrawRectangleRoundedLinesEx(ic,.30f,8,1.3f,colors[i]);
        DrawStrCentered(gFontMono,15,glyphs[i],cx,ic.y+20,colors[i]);
        DrawStrCentered(gFontBold,16,names[i],cx,r.y+70,NC_WHITE);
        DrawStrCentered(gFontReg,12,hints[i],cx,r.y+92,NC_DIM);
        DrawStr(gFontMono,13,std::to_string(i+1),r.x+10,r.y+10,NC_DIM);
    }
    const float y=b.y+b.height-32;
    DrawRectangleRec({b.x,y,b.width,32},{8,20,30,255});
    bool linked=false; for (int pi:d.ports) if (portHasCable(pi)) linked=true;
    DrawCircle((int)(b.x+18),(int)(y+16),4.f,linked?NC_GREEN:NC_AMBER);
    DrawStr(gFontReg,13,linked?"Ethernet: линк есть":"Ethernet: нет линка",b.x+31,y+8,NC_WHITE);
    DrawStrCentered(gFontReg,13,"1–6 / стрелки + Enter · ЛКМ · Esc в офис",b.x+b.width*.60f,y+16,NC_DIM);
}

void DrawAppsList(const PanelLayout& L, int dev) {
    if (localDesktop()) { DrawDesktopHome(L,dev); return; }
    const DeviceInfo& D = gDevs[dev];
    if (devIsSwitch(dev)) {
        float cy = L.body.y + L.body.height * 0.5f - 40;
        DrawStrCentered(gFontBold, 20, "Приложений нет", L.body.x + L.body.width * 0.5f, cy, {190, 206, 226, 255});
        DrawStrCentered(gFontReg, 15, "Коммутатор — устройство L2 без операционной системы. VLAN, trunk и access-порты настраиваются в терминале.",
                        L.body.x + L.body.width * 0.5f, cy + 30, {140, 158, 182, 240});
        DrawStrCentered(gFontMono, 14, "enable → configure terminal → vlan 20 · interface p1 → switchport ...", L.body.x + L.body.width * 0.5f, cy + 60, NC_CYAN);
        DrawStrCentered(gFontMono, 14, "Показать: show vlan brief · show interfaces trunk · show running-config", L.body.x + L.body.width * 0.5f, cy + 84, NC_DIM);
        return;
    }
    int done = ticketsDoneCount(), total = (int)ticketsAll().size();
    std::string ticketsSub = fmt("выполнено %d из %d · заявки офиса и подсказки", done, total);
    std::string webSub = "R-1 · требуется сетевая связь с адресом lan1";
    std::string logSub = devIsRouter(dev)
        ? "события DHCP-сервера и выданные аренды"
        : "события DHCP-клиента: получение и потеря аренды";
    if (devIsRouter(dev)) {
        std::string dhcpSub = D.dhcpServer
            ? "включён · настраиваемые пулы: диапазон, шлюз, DNS, аренда"
            : "выключен · включи, чтобы компьютеры получали адреса автоматически";
        DrawAppCard(L, 0, "DHCP", "DHCP-сервер", dhcpSub, D.dhcpServer ? NC_GREEN : NC_AMBER);
        DrawAppCard(L, 1, "CLI", "Терминал", "enable → configure terminal → ip dhcp pool · ip route · interface", NC_CYAN);
    } else {
        std::string sub;
        for (int pi : D.ports) {
            const Port& p = gPorts[pi];
            if (!sub.empty()) sub += "   ·   ";
            if (p.ip) sub += p.name + ": " + (p.dhcp ? "авто " : "вручную ") + ipStrCidr(p.ip, p.mask);
            else sub += p.name + ": " + (p.dhcp ? "авто, нет адреса" : "нет IP");
        }
        DrawAppCard(L, 0, "NET", "Сетевые настройки", sub, NC_GREEN);
        DrawAppCard(L, 1, "CLI", "Терминал ПК", "ipconfig · ip set · ping · nslookup", NC_CYAN);
    }
    DrawAppCard(L, 2, "LOG", "Журнал DHCP", logSub, NC_VIOL);
    DrawAppCard(L, 3, "TKT", "Заявки", ticketsSub, done == total ? NC_GREEN : NC_AMBER);
    DrawAppCard(L, 4, "WEB", "Веб-панель R-1", webSub, NC_CYAN);
}

void DrawNetworkApp(const PanelLayout& L, int dev, const AppLayout& A) {
    const DeviceInfo& D = gDevs[dev];
    Vector2 mp = panelMouse();
    if (D.ports.empty()) return;
    if (sAppIf < 0 || sAppIf >= (int)D.ports.size()) sAppIf = 0;
    int pi = D.ports[sAppIf];
    const Port& p = gPorts[pi];
    const float bx = L.body.x + 20, bw = L.body.width - 40;

    // вкладки интерфейсов
    for (int i = 0; i < A.nIfaces; i++) {
        const Port& q = gPorts[D.ports[i]];
        bool sel = (i == sAppIf), hov = CheckCollisionPointRec(mp, A.ifaceBtn[i]);
        Color bg = sel ? Color{22, 56, 78, 255} : (hov ? Color{22, 30, 46, 255} : Color{16, 22, 34, 255});
        Color bd = sel ? Color{110, 230, 255, 255} : Color{48, 62, 84, 230};
        DrawRectangleRounded(A.ifaceBtn[i], 0.35f, 8, bg);
        DrawRectangleRoundedLinesEx(A.ifaceBtn[i], 0.35f, 8, sel ? 1.8f : 1.1f, bd);
        bool tabLinked = portHasCable(D.ports[i]);
        DrawCircle((int)(A.ifaceBtn[i].x + 18), (int)(A.ifaceBtn[i].y + 18), 5.0f,
                   tabLinked ? Color{96, 240, 150, 255} : Color{92, 100, 116, 255});
        DrawStr(gFontBold, 15, q.name, A.ifaceBtn[i].x + 32, A.ifaceBtn[i].y + 9, sel ? NC_CYAN : NC_WHITE);
        std::string txt = q.parent >= 0 ? fmt("dot1Q %d · %s", q.dot1q, tabLinked ? "линк есть" : "нет линка")
                         : (q.link >= 0 ? fmt("→ %s · %s", gDevs[gPorts[q.link].dev].label.c_str(), gPorts[q.link].name.c_str())
                                        : std::string("нет кабеля"));
        DrawStr(gFontReg, 13, txt, A.ifaceBtn[i].x + 86, A.ifaceBtn[i].y + 11, tabLinked ? Color{178, 196, 216, 255} : Color{236, 168, 120, 255});
    }

    // кнопки режима
    auto modeBtn = [&](Rectangle r, const char* label, bool active, Color activeBg, Color activeBd, Color activeTx) {
        bool hov = CheckCollisionPointRec(mp, r);
        Color bg = active ? activeBg : (hov ? Color{24, 34, 52, 255} : Color{16, 22, 34, 255});
        Color bd = active ? activeBd : (hov ? Color{100, 140, 190, 255} : Color{52, 66, 90, 230});
        Color tx = active ? activeTx : (hov ? NC_WHITE : Color{160, 176, 200, 255});
        DrawRectangleRounded(r, 0.32f, 8, bg);
        DrawRectangleRoundedLinesEx(r, 0.32f, 8, active ? 1.8f : 1.1f, bd);
        DrawStrCentered(gFontBold, 15, label, r.x + r.width * 0.5f, r.y + r.height * 0.5f, tx);
    };
    modeBtn(A.btnManual, "Вручную", !p.dhcp, {22, 56, 86, 255}, {110, 230, 255, 255}, {206, 244, 255, 255});
    modeBtn(A.btnAuto, "Автоматически (DHCP)", p.dhcp, {22, 66, 52, 255}, {110, 240, 170, 255}, {196, 255, 222, 255});

    if (!p.dhcp) {
        auto field = [&](Rectangle r, const char* label, const std::string& val, Color valCol, int fieldId) {
            bool editing = (sEditField == fieldId);
            bool hov = CheckCollisionPointRec(mp, r);
            Color bg = editing ? Color{14, 30, 46, 255} : (hov ? Color{20, 28, 44, 255} : Color{14, 19, 30, 255});
            Color bd = editing ? Color{110, 230, 255, 255} : (hov ? Color{90, 120, 160, 255} : Color{44, 58, 82, 230});
            DrawRectangleRounded(r, 0.2f, 8, bg);
            DrawRectangleRoundedLinesEx(r, 0.2f, 8, editing ? 1.8f : 1.2f, bd);
            DrawStr(gFontReg, 13, label, r.x + 14, r.y + 9, {128, 148, 176, 255});
            std::string shown = editing ? sEditBuf : val;
            Color tc = editing ? NC_WHITE : valCol;
            if (editing && sEditBuf.empty()) {
                tc = {110, 128, 152, 255};
                shown = (fieldId == 0) ? "например 192.168.10.50/24" : "например 192.168.10.1 или none";
            }
            DrawStr(gFontMono, 18, shown, r.x + 14, r.y + 32, tc);
            if (editing && fmodf((float)gTime, 1.0f) < 0.55f) {
                float cw = MeasureStr(gFontMono, 18, sEditBuf).x;
                DrawRectangle((int)(r.x + 15 + cw), (int)(r.y + 35), 2, 18, NC_CYAN);
            }
        };
        field(A.fieldIp, "IP-АДРЕС / ПРЕФИКС", p.ip ? ipStrCidr(p.ip, p.mask) : std::string("не назначен"), p.ip ? NC_GREEN : NC_AMBER, 0);
        field(A.fieldGw, "ШЛЮЗ ПО УМОЛЧАНИЮ", p.gw ? ipStr(p.gw) : std::string("не задан"), p.gw ? NC_GREEN : Color{170, 186, 208, 255}, 1);

        if (sEditField >= 0) {
            DrawRectangleRounded(A.inputBar, 0.35f, 8, {8, 12, 20, 255});
            DrawRectangleRoundedLinesEx(A.inputBar, 0.35f, 8, 1.2f, {70, 100, 140, 255});
            std::string prompt = fmt("%s %s> ", sEditField == 0 ? "IP" : "ШЛЮЗ", p.name.c_str());
            DrawStr(gFontMono, 15, prompt, A.inputBar.x + 14, A.inputBar.y + 9, NC_GREEN);
            float pw = MeasureStr(gFontMono, 15, prompt).x;
            DrawStr(gFontMono, 15, sEditBuf, A.inputBar.x + 14 + pw, A.inputBar.y + 9, NC_WHITE);
            float iw = MeasureStr(gFontMono, 15, sEditBuf).x;
            if (fmodf((float)gTime, 1.0f) < 0.55f)
                DrawRectangle((int)(A.inputBar.x + 14 + pw + iw + 2), (int)(A.inputBar.y + 11), 2, 16, NC_CYAN);
            const char* hint = "Enter — применить · Esc — отмена";
            float hw = MeasureStr(gFontReg, 13, hint).x;
            DrawStr(gFontReg, 13, hint, A.inputBar.x + A.inputBar.width - hw - 14, A.inputBar.y + 10, {126, 146, 172, 240});
        } else {
            DrawStr(gFontReg, 13, "Клик по полю — редактировать значение · изменения применяются сразу",
                    bx, A.inputBar.y + 10, {120, 140, 166, 240});
        }
    } else {
        Rectangle info = {bx, A.fieldY, bw, 100};
        DrawRectangleRounded(info, 0.12f, 8, {14, 22, 32, 255});
        DrawRectangleRoundedLinesEx(info, 0.12f, 8, 1.2f, {46, 70, 86, 235});
        DrawStr(gFontReg, 14, "РЕЖИМ: АВТОМАТИЧЕСКИ (DHCP)", bx + 18, A.fieldY + 13, {128, 220, 190, 255});
        if (p.ip) {
            DrawStr(gFontMono, 18, fmt("Аренда: %s   шлюз %s", ipStrCidr(p.ip, p.mask).c_str(), p.gw ? ipStr(p.gw).c_str() : "не задан"),
                    bx + 18, A.fieldY + 40, NC_GREEN);
            DrawStr(gFontReg, 14, "Адрес выдан DHCP-сервером R-1. Переключи на «Вручную», чтобы изменить его самостоятельно.",
                    bx + 18, A.fieldY + 68, {154, 172, 196, 240});
        } else {
            DrawStr(gFontReg, 16, "Адрес не получен: DHCP-сервер недоступен или кабель не подключён.", bx + 18, A.fieldY + 40, NC_AMBER);
            DrawStr(gFontReg, 14, "Проверь кабель до SW-1 и что R-1 подключён к сети с включённым DHCP (Приложения → DHCP-сервер).",
                    bx + 18, A.fieldY + 68, {154, 172, 196, 240});
        }
        bool hov = CheckCollisionPointRec(mp, A.btnRenew);
        DrawRectangleRounded(A.btnRenew, 0.35f, 8, hov ? Color{26, 40, 60, 255} : Color{16, 24, 38, 255});
        DrawRectangleRoundedLinesEx(A.btnRenew, 0.35f, 8, 1.2f, hov ? Color{110, 230, 255, 255} : Color{56, 74, 100, 235});
        DrawStrCentered(gFontBold, 14, "Запросить адрес снова", A.btnRenew.x + A.btnRenew.width * 0.5f,
                        A.btnRenew.y + A.btnRenew.height * 0.5f, hov ? NC_WHITE : Color{180, 198, 220, 255});
    }

    // статус последней операции
    for (int i = 0; i < (int)sAppOut.size() && i < 2; i++) {
        if (sAppOut[i].text.empty()) continue;
        DrawStr(gFontReg, 14, sAppOut[i].text, bx, A.statusY + i * 21, sAppOut[i].color);
    }
    if (!p.dhcp && p.ip && !portHasCable(pi)) {
        DrawStr(gFontReg, 14, "Внимание: кабеля нет — адрес настроен, но не активен и в сети не виден.", bx, A.statusY + 46, NC_AMBER);
    }
    // журнал DHCP-клиента
    float ly = A.statusY + 74;
    DrawStr(gFontBold, 13, "ЖУРНАЛ DHCP-КЛИЕНТА", bx, ly, {136, 156, 182, 255});
    const std::vector<std::string>& lg = D.leaseLog;
    if (lg.empty()) {
        DrawStr(gFontReg, 13, "событий DHCP пока нет", bx + 2, ly + 20, NC_DIM);
    } else {
        size_t from = lg.size() > 3 ? lg.size() - 3 : 0;
        int row = 0;
        for (size_t i = from; i < lg.size(); i++, row++)
            DrawStr(gFontMono, 12, lg[i], bx + 2, ly + 20 + row * 19, Color{170, 192, 214, 255});
    }
}

void drawPoolField(Rectangle r, const char* label, const std::string& val, Color valCol,
                   bool editing, const char* placeholder, bool hov) {
    Color bg = editing ? Color{14, 30, 46, 255} : (hov ? Color{20, 28, 44, 255} : Color{14, 19, 30, 255});
    Color bd = editing ? Color{110, 230, 255, 255} : (hov ? Color{90, 120, 160, 255} : Color{44, 58, 82, 230});
    DrawRectangleRounded(r, 0.2f, 8, bg);
    DrawRectangleRoundedLinesEx(r, 0.2f, 8, editing ? 1.8f : 1.2f, bd);
    DrawStr(gFontReg, 12, label, r.x + 12, r.y + 7, {128, 148, 176, 255});
    std::string shown = editing ? sEditBuf : val;
    Color tc = editing ? NC_WHITE : valCol;
    if (editing && sEditBuf.empty()) { tc = {110, 128, 152, 255}; shown = placeholder; }
    DrawStr(gFontMono, 16, shown, r.x + 12, r.y + 26, tc);
    if (editing && fmodf((float)gTime, 1.0f) < 0.55f) {
        float cw = MeasureStr(gFontMono, 16, sEditBuf).x;
        DrawRectangle((int)(r.x + 13 + cw), (int)(r.y + 29), 2, 16, NC_CYAN);
    }
}

void DrawDhcpApp(const PanelLayout& L, int dev, const AppLayout& A) {
    Vector2 mp = panelMouse();
    const float bx = L.body.x + 20;
    bool on = gDevs[dev].dhcpServer;

    // вкладки LAN-интерфейсов (пулов)
    for (int i = 0; i < A.nDhcpTabs && i < 8; i++) {
        bool sel = (i == sDhcpIf), hov = CheckCollisionPointRec(mp, A.dhcpTabs[i]);
        Color bg = sel ? Color{22, 56, 78, 255} : (hov ? Color{22, 30, 46, 255} : Color{16, 22, 34, 255});
        Color bd = sel ? Color{110, 230, 255, 255} : Color{48, 62, 84, 230};
        DrawRectangleRounded(A.dhcpTabs[i], 0.32f, 8, bg);
        DrawRectangleRoundedLinesEx(A.dhcpTabs[i], 0.32f, 8, sel ? 1.8f : 1.1f, bd);
        // имя выбранного интерфейса
        int k = 0; std::string nm = "?";
        for (int pi : gDevs[dev].ports) {
            const Port& p = gPorts[pi];
            if (!p.ip || !p.mask || p.gw || p.dhcp || ipPrefix(p.mask) > 30) continue;
            if (k++ == i) { nm = p.name; break; }
        }
        DrawStrCentered(gFontBold, 14, nm, A.dhcpTabs[i].x + A.dhcpTabs[i].width * 0.5f,
                        A.dhcpTabs[i].y + A.dhcpTabs[i].height * 0.5f, sel ? NC_CYAN : NC_WHITE);
    }

    // кнопка включения сервера
    bool hov = CheckCollisionPointRec(mp, A.btnDhcp);
    Color bg = on ? (hov ? Color{26, 84, 64, 255} : Color{20, 64, 50, 255}) : (hov ? Color{78, 36, 38, 255} : Color{56, 28, 32, 255});
    Color bd = on ? Color{110, 240, 170, 255} : Color{255, 130, 120, 230};
    DrawRectangleRounded(A.btnDhcp, 0.3f, 8, bg);
    DrawRectangleRoundedLinesEx(A.btnDhcp, 0.3f, 8, 1.8f, bd);
    DrawStrCentered(gFontBold, 15, on ? "DHCP-сервер: ВКЛЮЧЁН" : "DHCP-сервер: ВЫКЛЮЧЕН",
                    A.btnDhcp.x + A.btnDhcp.width * 0.5f, A.btnDhcp.y + A.btnDhcp.height * 0.5f,
                    on ? Color{196, 255, 222, 255} : Color{255, 196, 190, 255});
    DrawStr(gFontReg, 13, on ? "клик — выключить" : "клик — включить", A.btnDhcp.x + A.btnDhcp.width + 16, A.btnDhcp.y + 11, NC_DIM);
    if (A.nDhcpTabs == 0) {
        DrawStr(gFontReg, 14, "Нет LAN-интерфейсов с IP-адресом для пула (нужен интерфейс без шлюза).", bx, A.poolGw.y, NC_DIM);
        return;
    }

    int pi = selectedDhcpIface();
    if (pi < 0) return;
    const Port& sp = gPorts[pi];
    DhcpPool pool;
    if (const DhcpPool* pp = dhcpFindPool(dev, pi)) pool = *pp;
    uint32_t net = sp.ip & sp.mask;
    int lastHost = std::max(1, std::min(254, (int)(~sp.mask & 0xFFFFFFFFu) - 1));
    int hs = std::max(1, std::min(pool.startHost, lastHost));
    int he = std::max(hs, std::min(pool.endHost, lastHost));

    DrawStr(gFontBold, 13, fmt("ПУЛ %s · сеть %s · %s", sp.name.c_str(), ipStrCidr(net, sp.mask).c_str(),
                               dhcpPoolHasChanges(dev, pi) ? "ИЗМЕНЁН ВРУЧНУЮ" : "ПО УМОЛЧАНИЮ"),
           bx, A.poolStart.y - 21, dhcpPoolHasChanges(dev, pi) ? NC_CYAN : Color{136, 156, 182, 255});

    drawPoolField(A.poolStart, "ДИАПАЗОН · НАЧАЛО", ipStr(net | (uint32_t)hs),
                  hs != 100 || dhcpPoolHasChanges(dev, pi) ? NC_GREEN : NC_WHITE,
                  sEditField == 10, "номер хоста или IP", CheckCollisionPointRec(mp, A.poolStart));
    drawPoolField(A.poolEnd, "ДИАПАЗОН · КОНЕЦ", ipStr(net | (uint32_t)he),
                  he != 199 || dhcpPoolHasChanges(dev, pi) ? NC_GREEN : NC_WHITE,
                  sEditField == 11, "номер хоста или IP", CheckCollisionPointRec(mp, A.poolEnd));
    drawPoolField(A.poolLease, "АРЕНДА, МИН", std::to_string(pool.leaseMin),
                  pool.leaseMin != 1440 ? NC_GREEN : NC_WHITE,
                  sEditField == 14, "минуты (1440)", CheckCollisionPointRec(mp, A.poolLease));
    drawPoolField(A.poolGw, "ШЛЮЗ (DEFAULT-ROUTER)",
                  pool.gw ? ipStr(pool.gw) : fmt("авто · %s", ipStr(sp.ip).c_str()),
                  pool.gw ? NC_GREEN : Color{170, 186, 208, 255},
                  sEditField == 12, "IP или auto", CheckCollisionPointRec(mp, A.poolGw));
    drawPoolField(A.poolDns, "DNS-СЕРВЕР ДЛЯ КЛИЕНТОВ",
                  pool.dns ? ipStr(pool.dns) : fmt("авто · %s", ipStr(sp.ip).c_str()),
                  pool.dns ? NC_GREEN : Color{170, 186, 208, 255},
                  sEditField == 13, "IP или auto", CheckCollisionPointRec(mp, A.poolDns));

    bool rHov = CheckCollisionPointRec(mp, A.btnPoolReset);
    DrawRectangleRounded(A.btnPoolReset, 0.22f, 8, rHov ? Color{44, 32, 30, 255} : Color{22, 26, 36, 255});
    DrawRectangleRoundedLinesEx(A.btnPoolReset, 0.22f, 8, 1.2f, rHov ? Color{255, 170, 120, 255} : Color{70, 84, 108, 230});
    DrawStrCentered(gFontBold, 14, "Сбросить пул", A.btnPoolReset.x + A.btnPoolReset.width * 0.5f,
                    A.btnPoolReset.y + 19, rHov ? Color{255, 214, 180, 255} : Color{196, 206, 222, 255});
    DrawStrCentered(gFontReg, 11, pool.excludedHosts.empty() ? "исключений нет" : fmt("исключено адресов: %d", (int)pool.excludedHosts.size()),
                    A.btnPoolReset.x + A.btnPoolReset.width * 0.5f, A.btnPoolReset.y + 39, NC_DIM);

    std::string hint = (sEditField >= 0)
        ? "Enter — применить · Esc — отмена ввода"
        : "Клик по полю — редактировать · изменения применяются сразу · исключения: excluded-address в CLI";
    DrawStr(gFontReg, 12, hint, bx, A.btnPoolReset.y + 63, {122, 142, 168, 240});

    // клиенты в авто-режиме
    float y = A.btnPoolReset.y + 88;
    DrawStr(gFontBold, 13, "КЛИЕНТЫ В АВТО-РЕЖИМЕ (DHCP)", bx, y, {136, 156, 182, 255});
    y += 20;
    std::vector<std::string> cl;
    for (int i = 0; i < (int)gPorts.size(); i++) {
        const Port& p = gPorts[i];
        if (!p.dhcp) continue;
        if (p.ip) cl.push_back(fmt("%s · %s   %s   шлюз %s   DNS %s", gDevs[p.dev].label.c_str(), p.name.c_str(),
                                   ipStrCidr(p.ip, p.mask).c_str(), ipStr(p.gw).c_str(), ipStr(gDevs[p.dev].dns).c_str()));
        else cl.push_back(fmt("%s · %s   адрес не получен", gDevs[p.dev].label.c_str(), p.name.c_str()));
    }
    if (cl.empty()) { DrawStr(gFontReg, 13, "пока нет клиентов в авто-режиме", bx + 4, y, NC_DIM); y += 19; }
    for (int i = 0; i < (int)cl.size() && i < 3; i++) {
        DrawStr(gFontMono, 12, cl[i], bx + 4, y, on ? NC_GREEN : NC_DIM);
        y += 19;
    }
    if (cl.size() > 3) { DrawStr(gFontReg, 12, fmt("…и ещё %d", (int)cl.size() - 3), bx + 4, y, NC_DIM); y += 18; }
    for (int i = 0; i < (int)sAppOut.size() && i < 2; i++)
        DrawStr(gFontReg, 13, sAppOut[i].text, bx, y + 2 + i * 19, sAppOut[i].color);
}

void DrawDhcpLogApp(const PanelLayout& L, int dev) {
    const DeviceInfo& D = gDevs[dev];
    const float bx = L.body.x + 20;
    bool server = devIsRouter(dev);
    DrawStr(gFontReg, 13, server ? "События DHCP-сервера: выдача адресов, пулы, потеря аренд у клиентов."
                                 : "События DHCP-клиента: получение, обновление и потеря аренды.",
            bx, L.body.y + 54, {150, 170, 196, 245});
    float y = L.body.y + 82;
    int maxLines = (int)((L.body.height - 118) / 20);
    const auto& lg = D.leaseLog;
    if (lg.empty()) {
        DrawStr(gFontReg, 14, server ? "Журнал пуст. Клиенты ещё не запрашивали адреса."
                                     : "Журнал пуст. Переключи интерфейс в «авто (DHCP)» в Сетевых настройках.",
                bx, y, NC_DIM);
        return;
    }
    size_t from = lg.size() > (size_t)maxLines ? lg.size() - (size_t)maxLines : 0;
    panelScissor((int)L.body.x, (int)L.body.y + 76, (int)L.body.width, (int)L.body.height - 100);
    for (size_t i = from; i < lg.size(); i++) {
        const std::string& s = lg[i];
        Color c = Color{206, 220, 236, 255};
        if (s.find("выдан") != std::string::npos || s.find("получен ") != std::string::npos) c = NC_GREEN;
        if (s.find("потеряна") != std::string::npos || s.find("не получен") != std::string::npos || s.find("выключен") != std::string::npos) c = NC_AMBER;
        DrawStr(gFontMono, 13, s, bx, y, c);
        y += 20;
    }
    EndScissorMode();
}

void drawWrapped(Font f, float size, const std::string& text, float x, float y, float maxW,
                 Color c, float lineH, int maxLines = 99) {
    std::vector<std::string> words = splitWs(text);
    std::string line;
    int lines = 0;
    for (const std::string& w : words) {
        std::string test = line.empty() ? w : line + " " + w;
        if (MeasureStr(f, size, test).x > maxW && !line.empty()) {
            DrawStr(f, size, line, x, y, c);
            y += lineH; lines++;
            if (lines >= maxLines) return;
            line = w;
        } else line = test;
    }
    if (!line.empty() && lines < maxLines) DrawStr(f, size, line, x, y, c);
}

void DrawWebApp(const PanelLayout& L, int dev) {
    const float bx = L.body.x + 20, bw = L.body.width - 40;
    Rectangle page = {bx, L.body.y + 48, bw, L.body.height - 84};
    DrawRectangleRounded(page, 0.03f, 8, {11, 20, 28, 255});
    DrawRectangleRoundedLinesEx(page, 0.03f, 8, 1.2f, {52, 82, 104, 235});
    DrawRectangle((int)page.x + 1, (int)page.y + 34, (int)page.width - 2, 1, {40, 64, 84, 255});
    for (int i = 0; i < 3; i++) DrawCircle((int)page.x + 18 + i * 14, (int)page.y + 17, 4.0f,
                                          i == 0 ? Color{255, 110, 100, 255} : (i == 1 ? Color{255, 200, 90, 255} : Color{110, 230, 150, 255}));
    const int webPort = findPort("r1","lan1");
    const uint32_t webIp = webPort < 0 ? 0u : gPorts[webPort].ip;
    DrawStr(gFontMono, 13, (webIp ? "http://" + ipStr(webIp) : "R-1.lan1: адрес не настроен") + "  ·  веб-панель администратора", page.x + 62, page.y + 9, {168, 222, 244, 255});
    DrawStr(gFontMono, 12, "SYSADMIN-OS 0.5", page.x + page.width - 148, page.y + 10, {96, 132, 156, 255});

    int r1 = findDevice("r1");
    if (r1 < 0) return;
    if (dev != webCheckedDev || gTime < webCheckedAt || gTime-webCheckedAt >= .4) {
        webCheckedDev=dev; webCheckedAt=gTime; webCachedAvailable=uiRouterWebAvailable(dev);
    }
    if (!webIp || !webCachedAvailable) {
        DrawStr(gFontBold, 18, "Не удалось подключиться к R-1.", page.x+18, page.y+64, NC_AMBER);
        DrawStr(gFontReg, 14, "Проверь питание, Ethernet, VLAN, адрес интерфейса и оба направления маршрута.", page.x+18, page.y+102, NC_DIM);
        return;
    }
    Vector2 mp = panelMouse();
    bool hovRefresh = CheckCollisionPointRec(mp, {page.x + page.width - 108, page.y + 42, 94, 24});
    Rectangle rb = {page.x + page.width - 108, page.y + 42, 94, 24};
    DrawRectangleRounded(rb, 0.35f, 6, hovRefresh ? Color{26, 44, 62, 255} : Color{16, 28, 42, 255});
    DrawRectangleRoundedLinesEx(rb, 0.35f, 6, 1.1f, hovRefresh ? Color{110, 230, 255, 255} : Color{52, 78, 100, 230});
    DrawStrCentered(gFontReg, 12, "Обновить", rb.x + rb.width * 0.5f, rb.y + rb.height * 0.5f, hovRefresh ? NC_WHITE : Color{170, 200, 222, 255});

    float colW = (page.width - 54) / 2.0f;
    float lx = page.x + 18, rx = lx + colW + 18;
    float ly = page.y + 48;
    const float LH = 18.5f;

    // ── левая колонка: интерфейсы и маршруты ──
    DrawStr(gFontBold, 13, "ИНТЕРФЕЙСЫ", lx, ly, {110, 230, 255, 255});
    ly += 22;
    for (int pi : gDevs[r1].ports) {
        const Port& p = gPorts[pi];
        if (!p.ip || ly > page.y + page.height - 150) continue;
        std::string st = !p.enabled ? "admin-down" : (portHasCable(pi) ? "up" : "down");
        DrawStr(gFontMono, 12, fmt("%s %s %s", padRight(p.name, 8).c_str(), padRight(ipStrCidr(p.ip, p.mask), 19).c_str(), st.c_str()),
                lx, ly, p.enabled && portHasCable(pi) ? NC_GREEN : NC_AMBER);
        ly += LH;
    }
    ly += 10;
    DrawStr(gFontBold, 13, "МАРШРУТЫ", lx, ly, {110, 230, 255, 255});
    ly += 22;
    for (int pi : gDevs[r1].ports) {
        const Port& p = gPorts[pi];
        if (!p.ip || !p.mask || ly > page.y + page.height - 44) continue;
        DrawStr(gFontMono, 12, fmt("C  %s  %s", padRight(ipStrCidr(p.ip & p.mask, p.mask), 19).c_str(), p.name.c_str()),
                lx, ly, {198, 232, 212, 255});
        ly += LH;
    }
    for (const StaticRoute& r : gDevs[r1].routes) {
        if (ly > page.y + page.height - 44) break;
        DrawStr(gFontMono, 12, fmt("S  %s  via %s", padRight(fmt("%s/%d", ipStr(r.net).c_str(), ipPrefix(r.mask)), 19).c_str(), ipStr(r.nh).c_str()),
                lx, ly, NC_WHITE);
        ly += LH;
    }
    if (gDevs[r1].routes.empty()) { DrawStr(gFontMono, 12, "S  (статических маршрутов нет)", lx, ly, NC_DIM); ly += LH; }

    // ── правая колонка: DHCP, DNS, аренды ──
    float ry = page.y + 48;
    DrawStr(gFontBold, 13, "DHCP-ПУЛЫ", rx, ry, {110, 230, 255, 255});
    ry += 22;
    if (!gDevs[r1].dhcpServer) { DrawStr(gFontMono, 12, "DHCP-сервер выключен", rx, ry, NC_AMBER); ry += LH; }
    for (int pi : gDevs[r1].ports) {
        const Port& p = gPorts[pi];
        if (!p.ip || !p.mask || p.gw || p.dhcp || ipPrefix(p.mask) > 30) continue;
        if (ry > page.y + page.height - 150) break;
        DhcpPool pool;
        if (const DhcpPool* pp = dhcpFindPool(r1, pi)) pool = *pp;
        int lastHost = std::max(1, std::min(254, (int)(~p.mask & 0xFFFFFFFFu) - 1));
        int hs = std::max(1, std::min(pool.startHost, lastHost));
        int he = std::max(hs, std::min(pool.endHost, lastHost));
        DrawStr(gFontMono, 12, fmt("%s .%d–.%d  gw %s  dns %s  %dм", padRight(p.name, 6).c_str(), hs, he,
                                   ipStr(pool.gw ? pool.gw : p.ip).c_str(), ipStr(pool.dns ? pool.dns : p.ip).c_str(), pool.leaseMin),
                rx, ry, gDevs[r1].dhcpServer ? Color{206, 234, 216, 255} : NC_DIM);
        ry += LH;
    }
    ry += 8;
    DrawStr(gFontBold, 13, "DNS", rx, ry, {110, 230, 255, 255});
    ry += 22;
    DrawStr(gFontMono, 12, fmt("сервер: %s · служба: %s", gDevs[r1].dns ? ipStr(gDevs[r1].dns).c_str() : "не задан",
                               gDevs[r1].dnsServer ? "включена" : "выключена"), rx, ry, NC_WHITE);
    ry += LH;
    for (const DnsRecord& r : gDevs[r1].dnsRecords) {
        if (ry > page.y + page.height - 110) break;
        DrawStr(gFontMono, 12, fmt("  %s → %s", r.name.c_str(), ipStr(r.ip).c_str()), rx, ry, {176, 204, 226, 255});
        ry += LH;
    }
    ry += 8;
    DrawStr(gFontBold, 13, "КЛИЕНТЫ В АВТО-РЕЖИМЕ", rx, ry, {110, 230, 255, 255});
    ry += 22;
    int shown = 0;
    for (int i = 0; i < (int)gPorts.size() && shown < 4; i++) {
        const Port& p = gPorts[i];
        if (!p.dhcp || ry > page.y + page.height - 26) continue;
        shown++;
        DrawStr(gFontMono, 12, fmt("%s %s %s", padRight(gDevs[p.dev].label, 6).c_str(), padRight(p.name, 5).c_str(),
                                   p.ip ? ipStrCidr(p.ip, p.mask).c_str() : "нет адреса"), rx, ry, p.ip ? NC_GREEN : NC_AMBER);
        ry += LH;
    }
    if (!shown) DrawStr(gFontMono, 12, "нет клиентов", rx, ry, NC_DIM);
}

void DrawTicketsApp(const PanelLayout& L, int dev, const AppLayout& A) {
    (void)dev;
    Vector2 mp = panelMouse();
    const auto& ts = ticketsAll();
    const float bx = L.body.x + 20, bw = L.body.width - 40;
    int done = ticketsDoneCount();
    DrawStr(gFontReg, 13, fmt("Заявки офиса · выполнено %d из %d · клик по строке — подробности", done, (int)ts.size()),
            bx, L.body.y + 36, {150, 170, 196, 245});
    for (int i = 0; i < (int)ts.size() && i < 8; i++) {
        bool dn = ticketDoneCached(ts[i].id);
        bool sel = (sTicketSel == i);
        bool hov = CheckCollisionPointRec(mp, A.ticketRow[i]);
        Rectangle r = A.ticketRow[i];
        Color bg = sel ? Color{22, 48, 66, 255} : (dn ? Color{18, 38, 32, 255} : (hov ? Color{22, 30, 46, 255} : Color{16, 22, 34, 255}));
        Color bd = sel ? Color{110, 230, 255, 255} : (dn ? Color{70, 170, 110, 220} : Color{46, 60, 82, 230});
        DrawRectangleRounded(r, 0.28f, 6, bg);
        DrawRectangleRoundedLinesEx(r, 0.28f, 6, sel ? 1.6f : 1.1f, bd);
        DrawStr(gFontMono, 16, dn ? "✓" : "○", r.x + 14, r.y + 5, dn ? NC_GREEN : Color{140, 160, 184, 255});
        DrawStr(gFontBold, 15, ts[i].title, r.x + 42, r.y + 6, dn ? Color{196, 250, 214, 255} : NC_WHITE);
        const char* st = dn ? "выполнена" : "открыта";
        float sw = MeasureStr(gFontMono, 13, st).x;
        DrawStr(gFontMono, 13, st, r.x + r.width - sw - 16, r.y + 7, dn ? NC_GREEN : NC_AMBER);
    }
    // карточка выбранной заявки
    int n = (int)ts.size();
    if (sTicketSel < 0 || sTicketSel >= n) sTicketSel = 0;
    if (n == 0) return;
    Rectangle box = {bx, A.ticketRow[n - 1].y + 42, bw, L.body.y + L.body.height - 40 - (A.ticketRow[n - 1].y + 42)};
    DrawRectangleRounded(box, 0.06f, 6, {13, 19, 30, 255});
    DrawRectangleRoundedLinesEx(box, 0.06f, 6, 1.2f, ticketDoneCached(ts[sTicketSel].id) ? Color{70, 150, 104, 220} : Color{56, 76, 104, 230});
    bool dn = ticketDoneCached(ts[sTicketSel].id);
    DrawStr(gFontBold, 16, fmt("%s  ·  %s", ts[sTicketSel].title.c_str(), dn ? "ВЫПОЛНЕНА ✓" : "ОТКРЫТА"),
            box.x + 16, box.y + 10, dn ? NC_GREEN : NC_AMBER);
    drawWrapped(gFontReg, 14, ts[sTicketSel].desc, box.x + 16, box.y + 38, box.width - 32, {214, 226, 240, 255}, 20.0f, 3);
    float hy = box.y + 38 + 3 * 20.0f + 4;
    drawWrapped(gFontReg, 13, "Подсказка: " + ts[sTicketSel].hint, box.x + 16, hy, box.width - 32, {146, 180, 210, 245}, 18.0f, 2);
}

void DrawAppsTab(const PanelLayout& L, int dev) {
    AppLayout A = appsLayout(L, dev);
    if (sAppScreen == 0) {
        DrawAppsList(L, dev);
        if (!localDesktop()) DrawStr(gFontReg, 13, "Tab — переключить вкладку · Esc — закрыть окно", L.body.x + 20, L.body.y + L.body.height - 26, {118, 140, 166, 240});
        return;
    }
    Vector2 mp = panelMouse();
    bool backHov = CheckCollisionPointRec(mp, A.back);
    DrawRectangleRounded(A.back, 0.35f, 8, backHov ? Color{30, 42, 62, 255} : Color{18, 24, 36, 255});
    DrawRectangleRoundedLinesEx(A.back, 0.35f, 8, 1.2f, backHov ? Color{120, 220, 255, 255} : Color{56, 70, 94, 255});
    DrawStrCentered(gFontReg, 14, "← Назад", A.back.x + A.back.width * 0.5f, A.back.y + A.back.height * 0.5f,
                    backHov ? NC_WHITE : Color{170, 188, 210, 255});
    const char* title = "Приложение";
    if (sAppScreen == 1) title = "Сетевые настройки";
    else if (sAppScreen == 2) title = "DHCP-сервер";
    else if (sAppScreen == 4) title = "Журнал DHCP";
    else if (sAppScreen == 5) title = "Веб-панель R-1";
    else if (sAppScreen == 6) title = "Заявки";
    DrawStr(gFontBold, 20, title, A.back.x + A.back.width + 14, A.back.y + 3, {236, 244, 252, 255});
    if (sAppScreen == 1) DrawNetworkApp(L, dev, A);
    else if (sAppScreen == 2) DrawDhcpApp(L, dev, A);
    else if (sAppScreen == 4) DrawDhcpLogApp(L, dev);
    else if (sAppScreen == 5) DrawWebApp(L, dev);
    else if (sAppScreen == 6) DrawTicketsApp(L, dev, A);

    DrawStr(gFontReg, 13, "Изменения применяются сразу · Esc — назад / отмена ввода · Tab — следующая вкладка",
            L.body.x + 20, L.body.y + L.body.height - 26, {118, 140, 166, 240});
}

void DrawTerminalTab(const PanelLayout& L, const DeviceInfo& D) {
    Vector2 mp = panelMouse();
    DrawRectangleRounded(L.term, 0.02f, 8, {7, 10, 16, 255});
    DrawRectangleRoundedLinesEx(L.term, 0.02f, 8, 1.4f, {46, 60, 82, 255});

    int n = (int)sTermLines.size();
    int visible = termVisibleLines(L.termLog.height);
    int maxScroll = std::max(0, n - visible);
    int scroll = std::max(0, std::min(sTermScroll, maxScroll));
    int start = std::max(0, n - visible - scroll);
    int end = std::min(n, start + visible);

    panelScissor((int)L.termLog.x, (int)L.termLog.y, (int)L.termLog.width, (int)L.termLog.height);
    for (int i = start; i < end; i++)
        DrawStr(gFontMono, 14, sTermLines[i].text, L.termLog.x + 16, L.termLog.y + 4 + (i - start) * TERM_LINE_H, sTermLines[i].color);
    EndScissorMode();

    if (n > visible) {
        float trackH = L.termLog.height - 8;
        float thumbH = std::max(24.0f, trackH * (float)visible / (float)n);
        float t = (maxScroll > 0) ? 1.0f - (float)scroll / (float)maxScroll : 1.0f;
        float thumbY = L.termLog.y + 4 + (trackH - thumbH) * t;
        DrawRectangleRounded({L.term.x + L.term.width - 9, thumbY, 4, thumbH}, 0.5f, 4, {72, 92, 120, 220});
    }

    DrawRectangle((int)L.input.x + 1, (int)L.input.y, (int)L.input.width - 2, 1, {40, 54, 74, 255});
    std::string prompt = D.hostname + "> ";
    float ix = L.input.x + 16, iy = L.input.y + 10;
    DrawStr(gFontMono, 15, prompt, ix, iy, NC_GREEN);
    float prw = MeasureStr(gFontMono, 15, prompt).x;
    DrawStr(gFontMono, 15, sInput, ix + prw, iy, NC_WHITE);
    if (fmodf((float)gTime, 1.0f) < 0.55f) {
        float cw = MeasureStr(gFontMono, 15, sInput).x;
        DrawRectangle((int)(ix + prw + cw + 1), (int)(iy + 2), 2, 16, NC_CYAN);
    }
    DrawStr(gFontReg, 13,
            "Enter — выполнить · ↑ / ↓ — история команд · Tab — след. вкладка · колесо — прокрутка · Esc — закрыть",
            L.win.x + 26, L.body.y + L.body.height + 15, {124, 144, 170, 235});
    (void)mp;
}

void DrawAboutComputer(const PanelLayout& L, int dev) {
    const auto& d=gDevs[dev]; const auto status=workshopPcStatus(dev);
    const float bx=L.body.x+22, by=L.body.y+18, half=(L.body.width-56.f)/2.f;
    DrawStr(gFontBold,24,"О компьютере",bx,by,NC_WHITE);
    DrawStr(gFontReg,14,d.label+"  •  "+d.hostname+"  •  ОС запущена",bx,by+34,NC_GREEN);
    DrawStr(gFontBold,14,"СОСТАВ И ПОДКЛЮЧЕНИЯ",bx,by+75,NC_DIM);
    const size_t split=(status.size()+1)/2;
    for (size_t i=0;i<status.size();++i) {
        const float x=bx+(i>=split?half+12:0), y=by+101+float(i>=split?i-split:i)*31.f;
        if (y+28>L.body.y+L.body.height-38) break;
        DrawRectangleRounded({x,y,half,27},.18f,6,{24,35,49,255});
        panelScissor(x+5,y,half-10,27);
        DrawStr(gFontReg,14,status[i],x+10,y+5,NC_WHITE);
        EndScissorMode();
    }
    DrawStr(gFontReg,13,"Реальный состав симуляции · отсутствие деталей проверяется в мастерской (H)",bx,L.body.y+L.body.height-24,NC_DIM);
}

void DrawInactiveDisplay(const PanelLayout& L,float W,float H) {
    const Rectangle r=L.win;
    const MonitorState state=localDesktop()?workshopMonitorState(sPanelMonitor):MonitorState::Off;
    DrawRectangle(0,0,(int)W,(int)H,{0,0,0,155});
    DrawRectangleRounded(r,.028f,8,{15,20,27,255});
    DrawRectangleRoundedLinesEx(r,.028f,8,1.5f,{65,81,99,255});
    DrawStr(gFontBold,24,localDesktop()?"Монитор":"Устройство",r.x+26,r.y+18,NC_WHITE);
    DrawStr(gFontReg,14,localDesktop()?"Локальный физический экран":"Устройство недоступно",r.x+26,r.y+52,NC_DIM);
    const bool hov=CheckCollisionPointRec(panelMouse(),L.close);
    DrawRectangleRounded(L.close,.4f,8,hov?Color{66,30,34,255}:Color{22,28,40,255});
    DrawRectangleRoundedLinesEx(L.close,.4f,8,1.2f,{70,84,104,220});
    DrawStrCentered(gFontMono,14,"Esc  закрыть",L.close.x+L.close.width*.5f,L.close.y+L.close.height*.5f,NC_WHITE);
    const Rectangle screen={r.x+24,r.y+92,r.width-48,r.height-156};
    DrawRectangleRec(screen,{3,5,8,255}); // power off: pixels remain black
    DrawRectangleLinesEx(screen,2,{31,42,52,255});
    const float cx=screen.x+screen.width/2, cy=screen.y+screen.height/2;
    if (state==MonitorState::NoSignal) {
        DrawRectangleRounded({cx-130,cy-39,260,78},.16f,8,{25,31,37,255});
        DrawStrCentered(gFontBold,22,"Нет сигнала",cx,cy-9,NC_WHITE);
        DrawStrCentered(gFontReg,14,"HDMI / DP",cx,cy+21,NC_DIM);
    } else if (state==MonitorState::Bios) {
        DrawStr(gFontMono,22,"SYSADMIN BIOS / POST",screen.x+34,screen.y+36,NC_WHITE);
        DrawStr(gFontMono,17,"POST завершён. Операционная система не загружена.",screen.x+34,screen.y+88,NC_AMBER);
        DrawStr(gFontMono,15,"Проверь накопитель и его питание/данные SATA.",screen.x+34,screen.y+126,NC_DIM);
        DrawStr(gFontMono,14,"Приложения и терминал недоступны.",screen.x+34,screen.y+165,NC_DIM);
    }
    const char* hint=!localDesktop()?"Устройство выключено или не работает":state==MonitorState::Off?"Экран без питания или выключен":state==MonitorState::NoSignal?"Монитор включён, сигнал ПК отсутствует":"Сигнал есть, ОС не запущена";
    DrawCircle((int)(r.x+36),(int)(r.y+r.height-36),5,state==MonitorState::Off?NC_DIM:NC_AMBER);
    DrawStr(gFontReg,14,hint,r.x+51,r.y+r.height-45,NC_DIM);
}
void DrawDevicePanel() {
    if (!sPanelOpen) return;
    const float SW = GetScreenWidth()/panelScale(), SH = GetScreenHeight()/panelScale();
    if (!panelInteractive()) {
        Camera2D pc{}; pc.zoom=panelScale(); BeginMode2D(pc);
        DrawInactiveDisplay(panelLayout(SW,SH),SW,SH); EndMode2D();
        return;
    }
    const DeviceInfo& D = gDevs[sPanelDev];
    const float W = GetScreenWidth()/panelScale(), H = GetScreenHeight()/panelScale();
    PanelLayout L = panelLayout(W, H);
    Rectangle r = L.win;
    Vector2 mp = panelMouse();

    Camera2D panelCamera{}; panelCamera.zoom = panelScale();
    BeginMode2D(panelCamera);
    DrawRectangle(0, 0, (int)W, (int)H, {0, 0, 0, 155});
    DrawRectangleRounded(r, 0.028f, 8, {12, 16, 24, 250});
    DrawRectangleRoundedLinesEx(r, 0.028f, 8, 1.8f, ColorAlpha(D.accent, 200));

    // ── шапка ──
    DrawStr(gFontBold, 25, D.label, r.x + 26, r.y + 18, {238, 244, 252, 255});
    float lw = MeasureStr(gFontBold, 25, D.label).x;
    DrawStr(gFontReg, 19, "· " + D.hostname, r.x + 26 + lw + 10, r.y + 23, NC_CYAN);
    int up = 0;
    for (int pi : D.ports) if (gPorts[pi].link >= 0) up++;
    std::string sub = fmt("%s  ·  портов: %d, подключено кабелями: %d", devKindRu(D.kind), (int)D.ports.size(), up);
    if (localDesktop()) sub = "SYSADMIN-OS · локальный экран · HDMI/DP · ОС запущена";
    if (devIsRouter(sPanelDev)) sub += D.dhcpServer ? "  ·  DHCP-сервер включён" : "  ·  DHCP-сервер выключен";
    DrawStr(gFontReg, 14, sub, r.x + 26, r.y + 52, ColorAlpha(D.accent, 235));

    bool closeHov = CheckCollisionPointRec(mp, L.close);
    DrawRectangleRounded(L.close, 0.4f, 8, closeHov ? Color{66, 30, 34, 255} : Color{22, 28, 40, 255});
    DrawRectangleRoundedLinesEx(L.close, 0.4f, 8, 1.2f, closeHov ? Color{255, 130, 120, 255} : Color{70, 84, 104, 220});
    DrawStrCentered(gFontMono, 14, "Esc  закрыть", L.close.x + L.close.width * 0.5f, L.close.y + L.close.height * 0.5f,
                    closeHov ? Color{255, 190, 184, 255} : Color{176, 192, 212, 255});

    // ── вкладки ──
    const char* tabNames[3] = {localDesktop()?"О компьютере":"Обзор", localDesktop()?"Рабочий стол":"Приложения", "Терминал"};
    for (int i = 0; i < 3; i++) {
        bool act = (sPanelTab == i);
        bool hov = CheckCollisionPointRec(mp, L.tabs[i]);
        Color bg = act ? Color{26, 62, 86, 255} : (hov ? Color{24, 32, 46, 255} : Color{16, 22, 33, 255});
        Color bd = act ? Color{110, 230, 255, 255} : Color{52, 64, 84, 220};
        Color tx = act ? Color{214, 246, 255, 255} : Color{150, 168, 190, 255};
        DrawRectangleRounded(L.tabs[i], 0.3f, 8, bg);
        DrawRectangleRoundedLinesEx(L.tabs[i], 0.3f, 8, act ? 1.8f : 1.2f, bd);
        DrawStrCentered(gFontBold, 16, tabNames[i], L.tabs[i].x + L.tabs[i].width * 0.5f,
                        L.tabs[i].y + L.tabs[i].height * 0.5f, tx);
    }

    if (sPanelTab == 1) {
        DrawRectangleRounded(L.body, 0.02f, 8, {16, 21, 32, 255});
        DrawRectangleRoundedLinesEx(L.body, 0.02f, 8, 1.2f, {40, 52, 72, 255});
        DrawAppsTab(L, sPanelDev);
    } else if (sPanelTab == 2) {
        DrawTerminalTab(L, D);
    } else {
        DrawRectangleRounded(L.body, 0.02f, 8, {16, 21, 32, 255});
        DrawRectangleRoundedLinesEx(L.body, 0.02f, 8, 1.2f, {40, 52, 72, 255});
        if (localDesktop()) DrawAboutComputer(L,sPanelDev); else DrawDeviceOverview(D, L);
    }
    EndMode2D();
}
}  // namespace

// ═══════════════════════════ HUD ═══════════════════════════
namespace {
constexpr float deviceFullRange=2.6f, deviceEndRange=4.0f;
constexpr float portFullRange=1.4f, portEndRange=2.4f;
constexpr float activePortFullRange=1.8f, activePortEndRange=2.8f;
float worldLabelOpacity(Vector3 eye,Vector3 anchor,float nearRange,float farRange) {
    const auto delta=vsub(anchor,eye);
    const float d2=vdot(delta,delta);
    if(d2>=farRange*farRange)return 0.f;
    if(d2<=nearRange*nearRange)return 1.f;
    const float t=(sqrtf(d2)-nearRange)/(farRange-nearRange);
    return 1.f-t*t*(3.f-2.f*t); // continuous smoothstep at both ends
}
Vector3 worldDeviceLabelAnchor(const DeviceInfo& device) {
    // Relocatable assemblies update this world point alongside their jack transforms.
    return device.labelPos;
}
void fadePill(PillStyle& style,float opacity) {
    auto scale=[&](Color& c){c.a=static_cast<unsigned char>(clampf(c.a*opacity,0.f,255.f)+.5f);};
    scale(style.bg);scale(style.border);scale(style.text);
}
bool portFacesViewer(const Port& p,Vector3 eye){return vdot(vsub(eye,p.pos),p.normal)>.004f;}
}
void drawHud(const Camera3D& cam, Vector3 fwd) {
    const float W = (float)GetScreenWidth();
    const float H = (float)GetScreenHeight();
    const float cx = W * 0.5f, cy = H * 0.5f;
    const bool panelOpen = uiPanelOpen();
    const bool laptopOpen = uiLaptopOpen();

    // Range and projection reject distant/off-screen labels before geometry or string work.
    if(!panelOpen&&!laptopOpen&&!sHelp) {
        for(int di=0;di<(int)gDevs.size();++di){
            const DeviceInfo& d=gDevs[di];
            if(pcCarryIsHeld(di))continue;
            const Vector3 anchor=worldDeviceLabelAnchor(d),rel=vsub(anchor,cam.position);
            if(vdot(rel,fwd)<.3f)continue;
            const float opacity=worldLabelOpacity(cam.position,anchor,deviceFullRange,deviceEndRange);
            if(opacity<=.005f)continue;
            const Vector2 sp=GetWorldToScreen(anchor,cam);
            if(sp.x<-80||sp.x>W+80||sp.y<-40||sp.y>H+40)continue;
            if(plugSightBlocked(cam.position,anchor,.10f))continue;
            int linked=0,physical=0;
            for(int pi:d.ports)if(pi>=0&&pi<(int)gPorts.size()&&gPorts[pi].dev==di&&gPorts[pi].parent<0){++physical;if(gPorts[pi].link>=0)++linked;}
            const std::string label=fmt("%s  %d/%d",d.label.c_str(),linked,physical);
            const bool hd=di==gHoverDev;
            PillStyle st;st.bg=hd?Color{12,40,58,232}:Color{10,14,22,205};
            st.border=hd?Color{120,235,255,255}:ColorAlpha(d.accent,175);
            st.text={232,240,250,255};st.padX=8;st.padY=4;st.line=hd?1.8f:1.2f;
            fadePill(st,opacity);DrawPillC(gFontBold,15,label,sp.x,sp.y,st);
        }
        // Each physical Ethernet jack has its own distance and front-face sight test.
        for(int i=0;i<(int)gPorts.size();++i){
            const Port& p=gPorts[i];
            if(p.dev<0||p.dev>=(int)gDevs.size()||p.parent>=0||pcCarryIsHeld(p.dev))continue;
            const bool active=i==gHover||i==gPending;
            const Vector3 rel=vsub(p.pos,cam.position);
            if(vdot(rel,fwd)<.20f)continue;
            const float opacity=worldLabelOpacity(cam.position,p.pos,active?activePortFullRange:portFullRange,
                                                  active?activePortEndRange:portEndRange);
            if(opacity<=.005f||!portFacesViewer(p,cam.position))continue;
            const Vector2 sp=GetWorldToScreen(p.pos,cam);
            if(sp.x<-60||sp.x>W+60||sp.y<-30||sp.y>H+30)continue;
            if(plugSightBlocked(cam.position,vadd(p.pos,vmul(p.normal,.025f)),.055f))continue;
            const DeviceInfo& dv=gDevs[p.dev];
            const float shiftX=dv.ports.size()==2?(dv.ports[0]==i?-19.f:19.f):0.f;
            PillStyle ps;
            if(gPending==i){ps.bg={64,48,8,235};ps.border={255,205,80,255};ps.text={255,226,144,255};}
            else if(gHover==i){ps.bg={10,44,62,235};ps.border={110,230,255,255};ps.text={190,244,255,255};}
            else if(p.link>=0){ps.bg={10,16,24,220};ps.border=ColorAlpha(p.linkColor,190);ps.text={212,224,238,255};}
            else{ps.bg={10,14,22,205};ps.border={70,84,104,200};ps.text={162,178,196,255};}
            ps.padX=6;ps.padY=3;
            fadePill(ps,opacity);DrawPillC(gFontMono,13,p.name,sp.x+shiftX,sp.y-32.f,ps);
        }
    }

    // ── прицел ──
    Color cc = (gHover >= 0) ? Color{110, 232, 255, 255} : Color{235, 242, 250, 220};
    DrawCircle(cx, cy, 5.0f, {0, 0, 0, 130});
    DrawCircle(cx, cy, 2.3f, cc);
    if (gHover >= 0) DrawCircleLines((int)cx, (int)cy, 10.0f, Fade(cc, 0.85f));

    // ── шапка слева ──
    Rectangle hp = {18, 16, 322, 62};
    DrawRectangleRounded(hp, 0.25f, 8, {10, 14, 22, 212});
    DrawRectangleRoundedLinesEx(hp, 0.25f, 8, 1.5f, {70, 190, 255, 120});
    DrawStr(gFontBold, 21, "SYSADMIN", 34, 25, {236, 244, 252, 255});
    DrawStr(gFontReg, 14, "ТехноЛаб · инженерная мастерская", 34, 52, {128, 200, 232, 235});

    // ── счётчик справа ──
    std::string stat = fmt("кабелей: %d   ·   свободных портов: %d", cableCount(), freePortCount());
    Vector2 sts = MeasureStr(gFontMono, 15, stat);
    Rectangle rp = {W - 18 - sts.x - 30, 16, sts.x + 30, 40};
    DrawRectangleRounded(rp, 0.35f, 8, {10, 14, 22, 212});
    DrawRectangleRoundedLinesEx(rp, 0.35f, 8, 1.5f, {94, 240, 138, 120});
    DrawStr(gFontMono, 15, stat, rp.x + 15, rp.y + 10, {200, 240, 214, 255});

    // ── тосты ──
    int ti = 0;
    for (const Toast& t : gToasts) {
        double age = gTime - t.born;
        if (age > 3.0) continue;
        float a = std::min(1.0f, (float)((3.0 - age) / 0.6));
        PillStyle ts2;
        ts2.bg = {10, 14, 22, (unsigned char)(228 * a)};
        ts2.border = ColorAlpha(t.color, (unsigned char)(210 * a));
        ts2.text = {238, 244, 252, (unsigned char)(255 * a)};
        ts2.padX = 14; ts2.padY = 6; ts2.line = 1.4f;
        DrawPillC(gFontReg, 15, t.text, W * 0.5f, 96.0f + ti * 36.0f, ts2);
        ti++;
    }

    // ── подсказка по взаимодействию ──
    if (!sHelp && !panelOpen && !laptopOpen) {
        if (gPending >= 0) {
            PillStyle st; std::string txt;
            if (gHover >= 0 && gHover != gPending && gPorts[gHover].link < 0) {
                txt = fmt("[%s]  Соединить:  %s  ↔  %s        [ПКМ] отмена", settingsKeyName(GameAction::Use).c_str(),
                          portTitle(gPending).c_str(), portTitle(gHover).c_str());
                st = {{12, 44, 28, 234}, {96, 240, 142, 255}, {196, 255, 214, 255}};
            } else {
                txt = fmt("Кабель от %s — выбери второй свободный порт        [ПКМ] отмена",
                          portTitle(gPending).c_str());
                st = {{58, 44, 10, 234}, {255, 205, 80, 240}, {255, 224, 140, 255}};
            }
            st.padX = 16; st.padY = 8; st.line = 1.6f;
            DrawPillC(gFontBold, 18, txt, cx, H - 84.0f, st);
        } else if (gHover >= 0) {
            PillStyle st; std::string txt;
            if (gPorts[gHover].link < 0) {
                txt = fmt("[%s]  Подключить кабель  →  %s", settingsKeyName(GameAction::Use).c_str(), portTitle(gHover).c_str());
                st = {{10, 38, 56, 234}, {110, 230, 255, 255}, {186, 242, 255, 255}};
            } else {
                txt = fmt("[%s]  Отключить кабель:  %s  ↔  %s", settingsKeyName(GameAction::Cut).c_str(),
                          portTitle(gHover).c_str(), portTitle(gPorts[gHover].link).c_str());
                st = {{54, 38, 10, 234}, {255, 190, 90, 245}, {255, 224, 156, 255}};
            }
            st.padX = 16; st.padY = 8; st.line = 1.6f;
            DrawPillC(gFontBold, 18, txt, cx, H - 84.0f, st);
        }
        // подсказка про окно устройства (F) — отдельной плашкой над основной
        if (gHoverDev >= 0 && gPending < 0) {
            bool hasMain = (gHover >= 0);
            PillStyle fs;
            fs.bg = {16, 22, 34, 226};
            fs.border = {120, 150, 190, 200};
            fs.text = {206, 222, 240, 255};
            fs.padX = 13; fs.padY = 5; fs.line = 1.2f;
            std::string fsTxt = fmt("[%s] Открыть %s    ·    [%s] консоль в ноутбуке", settingsKeyName(GameAction::Device).c_str(), gDevs[gHoverDev].label.c_str(), settingsKeyName(GameAction::Terminal).c_str());
            if (hasMain) {
                DrawPillC(gFontReg, 14, fsTxt, cx, H - 130.0f, fs);
            } else {
                fs.border = {120, 235, 255, 255};
                fs.text = {200, 244, 255, 255};
                DrawPillC(gFontBold, 18, fsTxt, cx, H - 84.0f, fs);
            }
        }
    }

    // ── нижняя строка управления ──
    if (!laptopOpen) {
        std::string ctrlLine = "G — взять / положить · B — в инвентарь · H — сервис · O — магазин · T — монтаж · F1 — помощь";
        PillStyle cs;
        cs.bg = {8, 12, 18, 190}; cs.border = {40, 52, 70, 170}; cs.text = {150, 168, 190, 235};
        cs.padX = 14; cs.padY = 5; cs.line = 1.0f;
        DrawPillC(gFontReg, 14, ctrlLine, cx, H - 26.0f, cs);
    }

    // ── справка ──
    if (sHelp) {
        DrawRectangle(0, 0, (int)W, (int)H, {0, 0, 0, 95});
        const float pw = std::min(900.f, W - 20.f), ph = std::min(548.f, H - 12.f);
        Rectangle pr = {(W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph};
        DrawRectangleRounded(pr, 0.035f, 8, {13, 18, 27, 244});
        DrawRectangleRoundedLinesEx(pr, 0.035f, 8, 1.8f, {70, 190, 255, 190});

        DrawStr(gFontBold, 27, "SYSADMIN", pr.x + 28, pr.y + 20, {236, 244, 252, 255});
        DrawStr(gFontReg, 15, "Практикум: собери компьютер, подай питание, подключи его к сети и проверь связь.", pr.x + 28, pr.y + 55, {128, 200, 232, 235});

        using A = GameAction;
        struct Line { std::string key, text; };
        const Line lines[] = {
            {settingsKeyName(A::Forward) + "/" + settingsKeyName(A::Back), "Перемещение; мышь — обзор. Остальные клавиши можно изменить в паузе."},
            {settingsKeyName(A::Use) + " / ЛКМ", "Наведи прицел на первый, затем второй свободный Ethernet-порт."},
            {settingsKeyName(A::Cut), "Убрать Ethernet-кабель. ПКМ отменяет выбор первого разъёма."},
            {settingsKeyName(A::Device), "Открыть монитор или панель сетевого устройства под прицелом."},
            {settingsKeyName(A::Laptop), "Удалённая диагностика: devices → connect pc1 → ipconfig. Для SW/R — enable."},
            {"O / E / G / B", "Магазин / открыть коробку / взять или положить / в инвентарь."},
            {"F2", "База знаний. H — сервис установленного на верстаке ПК, T — монтаж."},
            {"F1 / Esc", "Справка / пауза. В паузе: чувствительность, управление и экран."},
        };
        float y = pr.y + 90;
        for (const Line& l : lines) {
            DrawStr(gFontBold, 15, l.key, pr.x + 30, y, {255, 205, 100, 255});
            DrawStr(gFontReg, 14, l.text, pr.x + 116, y + 1, {214, 224, 238, 255});
            y += 28;
        }
        DrawStr(gFontReg, 13, "У PC один Ethernet-порт eth0 на передней панели; у SRV-1 — два (eth0, eth1). R-1.wan уже подключён к ISP.",
                pr.x + 30, y + 8, {150, 168, 190, 240});
        DrawStr(gFontReg, 13, "Старт: PC-1.eth0 → SW-1.p1, SRV-1.eth0 → SW-1.p2. Подключи R-1.lan1 и R-1.lan2 к SW-1 (ping 192.168.20.10 с PC-1).",
                pr.x + 30, y + 28, {150, 168, 190, 240});
        DrawStr(gFontReg, 13, "Сеть: LAN 192.168.10.0/24 (PC-1 .11, PC-2 .12, PRN-1 .20), SRV 192.168.20.0/24 (SRV-1 .10), шлюз — R-1.",
                pr.x + 30, y + 48, {150, 168, 190, 240});
        DrawStr(gFontReg, 13, "Свой DHCP: R-1 → Приложения → DHCP-сервер или CLI: ip dhcp pool lan1 → range / default-router / dns-server / lease.",
                pr.x + 30, y + 68, {150, 168, 190, 240});
        DrawStr(gFontReg, 13, "Заявки офиса и подсказки — в «Приложениях» любого PC; веб-панель R-1 показывает интерфейсы, маршруты, пулы и DNS.",
                pr.x + 30, y + 88, {150, 168, 190, 240});

        PillStyle st;
        st.bg = {12, 44, 62, 235}; st.border = {110, 230, 255, 220}; st.text = {190, 244, 255, 255};
        st.padX = 16; st.padY = 7; st.line = 1.6f;
        DrawPillC(gFontBold, 16, settingsKeyName(GameAction::Use) + " / ЛКМ / F1 — начать", pr.x + pw * 0.5f, pr.y + ph - 34, st);
    }

    // ноутбук и окно устройства рисуются поверх всего
    if (laptopOpen) uiDrawLaptop();
    DrawDevicePanel();
}


// Exercise actual GUI edit/connection decisions headlessly. Interactive picking and layout are
// tested separately inside a real raylib window via --ui-test.
int uiLogicTests() {
    buildScene();
    int errors = 0;
    auto check=[&](bool ok, const char* text) {
        std::printf("%s apps: %s\n",ok?"PASS":"FAIL",text);
        if (!ok) ++errors;
    };
    const int pc=findDevice("pc1"), router=findDevice("r1");
    check(!uiRouterWebAvailable(pc),"unconnected PC cannot open the simulated router web page");
    connectByName("r1","lan1","sw1","p3");
    check(uiRouterWebAvailable(pc),"PC on connected LAN can open router web page");
    sPanelDev=router; sDhcpIf=0;
    const int pi=selectedDhcpIface();
    auto& pool=dhcpPoolFor(router,pi);
    pool.startHost=100; pool.endHost=150;
    sEditField=10; sEditBuf="200";
    check(!submitPoolEdit() && pool.startHost==100 && pool.endHost==150,"rejected GUI range leaves running pool intact");
    sEditField=13; sEditBuf="224.0.0.1";
    check(!submitPoolEdit() && pool.dns==0,"GUI rejects multicast DNS");
    sEditField=10; sEditBuf="105";
    check(submitPoolEdit() && pool.startHost==105,"GUI applies a valid pool change");
    setNetCfg("r1","lan1","192.168.10.1",26);
    sEditBuf="64"; sEditField=11;
    check(!submitPoolEdit() && pool.endHost==150,"GUI limits range to current subnet host space");
    sPanelDev=-1; sEditField=-1; sEditBuf.clear(); sAppOut.clear();
    buildScene();
    const bool oldShot=gShotMode; gShotMode=true;
    const int localPc=findDevice("pc1"), monitor=workshopMonitorForPc(localPc);
    check(monitor>=0 && workshopMonitorState(monitor)==MonitorState::Desktop,"physical monitor reports the starting desktop");
    if (monitor>=0) {
        int outlet=-1;
        std::ostringstream monitorSave; workshopWrite(monitorSave);
        std::istringstream monitorRecords(monitorSave.str()); std::string monitorRecord;
        while (std::getline(monitorRecords,monitorRecord)) {
            std::istringstream row(monitorRecord); std::string key; int id=0, ac=-1;
            if (row>>key>>id>>ac && key=="workshop_monitor" && id==monitor) { outlet=ac; break; }
        }
        check(outlet>=0,"starting monitor power state is serializable");
        uiOpenMonitor(monitor);
        check(uiPanelDesktopReady() && uiPanelMonitor()==monitor && sPanelTab==1,"monitor opens interactive desktop by default");
        openDesktopIcon(0);
        check(sPanelTab==1 && sAppScreen==1,"desktop network icon opens the real network application");
        uiPanelSetTab(1); openDesktopIcon(5);
        check(sPanelTab==0,"desktop About icon opens hardware information");
        cliResetAll();
        const auto initialPrompt=cliPrompt(localPc);
        const auto initialHostname=gDevs[localPc].hostname;
        // Legacy monitor records are retained as a physical state input to the simulation.
        workshopRead(fmt("workshop_monitor %d -1 %d 0",monitor,localPc));
        uiPanelSetTab(2); uiPanelExecute("hostname should-not-change");
        check(workshopMonitorState(monitor)==MonitorState::Off && !uiPanelDesktopReady() &&
              sPanelTab==1 && cliPrompt(localPc)==initialPrompt && gDevs[localPc].hostname==initialHostname,"power loss blocks existing desktop tab and local CLI");
        workshopRead(fmt("workshop_monitor %d %d -1 1",monitor,outlet));
        uiOpenMonitor(monitor);
        check(uiPanelOpen() && workshopMonitorState(monitor)==MonitorState::NoSignal &&
              !uiPanelDesktopReady() && uiPanelDev()==-1,"powered disconnected display is no-signal, not a desktop");
        uiPanelSetTab(2); uiPanelExecute("hostname should-not-change");
        check(sPanelTab==1 && cliPrompt(localPc)==initialPrompt && gDevs[localPc].hostname==initialHostname,"unplugged display cannot open terminal or dispatch command");
        uiClosePanel(); uiOpenPanel(localPc);
        check(!uiPanelOpen(),"opening PC directly cannot bypass missing video cable");
        workshopRead(fmt("workshop_monitor %d %d %d 1",monitor,outlet,localPc));
        uiOpenPanel(localPc);
        check(uiPanelDesktopReady() && sPanelMonitor==monitor,"restored physical video reopens the desktop");
        // Exercise the real simulated POST/OS split using the saved machine record.
        std::ostringstream saved; workshopWrite(saved);
        std::istringstream records(saved.str()); std::string record, original;
        while (std::getline(records,record)) {
            const auto fields=splitWs(record);
            if (fields.size()>9 && fields[0]=="workshop_machine" && fields[1]==std::to_string(localPc)) {
                original=record; break;
            }
        }
        check(!original.empty(),"local PC state is serializable");
        if (!original.empty()) {
            auto fields=splitWs(original); fields[9]="0"; // fifth hardware component: SSD
            std::string missingDisk;
            for (const auto& field:fields) { if (!missingDisk.empty()) missingDisk+=' '; missingDisk+=field; }
            workshopRead(missingDisk);
            uiPanelSetTab(2); uiPanelExecute("hostname should-not-change");
            check(workshopMonitorState(monitor)==MonitorState::Bios && !uiPanelDesktopReady() &&
                  cliPrompt(localPc)==initialPrompt && gDevs[localPc].hostname==initialHostname,"POST without SSD shows BIOS, blocks all local OS actions");
            workshopRead(original);
            uiOpenMonitor(monitor);
            check(uiPanelDesktopReady(),"restoring storage restores interactive desktop");
        }
    }
    uiClosePanel(); gShotMode=oldShot;
    cliResetAll(); buildScene();
    return errors + worldLabelTests();
}

int worldLabelTests(){
    int errs=0;
    auto check=[&](bool ok,const char* text){std::printf("%s world labels: %s\n",ok?"PASS":"FAIL",text);if(!ok)++errs;};
    Vector3 zero{};
    check(worldLabelOpacity(zero,{2.6f,0,0},deviceFullRange,deviceEndRange)==1.f &&
          worldLabelOpacity(zero,{4.f,0,0},deviceFullRange,deviceEndRange)==0.f,"device range cutoff/full near visibility");
    const float a=worldLabelOpacity(zero,{2.8f,0,0},deviceFullRange,deviceEndRange),b=worldLabelOpacity(zero,{3.3f,0,0},deviceFullRange,deviceEndRange),c=worldLabelOpacity(zero,{3.8f,0,0},deviceFullRange,deviceEndRange);
    check(a>b&&b>c&&a<1.f&&c>0.f&&fabsf(b-.5f)<.001f,"device distance fades monotonically without boundary jump");
    check(worldLabelOpacity(zero,{2.4f,0,0},portFullRange,portEndRange)==0.f&&worldLabelOpacity(zero,{2.4f,0,0},activePortFullRange,activePortEndRange)>0.f,"near active connector retains extra local range only");
    check(worldLabelOpacity(zero,{0,0,9},deviceFullRange,deviceEndRange)==0.f&&worldLabelOpacity(zero,{0,5,0},deviceFullRange,deviceEndRange)==0.f,"remote labels omitted in three dimensions");
    DeviceInfo server;server.kind="server";server.body={0,1.3f,0};server.labelPos={.42f,1.685f,0};
    check(vlen(vsub(worldDeviceLabelAnchor(server),server.labelPos))<.001f&&vlen(vsub(worldDeviceLabelAnchor(server),server.body))<.65f,
          "server label uses the live upper patch assembly mount, not a hardcoded full-rack height");
    Port p;p.pos={0,1,0};p.normal={0,0,1};check(portFacesViewer(p,{0,1,1})&&!portFacesViewer(p,{0,1,-1}),"rear-facing Ethernet label hidden behind its port plane");
    const int pcPort=findPort("pc1","eth0");
    if(pcPort>=0){const Port& physical=gPorts[pcPort];const auto contact=vadd(physical.pos,vmul(physical.normal,.025f));
        const auto front=vadd(contact,vmul(physical.normal,.8f)),back=vsub(contact,vmul(physical.normal,.8f));
        check(!plugSightBlocked(front,contact,.055f)&&plugSightBlocked(back,contact,.055f),"actual PC case hides rear-view port label but permits its front face");
    }else check(false,"initial physical PC connector exists");
    PillStyle st;st.bg={10,20,30,200};st.border={80,90,100,150};st.text={200,210,220,250};fadePill(st,.5f);
    check(st.bg.a==100&&st.border.a==75&&st.text.a==125,"all label layers fade together without bright border artifacts");
    return errs;
}
