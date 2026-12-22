#include "assets3d.hpp"
#include "app.hpp"
#include "parcels.hpp"
#include "config.hpp"
#include "player.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "workshop.hpp"
#include "parcels.hpp"
#include "servicebench.hpp"
#include "cabling.hpp"
#include "pc_carry.hpp"
#include "server_move.hpp"
#include "world.hpp"
#include <chrono>
#include <filesystem>
#include <sstream>
#include <fstream>

namespace {
// Values defined by raylib 5.5 rcore.c AutomationEventType; raylib exposes the event structure,
// but not this enum. The initial input probe below catches incompatible/disabled automation.
constexpr unsigned KeyUp = 1, KeyDown = 2, MouseUp = 5, MouseDown = 6, MousePosition = 7;
void event(unsigned type, int a, int b = 0) {
    AutomationEvent e{};
    e.type = type;
    e.params[0] = a;
    e.params[1] = b;
    PlayAutomationEvent(e);
}
void frame() {
    gameInputTick(1.f / 60.f);
    if (!settingsIsOpen()) {
        gTime += 1.0 / 60.0;
        dhcpTick();
        parcelsTick(1.f/60.f);
    }
    Camera3D cam = serviceActive()?serviceCamera():playerCamera();
    BeginDrawing();
    ClearBackground({8, 10, 16, 255});
    BeginMode3D(cam);
    drawWorld((float)gTime, gHover, gPending);
            parcelsDrawWorld(); cablingDrawWorld(); if(serviceActive()) serviceDrawWorld();
    EndMode3D();
    if(serviceActive()) serviceDrawHud();
    else if (settingsIsOpen())
        settingsDraw();
    else if (workshopIsOpen())
        workshopDrawOverlay();
    else if (workshopPlacementActive())
        workshopPlacementHud();
    else if(serverMoveActive())serverMoveDrawHud();
    else if(pcCarryActive())pcCarryDrawHud();
    else {drawHud(cam,playerForward()); if(!uiHelpOpen()&&!uiPanelOpen()&&!uiLaptopOpen()){cablingDrawHud();parcelsDrawHud();}}
    EndDrawing();
}
void key(int k) {
    event(KeyDown, k);
    frame();
    event(KeyUp, k);
    frame();
}
void clickAt(int x, int y) {
    event(MousePosition, x, y);
    event(MouseDown, MOUSE_BUTTON_LEFT);
    frame();
    event(MouseUp, MOUSE_BUTTON_LEFT);
    frame();
}
void settingsClick(float x, float y) {
    const float s = std::min(GetScreenWidth() / 960.f, GetScreenHeight() / 540.f);
    clickAt((int)((GetScreenWidth() - 960 * s) * .5f + x * s), (int)((GetScreenHeight() - 540 * s) * .5f + y * s));
}
void workshopClick(int row) {
    clickAt(150, 100 + row * 37 + 18);
}
std::string workshopState() {
    std::ostringstream s;
    workshopWrite(s);
    return s.str();
}
bool stateLine(const std::string &line) {
    return workshopState().find(line + "\n") != std::string::npos;
}
struct SavedObject {
    int item = -1;
    float x = 0, z = 0;
    int quarter = -1, parent = -2;
};
std::vector<SavedObject> placedObjects() {
    std::vector<SavedObject> objects;
    std::istringstream input(workshopState());
    std::string line, tag;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        SavedObject a;
        if (row >> tag && tag == "workshop_object" && row >> a.item >> a.x >> a.z >> a.quarter >> a.parent)
            objects.push_back(a);
    }
    return objects;
}
bool placedAt(const SavedObject &object, int item, float x, float z, int quarter, int parent) {
    return object.item == item && fabsf(object.x - x) < .06f && fabsf(object.z - z) < .06f &&
           object.quarter == quarter && object.parent == parent;
}
} // namespace

int runUiAcceptance() {
    namespace fs = std::filesystem;
    int failures = 0, passes = 0;
    auto check = [&](bool ok, const char *message) {
        std::printf("[%s] UI acceptance: %s\n", ok ? "PASS" : "FAIL", message);
        if (ok)
            ++passes;
        else
            ++failures;
    };
    std::error_code ec;
    const auto original = fs::current_path(ec);
    if (ec) {
        std::fprintf(stderr, "UI acceptance: cannot read working directory\n");
        return 2;
    }
    // Optional screenshot export only for explicitly provided existing directories.
    fs::path screenshots;
    std::string screenshotEnv;
#ifdef _MSC_VER
    char *value = nullptr;
    size_t length = 0;
    if (_dupenv_s(&value, &length, "SAO_UI_SCREENSHOT_DIR") == 0 && value)
        screenshotEnv = value;
    std::free(value);
#else
    if (const char *value = std::getenv("SAO_UI_SCREENSHOT_DIR"))
        screenshotEnv = value;
#endif
    if (!screenshotEnv.empty()) {
        screenshots = fs::absolute(fs::path(screenshotEnv), ec);
        if (ec || !fs::is_directory(screenshots, ec)) {
            std::fprintf(stderr, "UI acceptance: requested screenshot directory is unavailable\n");
            return 2;
        }
    }
    auto capture = [&](const char *filename) {
        if (screenshots.empty())
            return;
        Image screenshot = LoadImageFromScreen();
        bool ok = screenshot.data && ExportImage(screenshot, (screenshots / filename).string().c_str());
        if (screenshot.data)
            UnloadImage(screenshot);
        check(ok, filename);
    };
    auto temp = fs::temp_directory_path(ec);
    if (ec) {
        std::fprintf(stderr, "UI acceptance: cannot locate temporary directory\n");
        return 2;
    }
    const auto dir = temp / ("sao-ui-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir, ec)) {
        std::fprintf(stderr, "UI acceptance: cannot create isolated temporary directory\n");
        return 2;
    }
    fs::current_path(dir, ec);
    if (ec) {
        fs::remove(dir, ec);
        std::fprintf(stderr, "UI acceptance: cannot enter isolated directory\n");
        return 2;
    }
    const auto oldConfig = gConfigPath;
    gConfigPath = (dir / "sao.conf").string();
    auto cleanup = [&] {
        if (IsWindowReady())
            unloadAssets3D();
            CloseWindow();
        gConfigPath = oldConfig;
        fs::current_path(original, ec);
        if (ec) {
            check(false, "restore original working directory");
            return;
        }
        fs::remove(dir / "sao-settings.conf", ec);
        if (ec)
            check(false, "remove isolated settings file");
        fs::remove(dir / "sao.conf", ec);
        if (ec)
            check(false, "remove isolated game config");
        fs::remove(dir / "sao.conf.tmp", ec);
        if (ec)
            check(false, "remove isolated temporary game config");
        fs::remove(dir, ec);
        if (ec)
            check(false, "remove empty isolated test directory");
    };
    SetTraceLogLevel(LOG_WARNING);
    settingsLoad();
    SetConfigFlags(FLAG_WINDOW_HIDDEN | FLAG_WINDOW_ALWAYS_RUN | FLAG_WINDOW_RESIZABLE);
    InitWindow(960, 540, "SysAdmin automated UI acceptance (hidden)");
    if (!IsWindowReady()) {
        std::fprintf(stderr, "UI acceptance: no usable graphical context\n");
        cleanup();
        return 2;
    }
    SetExitKey(KEY_NULL);
    SetWindowMinSize(960, 540);
    SetTargetFPS(0);
    uiLoadFonts();
    buildScene();
    uiSetHelp(false);
    gShotMode = false;
    frame();
    event(KeyDown, KEY_F1);
    bool automation = IsKeyPressed(KEY_F1);
    frame();
    event(KeyUp, KEY_F1);
    frame();
    check(automation, "raylib automation sends an actual pressed-key state");
    if (!automation) {
        cleanup();
        return 2;
    }
    check(uiHelpOpen(), "F1 opens game help");
    key(KEY_ESCAPE);
    check(!uiHelpOpen() && !settingsIsOpen(), "Esc dismisses help without pausing/quitting");
    key(KEY_ESCAPE);
    check(settingsIsOpen() && !gQuit, "Esc opens pause menu in world");
    const float sensitivity = settingsSensitivity(), fov = settingsFov();
    settingsClick(851, 198);
    settingsClick(851, 288);
    check(settingsSensitivity() > sensitivity && settingsFov() > fov && playerCamera().fovy == settingsFov(),
          "camera buttons change live sensitivity and camera FOV");
    settingsClick(137, 180);
    settingsClick(780, 132);
    key(KEY_UP);
    check(settingsKey(GameAction::Forward) == KEY_UP, "click a binding then keypress rebinds movement");
    settingsClick(780, 312);
    key(KEY_R);
    check(settingsKey(GameAction::Cut) == KEY_R, "action rebind via UI");
    check(fs::exists(dir / "sao-settings.conf"), "UI changes create settings only in isolated test directory");
    settingsLoad();
    check(settingsKey(GameAction::Forward) == KEY_UP && settingsKey(GameAction::Cut) == KEY_R &&
              settingsSensitivity() > sensitivity && settingsFov() > fov,
          "reload persisted UI settings");
    key(KEY_ESCAPE);
    check(!settingsIsOpen() && !gQuit, "Esc resumes game");
    gPlayer.feet = {0, 0, 1.8f};
    gPlayer.yaw = 0;
    gPlayer.pitch = 0;
    const float z0 = gPlayer.feet.z;
    key(KEY_UP);
    check(gPlayer.feet.z < z0, "rebound key moves real player through world input");
    key(KEY_F2);
    check(settingsIsOpen(), "F2 opens knowledge modal");
    settingsClick(370, 188); // select DHCP article
    Image image = LoadImageFromScreen();
    check(image.data && image.width == GetScreenWidth() && image.height == GetScreenHeight(),
          "hidden real framebuffer renders knowledge UI");
    if (image.data)
        UnloadImage(image);
    settingsClick(137, 224); // Screen tab
    settingsClick(785, 218); // window resolution cycle; does not switch desktop fullscreen
    check(GetScreenWidth() == 1600 && GetScreenHeight() == 900, "screen tab resolution applies to hidden window");
    check(settingsTargetFps()==0&&!settingsVsync()&&!IsWindowState(FLAG_VSYNC_HINT),"default screen has unlimited FPS and VSync disabled");
    settingsClick(785,338); // unlimited -> 30 FPS
    check(settingsTargetFps()==30,"screen UI applies explicit 30 FPS limit");
    settingsLoad();check(settingsTargetFps()==30,"explicit FPS limit survives reload");
    settingsClick(785,338);settingsClick(785,338);settingsClick(785,338);
    check(settingsTargetFps()==0,"screen UI cycles explicit caps back to unlimited");
    settingsClick(785,277);check(settingsVsync()&&IsWindowState(FLAG_VSYNC_HINT),"screen UI applies explicit VSync");
    settingsClick(785,277);check(!settingsVsync()&&!IsWindowState(FLAG_VSYNC_HINT),"screen UI disables VSync for uncapped play");

    key(KEY_ESCAPE);
    const int pcPort = findPort("pc1", "eth0"), swPort = findPort("sw1", "p1");
    if (pcPort >= 0 && swPort >= 0) {
        auto aimAt = [&](int port) {
            const auto p = gPorts[port].pos;
            playerSetPose(p.x, p.z + 1.4f, p.x, p.y, p.z);
            frame();
        };
        aimAt(pcPort);
        check(gHover == pcPort && gPorts[pcPort].link == swPort, "real aim ray chooses initial linked Ethernet port");
        key(KEY_R);
        check(gPorts[pcPort].link < 0, "rebound cut action disconnects physical Ethernet cable");
        key(settingsKey(GameAction::Use));
        check(gPending == pcPort, "use action selects unplugged Ethernet port");
        aimAt(swPort);
        key(settingsKey(GameAction::Use));
        check(gPorts[pcPort].link == swPort && gPending == -1,
              "aim at switch and connect Ethernet cable through normal input");
        gPending = -1;
    } else
        check(false, "initial Ethernet ports exist");
    // Arrange the isolated L2 topology, then use the real PC panel and DHCP GUI buttons.
    const int pc2 = findDevice("pc2"), pc2Port = findPort("pc2", "eth0");
    const bool topology = connectByName("pc2", "eth0", "sw1", "p3") && connectByName("r1", "lan1", "sw1", "p4");
    check(topology && pc2 >= 0 && pc2Port >= 0, "setup isolated LAN for network settings GUI");
    if (topology && pc2 >= 0 && pc2Port >= 0) {
        std::vector<CableJack> sockets; workshopCableJacks(sockets);
        auto it=std::find_if(sockets.begin(),sockets.end(),[](auto& j){return j.id==1&&j.kind==CableJackKind::MonitorScreen;});
        const auto p=it==sockets.end()?gDevs[pc2].body:it->pos;
        playerSetPose(p.x, p.z + 1.4f, p.x, p.y, p.z);
        frame();
        key(settingsKey(GameAction::Device));
        check(uiPanelOpen() && uiPanelDev() == pc2, "aim and F opens PC-2 panel");
        key(KEY_ONE); // actual desktop application shortcut
        clickAt(630, 382); // DHCP auto mode
        const auto lease = gPorts[pc2Port].ip;
        check(gPorts[pc2Port].dhcp && portHasDhcpLease(pc2Port) && lease != 0,
              "PC-2 Network Settings Auto DHCP button acquires lease");
        clickAt(410, 382); // manual mode
        check(!gPorts[pc2Port].dhcp && !portHasDhcpLease(pc2Port) && gPorts[pc2Port].ip == lease,
              "PC-2 Manual button retains configured address, releases lease");
        std::vector<NetLine> lines;
        bool clear = false, close = false;

        runCliCommand(pc2, "ipconfig", lines, clear, close);
        bool correctAddress = false;
        for (const auto &line : lines)
            if (line.text.find(ipStrCidr(lease, gPorts[pc2Port].mask)) != std::string::npos)
                correctAddress = true;
        check(correctAddress && !gPorts[pc2Port].dhcp, "ipconfig confirms manually retained address");
        key(KEY_ESCAPE);
        key(KEY_ESCAPE);
        check(!uiPanelOpen(), "Esc backs out of network settings and closes PC panel");
    }
    key(KEY_O);check(workshopIsOpen(),"O opens categorized shop");
    workshopClick(0); // category Components
    workshopClick(1);check(parcelsDeliveredCount(0)==1&&stateLine("workshop_stock 0 0"),"components category order creates individual physical box");
    workshopClick(0);workshopClick(0); // Cables -> PC and peripherals
    workshopClick(1); // PC
    workshopClick(0);workshopClick(1); // Furniture/network -> desk
    check(parcelsDeliveredCount(14)==1&&parcelsDeliveredCount(12)==1,"shop orders desk and PC parcels");
    key(KEY_ESCAPE);
    gPlayer.feet={0,0,-1};key(KEY_T);workshopClick(0);key(KEY_ESCAPE);
    check(parcelsDeliveredCount(0)==1&&stateLine("workshop_stock 0 0"),"delivery page cannot magically collect boxes");
    auto acquire=[&](int sku){Vector3 p;if(!parcelPositionForSku(sku,true,p))return false;
        playerSetPose(p.x,p.z-1.6f,p.x,p.y,p.z);frame();
        if(sku==0){frame();capture("physical-parcels-on-desk.png");}
        key(settingsKey(GameAction::Use));
        for(int i=0;i<90;i++)frame();
        if(!parcelPositionForSku(sku,false,p))return false;
        playerSetPose(p.x,p.z-1.6f,p.x,p.y,p.z);frame();key(KEY_G);
        if(parcelHeldSku()!=sku)return false;
        if(sku==0){frame();capture("physical-part-held.png");}
        key(KEY_B);return parcelHeldSku()<0&&parcelsPhysicalCount(sku)==0;};
    check(acquire(0),"aim-open, G pickup and B stow first parcel");
    check(acquire(14)&&acquire(12)&&stateLine("workshop_stock 14 1")&&stateLine("workshop_stock 12 1"),"physically collect ordered desk and PC individually");
    gPlayer.feet={0,0,3.8f};key(KEY_T);
    // Keep the legacy preset path and prove it still rejects remote construction.
    gPlayer.feet = {0, 0, -1.0f};
    workshopClick(3);
    check(stateLine("workshop_stock 14 1"), "preset placement blocked away from selected slot");
    // Free placement uses a held ghost and checks the actual crosshair/floor, not the bay map.
    workshopClick(4);
    check(workshopPlacementActive() && !workshopIsOpen() && stateLine("workshop_stock 14 1"),
          "select free placement: held desk ghost, inventory not consumed");
    playerSetPose(-3.4f, -2.0f, -4.5f, 0, -3.6f);
    frame(); // existing PC-1 desk footprint
    key(settingsKey(GameAction::Use));
    check(workshopPlacementActive() && stateLine("workshop_stock 14 1") && placedObjects().empty(),
          "blocked floor at existing desk refuses placement without losing held item");
    capture("placement-ghost-blocked.png");
    playerSetPose(0, 0, 10.0f, 0, 0);
    frame();
    key(settingsKey(GameAction::Use));
    check(workshopPlacementActive() && stateLine("workshop_stock 14 1"),
          "target beyond placement reach refuses placement");
    key(KEY_ESCAPE);
    check(!workshopPlacementActive() && !settingsIsOpen() && stateLine("workshop_stock 14 1"),
          "Esc cancels held object, restores normal world input and keeps stock");
    // Select a deliberately non-bay floor coordinate.
    playerSetPose(-7.4f, 1.1f, -9.2f, 0, 1.1f);
    frame();
    key(KEY_T);
    workshopClick(4);
    check(workshopPlacementActive(), "re-enter free placement with the same held desk");
    const float heldX = gPlayer.feet.x;
    key(settingsKey(GameAction::Forward));
    check(workshopPlacementActive() && gPlayer.feet.x < heldX && stateLine("workshop_stock 14 1"),
          "player moves while holding placement ghost");
    playerSetPose(-7.4f, 1.1f, -9.2f, 0, 1.1f);
    frame();
    const int linkedBeforeRotation = (pcPort >= 0) ? gPorts[pcPort].link : -1;
    key(KEY_R); // rotation belongs to placement context, although cut action is rebound to R
    check(workshopPlacementActive() && stateLine("workshop_stock 14 1") &&
              ((pcPort < 0) || gPorts[pcPort].link == linkedBeforeRotation),
          "R rotates held ghost without consuming inventory or cutting Ethernet");
    capture("placement-ghost-valid.png");
    clickAt(GetScreenWidth() / 2, GetScreenHeight() / 2);
    auto objects = placedObjects();
    check(!workshopPlacementActive() && stateLine("workshop_stock 14 0") && objects.size() == 1 &&
              placedAt(objects[0], 14, -9.2f, 1.1f, 1, -1),
          "LMB places rotated desk at arbitrary non-bay floor coordinate; exact X/Z and quarter-turn saved");
    // A PC may only mount on a support; aim at empty floor first, then the actual desktop.
    key(KEY_T);
    workshopClick(1);
    workshopClick(4);
    check(workshopPlacementActive() && stateLine("workshop_stock 12 1"), "select and hold PC for free mounting");
    playerSetPose(-7.4f, 1.1f, -6.5f, 0, 2.4f);
    frame();
    key(settingsKey(GameAction::Use));
    check(workshopPlacementActive() && stateLine("workshop_stock 12 1"),
          "PC placement on bare floor rejected; support required");
    const auto oldCount = gDevs.size();
    playerSetPose(-7.4f, 1.1f, -9.2f, .79f, 1.1f);
    frame();
    frame(); // allow the hidden swap chain to present the new aimed frame
    capture("placement-mount-ghost.png");
    key(settingsKey(GameAction::Use));
    objects = placedObjects();
    check(!workshopPlacementActive() && gDevs.size() == oldCount + 1 && stateLine("workshop_stock 12 0") &&
              objects.size() == 2 && objects[1].item == 12 && objects[1].parent == 0 &&
              fabsf(objects[1].x + 9.2f) < .06f && fabsf(objects[1].z - 1.1f) < .06f,
          "aim at newly rotated tabletop and mount PC; support relation and network device saved");
    if (gDevs.size() == oldCount + 1)
        check(!workshopOnline((int)oldCount), "new PC starts without power/components");
    capture("placement-mounted.png");
    if (workshopPlacementActive())
        key(KEY_ESCAPE);
    if (workshopIsOpen())
        key(KEY_ESCAPE);
    const auto savedCount = gDevs.size();
    const bool saved = configSave(gConfigPath);
    check(saved, "save free placement and mounted device to isolated game configuration");
    const bool loaded = saved && configLoad(gConfigPath);
    const auto restored = placedObjects();
    check(loaded && gDevs.size() == savedCount && restored.size() == 2 &&
              placedAt(restored[0], 14, -9.2f, 1.1f, 1, -1) && restored[1].item == 12 && restored[1].parent == 0 &&
              fabsf(restored[1].x + 9.2f) < .06f && fabsf(restored[1].z - 1.1f) < .06f,
          "load exact non-bay rotation, tabletop parent, coordinates and registered network device");
#include "physical_ui_tests.inc"
    cleanup();
    std::printf("UI acceptance result: %d passed, %d failed (raylib automation events; hidden window)\n", passes,
                failures);
    return failures ? 1 : 0;
}
