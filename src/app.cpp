// app.cpp — игровое взаимодействие с миром: выбор/соединение портов, F, ноутбук, справка.
#include "app.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "world.hpp"
#include "player.hpp"
#include "workshop.hpp"
#include "parcels.hpp"
#include "cabling.hpp"
#include "servicebench.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"

void addToast(const std::string& text, Color color) {
    gToasts.push_back({text, gTime, color});
    if (gToasts.size() > 4) gToasts.erase(gToasts.begin());
}

void updateInteraction() {
    bool pressUse    = IsKeyPressed(settingsKey(GameAction::Use)) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool pressCut    = IsKeyPressed(settingsKey(GameAction::Cut));
    bool pressCancel = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsKeyPressed(settingsKey(GameAction::Cancel));

    if (IsKeyPressed(KEY_F1)) uiToggleHelp();
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (gPending >= 0) {
            gPending = -1;
            addToast("Выбор отменён", {150, 168, 190, 255});
        } else if (uiHelpOpen()) {
            uiCloseHelp();
        } else {
            settingsOpen();
        }
        return;
    }

    // Ноутбук можно достать в любой момент, когда открыт только мир (не справка / не окно).
    if (!uiHelpOpen() && (IsKeyPressed(settingsKey(GameAction::Laptop)) || IsKeyPressed(KEY_GRAVE))) {
        uiOpenLaptop();
        return;
    }

    if (uiHelpOpen()) {
        if (pressUse || pressCancel) uiCloseHelp();
        return;
    }

    // F — открыть окно устройства под прицелом (обзор / приложения / терминал)
    if (IsKeyPressed(settingsKey(GameAction::Device)) && gHoverDev >= 0) {
        if (gDevs[gHoverDev].kind=="pc"){
            addToast("Наведите прицел на экран подключённого монитора и нажмите F.",NC_AMBER);
        } else uiOpenPanel(gHoverDev);
        return;
    }

    // C — достать ноутбук и сразу подключиться к устройству под прицелом
    if (IsKeyPressed(settingsKey(GameAction::Terminal)) && gHoverDev >= 0) {
        uiOpenLaptop();
        uiLaptopExecute("connect " + gDevs[gHoverDev].id);
        return;
    }

    if (pressCancel && gPending >= 0) {
        addToast("Выбор отменён: " + portTitle(gPending), {150, 168, 190, 255});
        gPending = -1;
        return;
    }

    if (pressUse && gHover >= 0) {
        Port& h = gPorts[gHover];
        if (gPending < 0) {
            if (h.link < 0) {
                gPending = gHover;
                addToast("Выбран " + portTitle(gHover) + " — теперь выбери второй порт", {110, 230, 255, 255});
            } else {
                addToast("Порт " + portTitle(gHover) + " занят — нажми " + settingsKeyName(GameAction::Cut) + ", чтобы отключить кабель", {255, 190, 90, 255});
            }
        } else if (gHover == gPending) {
            gPending = -1;
        } else if (h.link >= 0) {
            addToast("Порт " + portTitle(gHover) + " уже занят", {255, 190, 90, 255});
        } else {
            std::string a = portTitle(gPending), b = portTitle(gHover);
            if (connectPorts(gPending, gHover)) {
                gPending = -1;
                addToast("Соединено: " + a + "  ↔  " + b, {96, 240, 142, 255});
            }
        }
    }

    if (pressCut && gHover >= 0 && gPorts[gHover].link >= 0) {
        std::string txt = "Отключено: " + portTitle(gHover) + "  ↔  " + portTitle(gPorts[gHover].link);
        disconnectPort(gHover);
        if (gPending == gHover) gPending = -1;
        addToast(txt, {255, 190, 90, 255});
    }
}

// Route a single input frame to exactly one context, shared by live play and scripted UI tests.
void gameInputTick(float dt) {
    const bool panel = uiPanelOpen(), laptop = uiLaptopOpen(), placing = workshopPlacementActive();
    bool consumed = false;
    if (!gShotMode) {
        if (serviceActive()) { serviceUpdate(dt); consumed = true; }
        else if (settingsIsOpen()) { settingsUpdate(); consumed = true; }
        else if (workshopIsOpen()) { workshopUpdate(); consumed = true; }
        else if (panel) { uiUpdatePanel(); consumed = true; }
        else if (laptop) { uiUpdateLaptop(); consumed = true; }
        else if (!placing && uiHelpOpen() && IsKeyPressed(KEY_ESCAPE)) { uiCloseHelp(); consumed = true; }
        else if (!placing && !cablingHasPending() && !uiHelpOpen() && gPending < 0 && IsKeyPressed(KEY_ESCAPE)) { settingsOpen(); consumed = true; }
        else if (!placing && !uiHelpOpen() && IsKeyPressed(KEY_F2)) { settingsOpenKnowledge(); consumed = true; }
    }
    bool world = !consumed && !panel && !laptop && !settingsIsOpen() && !workshopIsOpen();
    const bool inputOk = world && !gShotMode && !uiHelpOpen();
    playerUpdate(std::min(0.05f, dt), inputOk, inputOk);
    Camera3D cam = playerCamera();
    Vector3 fwd = playerForward();
    if(world && serverMoveActive()){
        gHover=gHoverDev=gPending=-1;serverMoveUpdate();
        if(!gShotMode&&IsKeyPressed(KEY_G))serverMoveHandleG();
    } else if (world && pcCarryActive()) {
        gHover=gHoverDev=gPending=-1; pcCarryUpdate();
        if (!gShotMode && IsKeyPressed(KEY_G)) pcCarryHandleG();
    } else if (world && placing) {
        // Walking and looking still work, but the placement confirm cannot operate Ethernet or open a panel.
        gHover = gHoverDev = gPending = -1;
        if (!gShotMode) workshopPlacementUpdate();
    } else if (world) {
        gHover = uiHelpOpen() ? -1 : pickHover(cam, fwd);
        gHoverDev = uiHelpOpen() ? -1 : pickHoverDevice(cam, fwd, gHover);
        if (!gShotMode) {
            if(!uiHelpOpen()){
                if(IsKeyPressed(KEY_T) && workshopDeployHeldCase()){addToast("Корпус в руках. Наведите на сервисный стол и нажмите G.", NC_GREEN);return;}
                if (parcelsInput()) return;
                if(IsKeyPressed(KEY_G)&&(serverMoveHandleG()||pcCarryHandleG()))return;
                if(cablingUpdate(cam,fwd,gHover,gPending)) return;
                workshopUpdate();
            }
            if (!workshopIsOpen() && !serviceActive() && !workshopPlacementActive()) updateInteraction();
        }
    } else { gHover = -1; gHoverDev = -1; }
}
