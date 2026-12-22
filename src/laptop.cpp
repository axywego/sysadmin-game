#include "workshop.hpp"
// laptop.cpp — носимый ноутбук-консоль администратора: подключение к устройствам
// (коммутатор, роутер, PC...) и выполнение их команд через удалённый терминал.
#include "ui.hpp"
#include "ui_draw.hpp"
#include "app.hpp"
#include "player.hpp"
#include "cli.hpp"
#include "config.hpp"
#include "tickets.hpp"

namespace {
const float LAP_LINE_H = 20.0f;

bool sLapOpen = false;
int  sLapDev = -1;         // устройство, к которому подключён ноутбук (-1 = консоль ноутбука)
int  sLapHoverDev = -1;    // устройство под прицелом в момент открытия (для команды connect без аргумента)
std::vector<NetLine> sLapLines;
int  sLapScroll = 0;
std::string sLapInput;
std::vector<std::string> sLapHist;
int  sLapHistPos = -1;

struct LaptopLayout {
    Rectangle base{}, bezel{}, screen{}, title{}, log{}, input{}, close{};
    float innerX = 0, innerY = 0;
    int   visible = 1;
};

LaptopLayout laptopLayout(float W, float H) {
    LaptopLayout L{};
    float w = std::min(W - 64.0f, 940.0f);
    float scrH = std::min(360.0f, H * 0.50f);
    float baseH = 78.0f;
    L.base    = {(W - w) * 0.5f - 16, H - 30.0f - baseH, w + 32, baseH};
    L.bezel   = {(W - w) * 0.5f, L.base.y - scrH + 4, w, scrH};
    L.screen  = {L.bezel.x + 12, L.bezel.y + 12, L.bezel.width - 24, L.bezel.height - 24};
    L.title   = {L.screen.x, L.screen.y, L.screen.width, 36};
    L.close   = {L.title.x + L.title.width - 114, L.title.y + 6, 104, 24};
    L.log     = {L.screen.x, L.title.y + L.title.height, L.screen.width, L.screen.height - L.title.height - 38};
    L.input   = {L.screen.x, L.screen.y + L.screen.height - 38, L.screen.width, 38};
    L.visible = std::max(1, (int)((L.log.height - 10.0f) / LAP_LINE_H));
    return L;
}

void lapPush(const NetLine& l) {
    sLapLines.push_back(l);
    if (sLapLines.size() > 500) sLapLines.erase(sLapLines.begin(), sLapLines.begin() + 150);
}

std::string lapPrompt() {
    if (sLapDev >= 0 && sLapDev < (int)gDevs.size()) return cliPrompt(sLapDev);
    return "laptop> ";
}

void clampLapScroll() {
    LaptopLayout L = laptopLayout((float)GetScreenWidth(), (float)GetScreenHeight());
    int maxScroll = std::max(0, (int)sLapLines.size() - L.visible);
    sLapScroll = std::max(0, std::min(sLapScroll, maxScroll));
}

std::string lapDevSummary(const DeviceInfo& d) {
    int linked = 0;
    for (int pi : d.ports) if (gPorts[pi].link >= 0) linked++;
    std::string info;
    if (d.kind != "switch") {
        for (int pi : d.ports) {
            const Port& p = gPorts[pi];
            if (p.ip) {
                info = fmt("%s %s", p.name.c_str(), ipStrCidr(p.ip, p.mask).c_str());
                int more = 0;
                for (int pj : d.ports) if (pj != pi && gPorts[pj].ip) more++;
                if (more) info += fmt(" (+%d)", more);
                break;
            }
        }
        if (info.empty()) {
            for (int pi : d.ports)
                if (gPorts[pi].dhcp) { info = fmt("%s авто (нет адреса)", gPorts[pi].name.c_str()); break; }
        }
        if (info.empty()) info = "без IP";
    } else {
        info = "L2-коммутация";
    }
    return fmt("%s · порты %d/%d · %s", devKindRu(d.kind), linked, (int)d.ports.size(), info.c_str());
}

void lapListDevices(std::vector<NetLine>& out) {
    out.push_back({"Устройства в сети офиса:", NC_CYAN});
    for (int i = 0; i < (int)gDevs.size(); i++) {
        const DeviceInfo& d = gDevs[i];
        std::string head = fmt("  %s %s %s  ", padRight(d.id, 6).c_str(), padRight(d.label, 6).c_str(),
                               padRight(d.hostname, 8).c_str());
        bool here = (i == sLapDev);
        out.push_back({head + lapDevSummary(d) + (here ? "   ← текущее" : ""), here ? NC_CYAN : NC_WHITE});
    }
    out.push_back({"Подключиться: connect <id>  ·  например: connect sw1", NC_DIM});
}

void lapHelp(std::vector<NetLine>& out) {
    out.push_back({"Удалённая диагностическая консоль администратора:", NC_CYAN});
    out.push_back({"  help                      эта справка", NC_WHITE});
    out.push_back({"  devices                   список устройств, портов и адресов", NC_WHITE});
    out.push_back({"  connect <id|имя>          подключиться к устройству (sw1, r1, pc1, pc2, srv1, prn1)", NC_WHITE});
    out.push_back({"  connect                   подключиться к устройству, на которое смотришь в офисе", NC_WHITE});
    out.push_back({"  disconnect                отключиться от устройства", NC_WHITE});
    out.push_back({"  clear                     очистить экран", NC_WHITE});
    out.push_back({"  exit                      убрать ноутбук (или Esc)", NC_WHITE});
    out.push_back({"После connect доступны удалённые команды CLI устройства (без рабочего стола): enable → configure terminal → interface / vlan / ip route.", NC_DIM});
    out.push_back({"Полезное: show running-config · write memory · ping <ip|имя> · nslookup <имя> · dhcp status.", NC_DIM});
    out.push_back({"Подсказка: наведись на устройство в офисе и нажми C — ноутбук сразу подключится к нему.", NC_DIM});
}

void lapConnect(int target, std::vector<NetLine>& out) {
    if (!workshopBooted(target)) {
        out.push_back({"Устройство выключено: проверь питание и комплектующие.", NC_AMBER});
        return;
    }
    sLapDev = target;
    const DeviceInfo& D = gDevs[target];
    int linked = 0;
    for (int pi : D.ports) if (gPorts[pi].link >= 0) linked++;
    out.push_back({fmt("Подключено к %s (%s) · %s · порты %d/%d",
                       D.label.c_str(), D.hostname.c_str(), devKindRu(D.kind), linked, (int)D.ports.size()), NC_GREEN});
    out.push_back({"Введи help — команды устройства; disconnect — вернуться в консоль ноутбука.", NC_DIM});
}
}  // namespace

bool uiLaptopOpen()      { return sLapOpen; }
bool uiLaptopConnected() { return sLapOpen && sLapDev >= 0; }
int  uiLaptopDev()       { return sLapOpen ? sLapDev : -1; }

std::string uiLaptopLogText() {
    std::string all;
    for (const NetLine& l : sLapLines) { all += l.text; all += "\n"; }
    return all;
}

void uiCloseLaptop() {
    if (!sLapOpen) return;
    sLapOpen = false;
    sLapDev = -1;
    sLapHoverDev = -1;
    sLapInput.clear();
    sLapHistPos = -1;
    sLapScroll = 0;
    if (!gShotMode) {
        DisableCursor();
        playerSuppressLook(0.30);
    }
}

void uiOpenLaptop() {
    if (sLapOpen) return;
    if (uiPanelOpen()) uiClosePanel();
    if (uiHelpOpen()) uiSetHelp(false);
    gPending = -1;
    sLapOpen = true;
    sLapDev = -1;
    sLapHoverDev = gHoverDev;
    sLapLines.clear();
    sLapScroll = 0;
    sLapInput.clear();
    sLapHist.clear();
    sLapHistPos = -1;
    lapPush({"SYSADMIN-OS · удалённая диагностика", NC_CYAN});
    lapPush({"Служебный диагностический канал симуляции, только CLI. 'help' — команды, 'devices' — устройства.", NC_DIM});
    lapPush({"", NC_WHITE});
    if (!gShotMode) {
        drainChars();
        EnableCursor();
    }
}

void uiToggleLaptop() {
    if (sLapOpen) uiCloseLaptop();
    else uiOpenLaptop();
}

void uiLaptopExecute(const std::string& cmdRaw) {
    if (!sLapOpen) return;
    std::string cmd = strTrim(cmdRaw);
    if (cmd.empty()) return;

    std::vector<std::string> tok = splitWs(cmd);
    std::string c0 = strLower(tok[0]);
    if (c0 == "clear" || c0 == "cls") {
        sLapLines.clear();
        sLapScroll = 0;
        return;
    }
    if (sLapHist.empty() || sLapHist.back() != cmd) sLapHist.push_back(cmd);
    if (sLapHist.size() > 60) sLapHist.erase(sLapHist.begin());

    std::string prompt = lapPrompt();          // prompt до выполнения: показывает, куда ушла команда
    lapPush({prompt + cmd, {156, 176, 200, 255}});

    std::vector<NetLine> out;
    bool clear = false, close = false;

    if (c0 == "devices" || c0 == "ls" || c0 == "list") {
        lapListDevices(out);
    } else if (c0 == "connect" || c0 == "ssh" || c0 == "c") {
        int target = -1;
        if (tok.size() >= 2) {
            target = findDeviceByName(tok[1]);
            if (target < 0) {
                out.push_back({fmt("Устройство '%s' не найдено. Список: devices", tok[1].c_str()), NC_RED});
            }
        } else if (sLapHoverDev >= 0) {
            target = sLapHoverDev;
        } else {
            out.push_back({"Укажи устройство: connect <id>  (список: devices)", NC_DIM});
            out.push_back({"Или наведись на устройство в офисе и нажми C.", NC_DIM});
        }
        if (target >= 0) lapConnect(target, out);
    } else if (c0 == "disconnect") {
        if (sLapDev < 0) {
            out.push_back({"Ноутбук ни к чему не подключён.", NC_AMBER});
        } else {
            out.push_back({fmt("Отключено от %s.", gDevs[sLapDev].label.c_str()), NC_CYAN});
            sLapDev = -1;
        }
    } else if (c0 == "exit" || c0 == "quit") {
        if (sLapDev >= 0) {
            out.push_back({fmt("Сеанс с %s завершён. Консоль ноутбука.", gDevs[sLapDev].label.c_str()), NC_CYAN});
            sLapDev = -1;
        } else {
            close = true;
        }
    } else if (sLapDev < 0) {
        if (c0 == "help" || c0 == "?") {
            lapHelp(out);
        } else {
            out.push_back({fmt("Ноутбук не подключён к устройству — команда '%s' не выполнена.", tok[0].c_str()), NC_AMBER});
            out.push_back({"Сначала: connect <id>  (например, connect sw1) · список: devices", NC_DIM});
        }
    } else {
        if (c0 == "logout" || c0 == "back") {
            out.push_back({fmt("Сеанс с %s завершён. Консоль ноутбука.", gDevs[sLapDev].label.c_str()), NC_CYAN});
            sLapDev = -1;
        } else {
            if (!workshopBooted(sLapDev)) {
                out.push_back({"Связь потеряна: устройство не работает.", NC_AMBER});
                sLapDev = -1;
            } else runCliCommand(sLapDev, cmd, out, clear, close);
            if (close) {                        // на всякий случай: exit перехвачен выше
                close = false;
                out.push_back({fmt("Сеанс с %s завершён. Консоль ноутбука.", gDevs[sLapDev].label.c_str()), NC_CYAN});
                sLapDev = -1;
            }
        }
    }

    if (clear) {
        sLapLines.clear();
        sLapScroll = 0;
        return;
    }
    if (close) {
        uiCloseLaptop();
        return;
    }
    for (const NetLine& l : out) lapPush(l);
    lapPush({"", NC_WHITE});
    sLapScroll = 0;
}

void uiUpdateLaptop() {
    if (!sLapOpen) return;
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    LaptopLayout L = laptopLayout(W, H);
    Vector2 mp = GetMousePosition();

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, L.close)) {
        uiCloseLaptop();
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        uiCloseLaptop();
        return;
    }
    int wheel = (int)GetMouseWheelMove();
    if (wheel > 0) sLapScroll += 3;
    else if (wheel < 0) sLapScroll -= 3;
    if (IsKeyPressed(KEY_PAGE_UP)) sLapScroll += 6;
    if (IsKeyPressed(KEY_PAGE_DOWN)) sLapScroll -= 6;

    textHistoryTick(sLapInput, sLapHist, sLapHistPos);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        std::string cmd = strTrim(sLapInput);
        sLapInput.clear();
        sLapHistPos = -1;
        if (!cmd.empty()) {
            uiLaptopExecute(cmd);
            if (!sLapOpen) return;
        } else {
            lapPush({lapPrompt(), NC_WHITE});
            sLapScroll = 0;
        }
    }
    clampLapScroll();
}

// ═══════════════════════════ ОТРИСОВКА ═══════════════════════════
void uiDrawLaptop() {
    if (!sLapOpen) return;
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    LaptopLayout L = laptopLayout(W, H);
    Vector2 mp = GetMousePosition();

    DrawRectangle(0, 0, (int)W, (int)H, {0, 0, 0, 120});

    // ── крышка-экран ──
    DrawRectangleRounded({L.bezel.x + 5, L.bezel.y + 7, L.bezel.width, L.bezel.height}, 0.03f, 8, {0, 0, 0, 130});
    DrawRectangleRounded(L.bezel, 0.03f, 8, {17, 20, 27, 255});
    DrawRectangleRoundedLinesEx(L.bezel, 0.03f, 8, 1.6f, {68, 88, 116, 235});
    DrawCircle((int)(L.bezel.x + L.bezel.width * 0.5f), (int)(L.bezel.y + 6), 2.0f, {70, 80, 96, 255});

    // ── экран ──
    DrawRectangleRounded(L.screen, 0.012f, 6, {6, 11, 16, 255});
    DrawRectangleRoundedLinesEx(L.screen, 0.012f, 6, 1.2f, {34, 52, 72, 255});

    // шапка экрана
    DrawRectangle((int)L.title.x + 1, (int)L.title.y + 1, (int)L.title.width - 2, (int)L.title.height - 2, {11, 22, 32, 255});
    DrawRectangle((int)L.title.x, (int)(L.title.y + L.title.height), (int)L.title.width, 1, {36, 54, 74, 255});
    DrawCircle((int)(L.title.x + 20), (int)(L.title.y + 18), 5.0f, sLapDev >= 0 ? Color{96, 240, 150, 255} : Color{110, 130, 156, 255});
    DrawStr(gFontBold, 14, "SYSADMIN-OS", L.title.x + 32, L.title.y + 9, {206, 236, 250, 255});
    float tw = MeasureStr(gFontBold, 14, "SYSADMIN-OS").x;
    DrawStr(gFontReg, 13, "· удалённая диагностическая консоль", L.title.x + 32 + tw + 7, L.title.y + 10, {126, 152, 180, 240});

    // индикатор подключения слева от кнопки закрытия
    std::string conn = (sLapDev >= 0)
        ? fmt("%s · %s", gDevs[sLapDev].label.c_str(), gDevs[sLapDev].hostname.c_str())
        : std::string("нет подключения");
    float cw = MeasureStr(gFontMono, 12, conn).x;
    Rectangle pill = {L.close.x - 10 - (cw + 30), L.close.y + 1, cw + 30, 22};
    DrawRectangleRounded(pill, 0.5f, 8, sLapDev >= 0 ? Color{14, 46, 38, 255} : Color{34, 28, 18, 255});
    DrawRectangleRoundedLinesEx(pill, 0.5f, 8, 1.1f, sLapDev >= 0 ? Color{96, 220, 160, 200} : Color{170, 140, 80, 190});
    DrawCircle((int)(pill.x + 12), (int)(pill.y + 11), 4.0f, sLapDev >= 0 ? Color{96, 240, 150, 255} : Color{190, 156, 84, 255});
    DrawStr(gFontMono, 12, conn, pill.x + 21, pill.y + 4, sLapDev >= 0 ? Color{180, 246, 208, 255} : Color{214, 190, 138, 255});

    // кнопка закрытия
    bool closeHov = CheckCollisionPointRec(mp, L.close);
    DrawRectangleRounded(L.close, 0.35f, 8, closeHov ? Color{70, 30, 34, 255} : Color{20, 28, 40, 255});
    DrawRectangleRoundedLinesEx(L.close, 0.35f, 8, 1.1f, closeHov ? Color{255, 130, 120, 255} : Color{68, 84, 108, 220});
    DrawStrCentered(gFontMono, 12, "Esc  закрыть", L.close.x + L.close.width * 0.5f,
                    L.close.y + L.close.height * 0.5f, closeHov ? Color{255, 194, 188, 255} : Color{170, 188, 210, 255});

    // лог
    int n = (int)sLapLines.size();
    int visible = L.visible;
    int maxScroll = std::max(0, n - visible);
    int scroll = std::max(0, std::min(sLapScroll, maxScroll));
    int start = std::max(0, n - visible - scroll);
    int end = std::min(n, start + visible);
    BeginScissorMode((int)L.log.x, (int)L.log.y, (int)L.log.width, (int)L.log.height);
    for (int i = start; i < end; i++)
        DrawStr(gFontMono, 15, sLapLines[i].text, L.log.x + 16, L.log.y + 5 + (i - start) * LAP_LINE_H, sLapLines[i].color);
    EndScissorMode();

    if (n > visible) {
        float trackH = L.log.height - 8;
        float thumbH = std::max(24.0f, trackH * (float)visible / (float)n);
        float t = (maxScroll > 0) ? 1.0f - (float)scroll / (float)maxScroll : 1.0f;
        float thumbY = L.log.y + 4 + (trackH - thumbH) * t;
        DrawRectangleRounded({L.screen.x + L.screen.width - 9, thumbY, 4, thumbH}, 0.5f, 4, {72, 96, 126, 220});
    }

    // строка ввода
    DrawRectangle((int)L.input.x + 1, (int)L.input.y, (int)L.input.width - 2, 1, {36, 54, 74, 255});
    std::string prompt = lapPrompt();
    Color pc = (sLapDev >= 0) ? NC_GREEN : NC_CYAN;
    DrawStr(gFontMono, 16, prompt, L.input.x + 16, L.input.y + 9, pc);
    float pw = MeasureStr(gFontMono, 16, prompt).x;
    DrawStr(gFontMono, 16, sLapInput, L.input.x + 16 + pw, L.input.y + 9, NC_WHITE);
    if (fmodf((float)gTime, 1.0f) < 0.55f) {
        float iw = MeasureStr(gFontMono, 16, sLapInput).x;
        DrawRectangle((int)(L.input.x + 17 + pw + iw), (int)(L.input.y + 11), 2, 16, NC_CYAN);
    }

    // ── основание с клавиатурой ──
    DrawRectangleRounded({L.base.x + 5, L.base.y + 7, L.base.width, L.base.height}, 0.12f, 8, {0, 0, 0, 130});
    DrawRectangleRounded(L.base, 0.12f, 8, {30, 34, 44, 255});
    DrawRectangleRoundedLinesEx(L.base, 0.12f, 8, 1.5f, {78, 94, 118, 230});
    DrawRectangleRounded({L.base.x + L.base.width * 0.5f - 80, L.base.y - 3, 160, 8}, 0.5f, 6, {48, 56, 72, 255});

    const float kx = L.base.x + 22, ky = L.base.y + 14;
    const float kbW = L.base.width * 0.72f;
    const int slots = 14;
    const float gap = 4.0f, keyH = 12.0f;
    const float keyW = (kbW - gap * (slots - 1)) / slots;
    for (int row = 0; row < 3; row++) {
        float y = ky + row * (keyH + gap);
        if (row < 2) {
            for (int s = 0; s < slots; s++) DrawRectangleRounded({kx + s * (keyW + gap), y, keyW, keyH}, 0.35f, 4, {56, 65, 82, 255});
        } else {
            for (int s = 0; s < 4; s++) DrawRectangleRounded({kx + s * (keyW + gap), y, keyW, keyH}, 0.35f, 4, {56, 65, 82, 255});
            float spaceX = kx + 4 * (keyW + gap);
            float spaceW = 6 * keyW + 5 * gap;
            DrawRectangleRounded({spaceX, y, spaceW, keyH}, 0.35f, 4, {68, 78, 98, 255});
            for (int s = 10; s < slots; s++) DrawRectangleRounded({kx + s * (keyW + gap), y, keyW, keyH}, 0.35f, 4, {56, 65, 82, 255});
        }
    }

    // тачпад
    float tx = kx + kbW + 22;
    float tw2 = L.base.x + L.base.width - 22 - tx;
    Rectangle pad = {tx, ky, tw2, keyH * 3 + gap * 2};
    DrawRectangleRounded(pad, 0.18f, 6, {36, 42, 54, 255});
    DrawRectangleRoundedLinesEx(pad, 0.18f, 6, 1.1f, {74, 88, 110, 220});
    DrawRectangle((int)pad.x + 6, (int)(pad.y + pad.height - 12), (int)pad.width - 12, 1, {64, 76, 96, 220});
    DrawRectangle((int)(pad.x + pad.width * 0.5f), (int)(pad.y + pad.height - 11), 1, 10, {64, 76, 96, 220});

    // подсказка под ноутбуком
    const char* hint = "Enter — выполнить  ·  ↑ / ↓ — история команд  ·  колесо — прокрутка  ·  Esc — убрать ноутбук";
    DrawStrCentered(gFontReg, 13, hint, W * 0.5f, H - 17.0f, {136, 154, 176, 235});
}
