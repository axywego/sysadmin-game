#include "assets3d.hpp"
#include "startup.hpp"
#include "window_decor.hpp"
// main.cpp — точка входа: разбор аргументов, самопроверка сетевой логики и главный цикл.
// Вся игровая логика разнесена по модулям в src/ (см. README.md).
#include "core.hpp"
#include "network.hpp"
#include "world.hpp"
#include "app.hpp"
#include "player.hpp"
#include "ui.hpp"
#include "ui_draw.hpp"
#include "cli.hpp"
#include "config.hpp"
#include "tickets.hpp"
#include "settings.hpp"
#include "workshop.hpp"
#include "parcels.hpp"
#include "servicebench.hpp"
#include "cabling.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"
#include "render.hpp"
#include "benchmark_scene.hpp"
#include <numeric>

int runSelfTests();
int runUiAcceptance();

namespace {
void applyLinks(const std::vector<std::pair<std::string, std::string>>& links) {
    auto splitSpec = [](const std::string& spec, std::string& d, std::string& p) {
        size_t pos = spec.find(':');
        if (pos == std::string::npos) { d = spec; p = ""; }
        else { d = spec.substr(0, pos); p = spec.substr(pos + 1); }
    };
    for (const auto& l : links) {
        std::string da, pa, db, pb;
        splitSpec(l.first, da, pa);
        splitSpec(l.second, db, pb);
        if (!connectByName(da.c_str(), pa.c_str(), db.c_str(), pb.c_str()))
            TraceLog(LOG_WARNING, "cannot link %s <-> %s", l.first.c_str(), l.second.c_str());
    }
}

void printUsage() {
    printf("Usage: sao [--no-help] [--link dev:port dev:port ...] [--pending dev:port]\n"
           "           [--panel dev[:overview|apps|term]] [--cmd \"ipconfig\" ...]\n"
           "           [--laptop] [--lcmd \"connect sw1\" ...]\n"
           "           [--pos x z] [--look x y z] [--shot out.png] [--startup-shot out.png] [--frames N]\n"
           "           [--config sao.conf] [--noconfig] [--selftest] [--ui-test] [--benchmark N] [--benchmark-populated] [--legacy-geometry] [--view shop|hardware|delivery|pause|knowledge] [--hidden]\n"
           "  --config FILE     файл конфигурации (по умолчанию sao.conf, загружается при старте)\n"
           "  --noconfig        не загружать сохранённую конфигурацию\n"
           "  --panel dev:apps  открыть устройство на вкладке «Приложения» (pc1 — сетевые настройки, r1 — DHCP)\n"
           "  --panel dev:term  вкладка «Терминал»; --cmd выполняет команды по очереди\n"
           "  --laptop          открыть носимый ноутбук; --lcmd выполняет его команды (connect, devices, ...)\n");
}
}  // namespace

int main(int argc, char** argv) {
    std::string shotPath, startupShot, pendingSpec, panelSpec, view;
    bool helpOff = false, hasPos = false, hasLook = false, selfTest = false, laptopFlag = false, noConfig = false;
    float px = 0, pz = 3.9f, lx = 0, ly = 0, lz = 0;
    int shotFrames = 12, benchFrames = 0, shotWidth = 1280, shotHeight = 720;
    bool hidden = false, legacyGeometry = false, uiAcceptance = false, populated = false;
    std::vector<std::pair<std::string, std::string>> extraLinks;
    std::vector<std::string> scriptCmds, laptopCmds;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if(a=="--art-test")return runArtAcceptance(nullptr);
        if(a=="--art-gallery" && i+1<argc)return runArtAcceptance(argv[i+1]);
        if (a == "--shot" && i + 1 < argc) shotPath = argv[++i];
        else if (a == "--startup-shot" && i + 1 < argc) startupShot = argv[++i];
        else if (a == "--shot-size" && i + 2 < argc) { shotWidth = std::clamp(atoi(argv[++i]),960,3840); shotHeight = std::clamp(atoi(argv[++i]),540,2160); }
        else if (a == "--view" && i + 1 < argc) view = argv[++i];
        else if (a == "--pos" && i + 2 < argc) { px = (float)atof(argv[++i]); pz = (float)atof(argv[++i]); hasPos = true; }
        else if (a == "--look" && i + 3 < argc) { lx = (float)atof(argv[++i]); ly = (float)atof(argv[++i]); lz = (float)atof(argv[++i]); hasLook = true; }
        else if (a == "--pending" && i + 1 < argc) pendingSpec = argv[++i];
        else if (a == "--link" && i + 2 < argc) { std::string x = argv[++i]; extraLinks.push_back({x, argv[++i]}); }
        else if (a == "--panel" && i + 1 < argc) panelSpec = argv[++i];
        else if (a == "--cmd" && i + 1 < argc) scriptCmds.push_back(argv[++i]);
        else if (a == "--laptop") laptopFlag = true;
        else if (a == "--lcmd" && i + 1 < argc) laptopCmds.push_back(argv[++i]);
        else if (a == "--frames" && i + 1 < argc) shotFrames = atoi(argv[++i]);
        else if (a == "--benchmark" && i + 1 < argc) benchFrames = std::max(1, std::min(10000, atoi(argv[++i])));
        else if (a == "--hidden") hidden = true;
        else if (a == "--benchmark-populated") populated = true;
        else if (a == "--ui-test") uiAcceptance = true;
        else if (a == "--legacy-geometry") legacyGeometry = true;
        else if (a == "--no-help") helpOff = true;
        else if (a == "--noconfig") noConfig = true;
        else if (a == "--config" && i + 1 < argc) gConfigPath = argv[++i];
        else if (a == "--selftest") selfTest = true;
        else if (a == "--help") { printUsage(); return 0; }
    }

    if (populated && !benchFrames) { std::fprintf(stderr,"--benchmark-populated requires --benchmark N\n"); return 2; }
    if (selfTest) return runSelfTests();
    if (uiAcceptance) return runUiAcceptance();

    SetTraceLogLevel(LOG_WARNING);
    const bool scripted = benchFrames > 0 || !shotPath.empty() || !startupShot.empty();
    renderSetLegacyGeometry(legacyGeometry && benchFrames > 0);
    if (!scripted) settingsLoad();
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE |
                   ((hidden && scripted) ? FLAG_WINDOW_HIDDEN | FLAG_WINDOW_ALWAYS_RUN : 0));
    InitWindow(scripted ? shotWidth : 1280, scripted ? shotHeight : 720, "SysAdmin — TechnoLab");
    if (!IsWindowReady()) return 2;
    SetWindowMinSize(960, 540);
    SetExitKey(KEY_NULL);          // Esc обрабатываем сами: он не должен закрывать окно raylib
    if (!scripted) settingsApply();
    // Respect the user's resolution and fullscreen mode immediately, but do not
    // impose frame pacing while actual resource uploads are being completed.
    ClearWindowState(FLAG_VSYNC_HINT);
    SetTargetFPS(0);
    StartupScreen startup(startupShot);
    const auto stopStartup=[&](int code=0){
        startup.release(); unloadWindowDecor(); unloadAssets3D(); CloseWindow();return code;
    };
    if(!startup.frame(1,0,1,"interface / fonts"))return stopStartup();
    uiLoadFonts();
    startup.fontsReady();
    if(!startup.frame(1,1,1,"interface / fonts"))return stopStartup();

    if(!startup.frame(2,0,1,"scene / topology / saved session"))return stopStartup();
    buildScene();
    uiSetHelp(!helpOff && !benchFrames);
    gShotMode = scripted;
    if (!noConfig && !populated && configFileExists(gConfigPath) && configLoad(gConfigPath)) cliResetAll();
    if (populated && !prepareBenchmarkScene()) { std::fprintf(stderr,"Incomplete benchmark fixture\n"); return stopStartup(2); }
    applyLinks(extraLinks);
    if(!startup.frame(2,1,1,"scene / topology / saved session"))return stopStartup();

    const auto art=preloadAssets3D([&](const AssetPreloadProgress& progress){
        return startup.frame(3,progress.completed,progress.total,progress.item,progress.failed);
    });
    if(art.cancelled)return stopStartup();
    if(!startup.frame(4,0,2,"decor / textures",art.failed))return stopStartup();
    RoomDecor::loadRug();
    if(!startup.frame(4,1,2,"camera / controls / local applications",art.failed))return stopStartup();

    if (!pendingSpec.empty()) {
        size_t pos = pendingSpec.find(':');
        std::string d = (pos == std::string::npos) ? pendingSpec : pendingSpec.substr(0, pos);
        std::string p = (pos == std::string::npos) ? "" : pendingSpec.substr(pos + 1);
        gPending = findPort(d.c_str(), p.c_str());
    }
    if (hasPos) {
        gPlayer.feet.x = px;
        gPlayer.feet.z = pz;
    }
    resolveCollisions(gPlayer.feet.x, gPlayer.feet.z);
    if (hasLook) {
        float dx = lx - gPlayer.feet.x, dz = lz - gPlayer.feet.z, dy = ly - EYE;
        gPlayer.yaw = atan2f(dx, -dz);
        gPlayer.pitch = atan2f(dy, sqrtf(dx * dx + dz * dz));
    }

    // Автооткрытие окна устройства для скриншотов/тестов: --panel pc1[:tab] --cmd "..."
    if (!panelSpec.empty()) {
        std::string devId = panelSpec, tabName;
        size_t colon = panelSpec.find(':');
        if (colon != std::string::npos) { devId = panelSpec.substr(0, colon); tabName = panelSpec.substr(colon + 1); }
        int pd = findDevice(devId.c_str());
        if (pd < 0) TraceLog(LOG_WARNING, "unknown device for --panel: %s", devId.c_str());
        else {
            uiOpenPanel(pd);
            if (tabName == "apps" || tabName == "app" || tabName == "1") uiPanelSetTab(1);
            else if (tabName == "term" || tabName == "terminal" || tabName == "2") uiPanelSetTab(2);
            else if (!scriptCmds.empty()) uiPanelSetTab(2);
            for (const std::string& c : scriptCmds) {
                if (!uiPanelOpen()) break;
                uiPanelExecute(c);
            }
        }
    }

    // Автооткрытие ноутбука для скриншотов/тестов: --laptop --lcmd "connect sw1" ...
    if (laptopFlag) {
        uiOpenLaptop();
        for (const std::string& c : laptopCmds) {
            if (!uiLaptopOpen()) break;
            uiLaptopExecute(c);
        }
    }

    if (!view.empty()) {
        uiCloseHelp();
        if (view == "pause") settingsOpen();
        else if (view == "knowledge" || view == "camera" || view == "controls" || view == "screen") settingsOpenView(view);
        else if (view == "shop" || view == "delivery" || view == "hardware") workshopOpenView(view);
        else { std::fprintf(stderr, "Unknown --view: %s\n", view.c_str()); return stopStartup(2); }
    }

    if(!startup.frame(4,2,2,"ready / local simulation",art.failed))return stopStartup();
    if(!startupShot.empty()){
        std::printf("STARTUP assets=%d/%d fallbacks=%d screenshot=%s\n",art.loaded,art.total,art.failed,startup.captureSucceeded()?"PASS":"FAIL");
        if(!startup.captureSucceeded())return stopStartup(2);
        // QA can combine this with --shot/--benchmark; alone it ends after actual initialization.
        if(shotPath.empty()&&!benchFrames)return stopStartup();
    }
    startup.release();
    if(!scripted)settingsApply();
    // Захват курсора. После DisableCursor() указатель прыгает в центр — гасим
    // возможный скачок камеры по времени (см. playerSuppressLook).
    if (!gShotMode && !uiPanelOpen() && !uiLaptopOpen() && !settingsIsOpen() && !workshopIsOpen()) {
        DisableCursor();
        playerSuppressLook(0.25);
    }

    int frame = 0;
    double lastTicketCheck = -10.0, previousTime = GetTime();
    std::vector<double> samples;
    while (!gQuit && !WindowShouldClose()) {
        const double now = GetTime();
        const double elapsed = std::max(0.0, now - previousTime);
        previousTime = now;
        gameInputTick(static_cast<float>(elapsed));
        if (!settingsIsOpen()) {
            gTime += elapsed;
            dhcpTick(); parcelsTick(static_cast<float>(std::min(elapsed,.10)));
            if (gTime - lastTicketCheck > 0.4) { lastTicketCheck = gTime; ticketsRefresh(); }
        }
        Camera3D cam = serviceActive()?serviceCamera():playerCamera();
        Vector3 fwd = playerForward();

        BeginDrawing();
        ClearBackground({8, 10, 16, 255});
        if (benchFrames) renderStatsReset();
        if (!settingsIsOpen()) {
            BeginMode3D(cam);
            drawWorld((float)gTime, gHover, gPending);
            parcelsDrawWorld(); cablingDrawWorld(); if(serviceActive()) serviceDrawWorld();
            EndMode3D();
        }
        if (serviceActive()) serviceDrawHud();
        else if (settingsIsOpen()) settingsDraw();
        else if (workshopIsOpen()) workshopDrawOverlay();
        else if (workshopPlacementActive()) workshopPlacementHud();
        else if(serverMoveActive())serverMoveDrawHud();
        else if(pcCarryActive())pcCarryDrawHud();
        else {drawHud(cam, fwd); if (!uiHelpOpen() && !uiPanelOpen() && !uiLaptopOpen()){cablingDrawHud(); parcelsDrawHud();}}
        // Keep the frame meter out of the existing top-left HUD card.
        if (!settingsIsOpen() && !workshopIsOpen() && !uiPanelOpen() && !uiLaptopOpen()) DrawFPS(GetScreenWidth() - 105, GetScreenHeight() - 32);
        EndDrawing();

        frame++;
        if (benchFrames && frame > 20) {
            samples.push_back(1000.0 * (GetTime() - now));
            if ((int)samples.size() >= benchFrames) break;
        }
        if (!shotPath.empty() && frame >= std::max(1, shotFrames)) {
            Image image = LoadImageFromScreen();
            const bool saved = image.data && ExportImage(image, shotPath.c_str());
            UnloadImage(image);
            if (!saved) { CloseWindow(); return 3; }
            break;
        }
    }

    if (!samples.empty()) {
        const RenderWork w = renderStats();
        std::printf("geometry mode=%s boxes=%llu cables=%llu modeled_original_tris=%llu submitted_tris=%llu\n",
            legacyGeometry ? "legacy" : "optimized", (unsigned long long)w.boxes, (unsigned long long)w.cables,
            (unsigned long long)w.baselineTriangles, (unsigned long long)w.submittedTriangles);
        std::sort(samples.begin(), samples.end());
        const double mean = std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size();
        std::printf("benchmark frames=%zu resolution=%dx%d mean_ms=%.2f median_ms=%.2f p95_ms=%.2f\n",
            samples.size(), GetScreenWidth(), GetScreenHeight(), mean, samples[samples.size()/2],
            samples[(size_t)std::ceil(samples.size() * .95)-1]);
    }
    if (!gShotMode) EnableCursor();
    unloadWindowDecor();
    unloadAssets3D();
    CloseWindow();
    return 0;
}
