#include "settings.hpp"
#include "app.hpp"
#include "player.hpp"
#include "ui_draw.hpp"
#include <array>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <chrono>

namespace {
constexpr int N = static_cast<int>(GameAction::Count);
const std::array<int, N> defaultKeys = {KEY_W, KEY_S, KEY_A, KEY_D, KEY_LEFT_SHIFT, KEY_E,
                                        KEY_X, KEY_Q, KEY_F, KEY_L, KEY_C};
const char *actionNames[N] = {"Вперёд",
                              "Назад",
                              "Влево",
                              "Вправо",
                              "Бег",
                              "Подключить кабель",
                              "Отключить кабель",
                              "Отменить выбор",
                              "Панель устройства",
                              "Ноутбук",
                              "Консоль устройства"};
const int sizes[][2] = {{960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}};
const int fpsValues[] = {30, 60, 120, 0};
struct Settings {
    float sensitivity = SENS;
    float fov = 80;
    int resolution = 1;
    int fps = 3;
    bool fullscreen = false;
    bool vsync = false;
    bool serviceInvertX = false;
    bool serviceInvertY = false;
    std::array<int, N> keys = defaultKeys;
};
Settings current;
int page = 0, selectedArticle = 0, waiting = -1;
float articleScroll = 0, articleScrollMax = 0;
bool open = false, skipInput = false;
std::string notice;
std::filesystem::path configPath = "sao-settings.conf";

bool allowedKey(int k) {
    if (k == KEY_H || k == KEY_O || k == KEY_T || k == KEY_G || k == KEY_B)
        return false; // workshop, shop and placement hotkeys
    return (k >= KEY_A && k <= KEY_Z) || (k >= KEY_ZERO && k <= KEY_NINE) || k == KEY_LEFT_SHIFT ||
           k == KEY_RIGHT_SHIFT || k == KEY_LEFT_CONTROL || k == KEY_RIGHT_CONTROL || k == KEY_UP || k == KEY_DOWN ||
           k == KEY_LEFT || k == KEY_RIGHT || k == KEY_SPACE;
}
std::string keyName(int k) {
    if ((k >= KEY_A && k <= KEY_Z) || (k >= KEY_ZERO && k <= KEY_NINE))
        return std::string(1, (char)k);
    switch (k) {
    case KEY_LEFT_SHIFT:
        return "L Shift";
    case KEY_RIGHT_SHIFT:
        return "R Shift";
    case KEY_LEFT_CONTROL:
        return "L Ctrl";
    case KEY_RIGHT_CONTROL:
        return "R Ctrl";
    case KEY_UP:
        return "Up";
    case KEY_DOWN:
        return "Down";
    case KEY_LEFT:
        return "Left";
    case KEY_RIGHT:
        return "Right";
    case KEY_SPACE:
        return "Space";
    default:
        return "?";
    }
}
void encode(std::ostream &out, const Settings &s) {
    out << "settings_version 3\n"
        << std::setprecision(8) << "sensitivity " << s.sensitivity << "\nfov " << s.fov << "\nresolution "
        << s.resolution << "\nfps " << s.fps << "\nfullscreen " << s.fullscreen << "\nvsync " << s.vsync << '\n'
        << "service_invert_x " << s.serviceInvertX << "\nservice_invert_y " << s.serviceInvertY << '\n';
    out << "keys";
    for (int k : s.keys)
        out << ' ' << k;
    out << '\n';
}
Settings decode(std::istream &in) {
    Settings s;
    int version = 0;
    bool hasFps = false, hasVsync = false;
    std::string line, name;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        if (!(row >> name))
            continue;
        float x;
        int n;
        if (name == "settings_version" && row >> n)
            version = n;
        else if (name == "sensitivity" && row >> x && std::isfinite(x))
            s.sensitivity = clampf(x, .0003f, .0045f);
        else if (name == "fov" && row >> x && std::isfinite(x))
            s.fov = clampf(x, 60.f, 100.f);
        else if (name == "resolution" && row >> n && n >= 0 && n < 4)
            s.resolution = n;
        else if (name == "fps" && row >> n && n >= 0 && n < 4) {
            s.fps = n;
            hasFps = true;
        } else if (name == "fullscreen" && row >> n && (n == 0 || n == 1))
            s.fullscreen = n != 0;
        else if (name == "vsync" && row >> n && (n == 0 || n == 1)) {
            s.vsync = n != 0;
            hasVsync = true;
        } else if (name == "service_invert_x" && row >> n && (n == 0 || n == 1))
            s.serviceInvertX = n != 0;
        else if (name == "service_invert_y" && row >> n && (n == 0 || n == 1))
            s.serviceInvertY = n != 0;
        else if (name == "keys") {
            std::array<int, N> candidate{};
            bool valid = true;
            for (int i = 0; i < N; ++i) {
                if (!(row >> candidate[i]) || !allowedKey(candidate[i]) ||
                    std::find(candidate.begin(), candidate.begin() + i, candidate[i]) != candidate.begin() + i) {
                    valid = false;
                    break;
                }
            }
            if (valid)
                s.keys = candidate;
        }
    }
    // v1 serialized the original defaults on any save, without recording explicit choice.
    // Migrate only the exact old default pair; non-default legacy and all v2 choices survive.
    if (version < 2 && hasFps && hasVsync && s.fps == 1 && s.vsync) {
        s.fps = 3;
        s.vsync = false;
    }
    return s;
}
void save() {
    std::ofstream out(configPath, std::ios::trunc);
    if (!out) {
        notice = "Не удалось сохранить настройки";
        return;
    }
    encode(out, current);
    if (!out)
        notice = "Ошибка записи настроек";
}
bool bind(int action, int key) {
    if (action < 0 || action >= N || !allowedKey(key))
        return false;
    for (int i = 0; i < N; ++i)
        if (i != action && current.keys[i] == key)
            return false;
    current.keys[action] = key;
    return true;
}
struct Layout {
    float scale, ox, oy;
    Layout() {
        scale = std::min(GetScreenWidth() / 960.0f, GetScreenHeight() / 540.0f);
        ox = (GetScreenWidth() - 960 * scale) * .5f;
        oy = (GetScreenHeight() - 540 * scale) * .5f;
    }
    Rectangle r(float x, float y, float w, float h) const {
        return {ox + x * scale, oy + y * scale, w * scale, h * scale};
    }
    void label(std::string s, float x, float y, float size = 16, Color color = NC_WHITE, bool bold = false) const {
        DrawStr(bold ? gFontBold : gFontReg, size * scale, s, ox + x * scale, oy + y * scale, color);
    }
    bool hit(float x, float y, float w, float h) const {
        return CheckCollisionPointRec(GetMousePosition(), r(x, y, w, h));
    }
    bool click(float x, float y, float w, float h) const {
        return hit(x, y, w, h) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    }
    void box(float x, float y, float w, float h, Color fill, Color edge = {57, 74, 95, 255}) const {
        DrawRectangleRounded(r(x, y, w, h), .17f, 8, fill);
        DrawRectangleLinesEx(r(x, y, w, h), scale, edge);
    }
    void button(std::string s, float x, float y, float w, float h, bool active = false) const {
        Color col = active            ? Color{23, 83, 100, 255}
                    : hit(x, y, w, h) ? Color{48, 67, 86, 255}
                                      : Color{25, 36, 49, 255};
        box(x, y, w, h, col, active ? NC_CYAN : Color{60, 78, 94, 255});
        Rectangle b = r(x, y, w, h);
        DrawStrCentered(gFontReg, 15 * scale, s, b.x + b.width * .5f, b.y + b.height * .5f, NC_WHITE);
    }
};
struct Article {
    const char *title;
    const char *body;
};
const Article articles[] = {
    {"1. Статический IPv4",
     "Каждому узлу назначается уникальный адрес в своей подсети. Например, ПК 192.168.10.10/24 и ПК 192.168.10.11/24 "
     "находятся в одной локальной сети. Маска /24 означает 255.255.255.0.\n\nШлюз 192.168.10.1 нужен для связи с "
     "другими подсетями. DNS переводит доменные имена в адреса.\n\nВ игре откройте панель ПК и укажите IP, маску, "
     "шлюз; либо используйте терминал: ip set eth0 192.168.10.10/24, ip gw eth0 192.168.10.1. Проверьте "
     "ipconfig, затем ping 192.168.10.1."},
    {"2. DHCP",
     "DHCP автоматически выдаёт клиенту адрес, маску, шлюз, DNS и срок аренды. Клиент отправляет Discover, сервер "
     "предлагает Offer, клиент запрашивает Request, сервер подтверждает ACK.\n\nСервер должен быть доступен через "
     "сеть. Пул должен принадлежать подсети сервера и не пересекаться с адресами других устройств.\n\nВ игре включите "
     "DHCP на маршрутизаторе командой dhcp on в привилегированном режиме. Пул настраивайте через ip dhcp pool lan1 в "
     "режиме конфигурации. У клиента команда ip auto eth0 включает автоматический IP. Проверьте ipconfig и ping. Если "
     "адрес не выдан, проверьте питание, кабель, VLAN и пул."},
    {"3. Сеть и диагностика",
     "Коммутатор пересылает кадры внутри локальной сети, маршрутизатор связывает разные IP-подсети. VLAN разделяет "
     "один коммутатор на независимые логические сети. Access-порт обслуживает одну VLAN, trunk переносит несколько "
     "VLAN.\n\nДиагностика: питание → кабель → состояние интерфейса → IP и маска → VLAN → шлюз → маршруты → "
     "DNS.\n\nИспользуйте ping для проверки доступности, tracert/traceroute для поиска участка маршрута, ipconfig/show "
     "interfaces для проверки настроек. Уникальный MAC и IP — разные уровни адресации."},
    {"4. Комплектующие ПК",
     "На корпусе нажмите кнопку питания. Наведите прицел и снимите X шнур питания, HDMI и Ethernet. G поднимает "
     "корпус; "
     "наведите прицел на сервисный стол у стены с коммутатором, G ставит. Рядом с установленным ПК нажмите H.\n\n"
     "В крупном плане ЛКМ на крышке открывает корпус. Выньте RAM или отсоедините каждый конец SATA отдельно. "
     "Снятое оказывается в руке: установите в совместимый слот или положите на лоток. "
     "Сначала плата, затем CPU, кулер, RAM и NIC; для диска нужны и питание, и данные. ПКМ вращает камеру, колесо "
     "приближает. Esc возвращает в комнату."},
    {"5. Питание и кабели",
     "Смотрите прямо на разъём: E или ЛКМ выбирает первый конец, затем второй. X снимает соединение с любого конца. "
     "Розетка соединяется только с AC-входом. "
     "Отдельный HDMI связывает видеовыход ПК со входом монитора. Ethernet не питает монитор и не заменяет HDMI.\n\n"
     "Подайте питание и включите кнопки и ПК, и экрана. Наведите прицел на лицевую сторону монитора и нажмите F. "
     "Нет питания — чёрный экран, нет HDMI или POST — нет сигнала, нет загрузочного SSD — BIOS. Локальный рабочий стол "
     "доступен только при загрузке ОС."},
    {"6. Работа с заявками",
     "Сначала уточните симптомы: что перестало работать, когда и у кого. Затем последовательно проверьте физические "
     "подключения, локальные настройки и сетевую доступность. Меняйте одну настройку за раз и проверяйте "
     "результат.\n\nO открывает магазин: заказы доставляют оборудование на отдельный стол. T открывает доставку и "
     "размещение устройств. Проверьте новую конфигурацию перед закрытием заявки.\n\nПомощь по управлению — F1. Esc "
     "открывает паузу в свободном режиме; F2 открывает эту базу знаний."},
    {"7. Размещение",
     "O — магазин. На столе выдачи наведите прицел на коробку, E — открыть, G — взять товар, B — в инвентарь. В T "
     "выберите предмет, затем "
     "«Свободное размещение». Наведите прицел на пол для стола или стойки, на столешницу для ПК или монитора, "
     "на стойку для коммутатора или маршрутизатора.\n\nЗелёный контур означает допустимое место в пределах 3,4 м: "
     "R поворачивает предмет, Enter, E или ЛКМ подтверждает, Q, Esc или ПКМ отменяет (E и Q — по умолчанию). "
     "Красный контур означает препятствие или неверную поверхность. Девять готовых мест можно выбирать, но это не "
     "ограничение комнаты. Столы и стойки после установки остаются на месте; обесточенный корпус без кабелей можно "
     "переносить клавишей G.\n\n"
     "На столе оставьте место для монитора, в стойке — для одного коммутатора и одного маршрутизатора. "
     "Подайте питание, соедините нужные сетевые и видеопорты, затем проверьте настройки и доступность."}};
constexpr int articleCount = sizeof(articles) / sizeof(articles[0]);
float paragraph(const Layout &l, const std::string &str, float x, float y, float w) {
    float lineY = y;
    std::istringstream p(str);
    std::string para;
    while (std::getline(p, para)) {
        if (para.empty()) {
            lineY += 10;
            continue;
        }
        std::istringstream words(para);
        std::string word, line;
        while (words >> word) {
            std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && MeasureStr(gFontReg, 16 * l.scale, candidate).x > w * l.scale) {
                l.label(line, x, lineY, 16);
                lineY += 22;
                line = word;
            } else
                line = candidate;
        }
        if (!line.empty()) {
            l.label(line, x, lineY, 16);
            lineY += 22;
        }
    }
    return lineY;
}
void closeMenu() {
    open = false;
    waiting = -1;
    DisableCursor();
    playerSuppressLook(.25);
}
void openMenu(int tab) {
    if (open)
        return;
    open = true;
    page = tab;
    waiting = -1;
    skipInput = true;
    notice.clear();
    EnableCursor();
    while (GetKeyPressed() != 0) {
    }
}
} // namespace

int settingsKey(GameAction a) {
    return current.keys[static_cast<int>(a)];
}
std::string settingsKeyName(GameAction a) {
    return keyName(settingsKey(a));
}
float settingsSensitivity() {
    return current.sensitivity;
}
float settingsFov() {
    return current.fov;
}
int settingsTargetFps() {
    return fpsValues[current.fps];
}
bool settingsVsync() {
    return current.vsync;
}
bool settingsServiceInvertX() {
    return current.serviceInvertX;
}
bool settingsServiceInvertY() {
    return current.serviceInvertY;
}
void settingsLoad() {
    std::ifstream in(configPath);
    current = decode(in);
}
void settingsApply() {
    if (!IsWindowReady())
        return;
    if (IsWindowFullscreen() && !current.fullscreen)
        ToggleFullscreen();
    if (!IsWindowFullscreen()) {
        if (GetScreenWidth() != sizes[current.resolution][0] || GetScreenHeight() != sizes[current.resolution][1])
            SetWindowSize(sizes[current.resolution][0], sizes[current.resolution][1]);
        if (current.fullscreen)
            ToggleFullscreen();
    }
    if (current.vsync)
        SetWindowState(FLAG_VSYNC_HINT);
    else
        ClearWindowState(FLAG_VSYNC_HINT);
    SetTargetFPS(fpsValues[current.fps]);
}
void settingsOpen() {
    openMenu(0);
}
void settingsOpenKnowledge() {
    openMenu(3);
}
void settingsOpenView(const std::string &view) {
    if (view == "controls")
        openMenu(1);
    else if (view == "screen")
        openMenu(2);
    else if (view == "knowledge")
        openMenu(3);
    else
        openMenu(0);
}
bool settingsIsOpen() {
    return open;
}
void settingsUpdate() {
    if (!open)
        return;
    if (skipInput) {
        skipInput = false;
        return;
    }
    Layout l;
    if (waiting >= 0) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            waiting = -1;
            notice = "Назначение отменено";
            return;
        }
        int key = GetKeyPressed();
        if (key) {
            if (bind(waiting, key)) {
                waiting = -1;
                notice = "Клавиша назначена";
                save();
            } else
                notice = "Клавиша занята или недоступна. Выберите другую.";
        }
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE) || l.click(48, 441, 180, 35)) {
        closeMenu();
        return;
    }
    if (l.click(48, 482, 180, 30)) {
        gQuit = true;
        return;
    }
    for (int i = 0; i < 4; i++)
        if (l.click(48, 116.f + static_cast<float>(i) * 46.f, 180, 36)) {
            page = i;
            notice.clear();
        }
    if (page == 0) {
        if (l.click(294, 180, 50, 36)) {
            current.sensitivity = clampf(current.sensitivity - .00015f, .0003f, .0045f);
            save();
        }
        if (l.click(826, 180, 50, 36)) {
            current.sensitivity = clampf(current.sensitivity + .00015f, .0003f, .0045f);
            save();
        }
        if (l.click(294, 270, 50, 36)) {
            current.fov = clampf(current.fov - 5, 60, 100);
            save();
        }
        if (l.click(826, 270, 50, 36)) {
            current.fov = clampf(current.fov + 5, 60, 100);
            save();
        }
        if (l.click(694, 336, 182, 32)) {
            current.serviceInvertX = !current.serviceInvertX;
            save();
        }
        if (l.click(694, 382, 182, 32)) {
            current.serviceInvertY = !current.serviceInvertY;
            save();
        }
        if (l.click(294, 448, 260, 36)) {
            current.sensitivity = SENS;
            current.fov = 80;
            current.serviceInvertX = current.serviceInvertY = false;
            save();
        }
    } else if (page == 1) {
        for (int i = 0; i < N; i++)
            if (l.click(685, 119.f + 30.f * static_cast<float>(i), 190, 27)) {
                waiting = i;
                notice = "Нажмите свободную клавишу (Esc — отмена)";
                while (GetKeyPressed() != 0) {
                };
                return;
            }
        if (l.click(294, 470, 256, 26)) {
            current.keys = defaultKeys;
            save();
            notice = "Клавиши сброшены";
        }
    } else if (page == 2) {
        bool changed = false;
        if (l.click(694, 140, 182, 34)) {
            current.fullscreen = !current.fullscreen;
            changed = true;
        }
        if (l.click(694, 200, 182, 34) && !current.fullscreen) {
            current.resolution = (current.resolution + 1) % 4;
            changed = true;
        }
        if (l.click(694, 260, 182, 34)) {
            current.vsync = !current.vsync;
            changed = true;
        }
        if (l.click(694, 320, 182, 34)) {
            current.fps = (current.fps + 1) % 4;
            changed = true;
        }
        if (l.click(294, 390, 260, 34)) {
            Settings d;
            current.resolution = d.resolution;
            current.fps = d.fps;
            current.fullscreen = d.fullscreen;
            current.vsync = d.vsync;
            changed = true;
        }
        if (changed) {
            settingsApply();
            EnableCursor();
            save();
        }
    } else {
        for (int i = 0; i < articleCount; i++)
            if (l.click(278, 125.f + 45.f * static_cast<float>(i), 190, 37)) {
                selectedArticle = i;
                articleScroll = 0;
            }
        if (l.hit(487, 159, 388, 319))
            articleScroll = clampf(articleScroll - GetMouseWheelMove() * 44.0f, 0, articleScrollMax);
    }
}
void settingsDraw() {
    if (!open)
        return;
    Layout l;
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {7, 10, 15, 230});
    l.box(32, 24, 896, 492, {15, 23, 34, 255});
    l.label("SYSADMIN  /  ПАУЗА", 48, 40, 25, NC_CYAN, true);
    l.label("Настройки сохраняются автоматически", 48, 77, 14, NC_DIM);
    const char *tabs[] = {"Камера", "Управление", "Экран", "База знаний"};
    for (int i = 0; i < 4; i++)
        l.button(tabs[i], 48, 116.f + static_cast<float>(i) * 46.f, 180, 36, page == i);
    l.button("Продолжить · Esc", 48, 441, 180, 35);
    l.button("Выйти из игры", 48, 482, 180, 30);
    l.box(257, 105, 642, 398, {20, 30, 43, 255});
    if (page == 0) {
        l.label("Чувствительность мыши", 294, 134, 20, NC_WHITE, true);
        l.button("-", 294, 180, 50, 36);
        l.button("+", 826, 180, 50, 36);
        l.box(364, 191, 440, 14, {39, 54, 69, 255});
        DrawRectangleRounded(l.r(364, 191, 440 * clampf((current.sensitivity - .0003f) / .0042f, 0, 1), 14), .3f, 5,
                             NC_CYAN);
        l.label(fmt("%.2fx", current.sensitivity / SENS), 552, 217, 14, NC_DIM);
        l.label("Угол обзора (FOV)", 294, 237, 20, NC_WHITE, true);
        l.button("-", 294, 270, 50, 36);
        l.button("+", 826, 270, 50, 36);
        l.box(364, 281, 440, 14, {39, 54, 69, 255});
        DrawRectangleRounded(l.r(364, 281, 440 * (current.fov - 60) / 40, 14), .3f, 5, NC_CYAN);
        l.label(fmt("%.0f град.", current.fov), 552, 307, 14, NC_DIM);
        l.label("Верстак: инверсия X (горизонталь)", 294, 344, 16);
        l.button(current.serviceInvertX ? "Вкл" : "Выкл", 694, 336, 182, 32, current.serviceInvertX);
        l.label("Верстак: инверсия Y (вертикаль)", 294, 390, 16);
        l.button(current.serviceInvertY ? "Вкл" : "Выкл", 694, 382, 182, 32, current.serviceInvertY);
        l.label("Только вращение камеры верстака удержанием ПКМ.", 294, 425, 13, NC_DIM);
        l.button("Сбросить параметры", 294, 448, 260, 36);
    } else if (page == 1) {
        for (int i = 0; i < N; i++) {
            l.label(actionNames[i], 294, 123.f + 30.f * static_cast<float>(i), 16);
            l.button(waiting == i ? "Нажмите клавишу..." : keyName(current.keys[i]), 685,
                     119.f + 30.f * static_cast<float>(i), 190, 27, waiting == i);
        }
        l.label("ЛКМ — соединить, ПКМ — отменить", 294, 450, 13, NC_DIM);
        l.button("Восстановить клавиши", 294, 470, 256, 26);
    } else if (page == 2) {
        const char *mode = current.fullscreen ? "Полноэкранный" : "Оконный";
        l.label("Режим экрана", 294, 148);
        l.button(mode, 694, 140, 182, 34);
        l.label("Разрешение окна", 294, 208);
        l.button(current.fullscreen ? "Экран монитора"
                                    : fmt("%d × %d", sizes[current.resolution][0], sizes[current.resolution][1]),
                 694, 200, 182, 34);
        l.label("Вертикальная синхронизация", 294, 268);
        l.button(current.vsync ? "Вкл" : "Выкл", 694, 260, 182, 34);
        l.label("Ограничение FPS", 294, 328);
        l.button(current.fps == 3 ? "Без ограничения" : fmt("%d FPS", fpsValues[current.fps]), 694, 320, 182, 34);
        l.button("Сбросить экран", 294, 390, 260, 34);
        l.label("VSync ограничивает FPS частотой монитора. Отключите для безлимита.", 294, 450, 14, NC_DIM);
    } else {
        for (int i = 0; i < articleCount; i++)
            l.button(articles[i].title, 278, 125.f + 45.f * static_cast<float>(i), 190, 37, i == selectedArticle);
        l.label(articles[selectedArticle].title, 487, 126, 19, NC_CYAN, true);
        Rectangle clip = l.r(487, 159, 388, 319);
        BeginScissorMode((int)clip.x, (int)clip.y, (int)clip.width, (int)clip.height);
        articleScrollMax = std::max(0.0f, paragraph(l, articles[selectedArticle].body, 487, 159 - articleScroll, 378) +
                                              articleScroll - 478);
        EndScissorMode();
        if (articleScrollMax > 0) {
            l.label("Колесо мыши — прокрутка", 487, 482, 12, NC_DIM);
        }
        articleScroll = std::min(articleScroll, articleScrollMax);
    }
    if (!notice.empty())
        l.label(notice, 266, 82, 13, NC_AMBER);
}
int settingsTests() {
    int fails = 0;
    auto check = [&](bool ok, const char *name) {
        printf("[%s] settings: %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok)
            ++fails;
    };
    Settings s;
    s.sensitivity = .0021f;
    s.fov = 90;
    s.resolution = 2;
    s.fps = 3;
    s.fullscreen = true;
    s.vsync = false;
    s.keys[0] = KEY_UP;
    std::stringstream round;
    encode(round, s);
    Settings t = decode(round);
    check(fabsf(t.sensitivity - s.sensitivity) < .00001f && t.fov == 90 && t.resolution == 2 && t.fps == 3 &&
              t.fullscreen && !t.vsync && t.keys[0] == KEY_UP,
          "settings serialize/restore");
    std::stringstream invalid("fov 1000\nsensitivity -3\nresolution 99\nfps -4\nfullscreen 7\nkeys 87 87\n");
    t = decode(invalid);
    check(t.fov == 100 && t.sensitivity == .0003f && t.resolution == 1 && t.fps == 3 && !t.vsync && !t.fullscreen &&
              t.keys == defaultKeys,
          "malformed settings bounded and duplicate keys rejected");
    std::stringstream defaults;
    auto d = decode(defaults);
    check(d.fps == 3 && !d.vsync, "fresh settings unlimited without VSync");
    std::stringstream legacyDefault("fps 1\nvsync 1\nresolution 2\n");
    d = decode(legacyDefault);
    check(d.fps == 3 && !d.vsync && d.resolution == 2, "migrate old auto-saved 60/VSync defaults, preserve resolution");
    std::stringstream legacyCustom("fps 2\nvsync 1\n");
    d = decode(legacyCustom);
    check(d.fps == 2 && d.vsync, "preserve non-default legacy cap and synchronization");
    std::stringstream explicit60("settings_version 2\nfps 1\nvsync 1\n");
    d = decode(explicit60);
    check(d.fps == 1 && d.vsync, "preserve intentional explicit v2 60/VSync");
    check(!d.serviceInvertX && !d.serviceInvertY, "old settings inherit corrected service camera direction");
    std::stringstream xOnly("settings_version 3\nservice_invert_x 1\nservice_invert_y 0\n");
    auto sx = decode(xOnly);
    std::stringstream yOnly("settings_version 3\nservice_invert_x 0\nservice_invert_y 1\n");
    auto sy = decode(yOnly);
    check(sx.serviceInvertX && !sx.serviceInvertY && !sy.serviceInvertX && sy.serviceInvertY,
          "service camera axes are independently persisted");
    std::stringstream badInvert("service_invert_x 42\nservice_invert_y -1\n");
    auto invalidInvert = decode(badInvert);
    check(!invalidInvert.serviceInvertX && !invalidInvert.serviceInvertY, "invalid inversion flags rejected safely");
    s.serviceInvertX = true;
    s.serviceInvertY = true;
    Settings before = current;
    current = Settings{};
    check(!bind(0, KEY_S) && !bind(0, KEY_H) && !bind(0, KEY_ESCAPE) && bind(0, KEY_UP) &&
              settingsKey(GameAction::Forward) == KEY_UP,
          "key binding validates conflicts and reserved keys");
    current = before;
    std::error_code ec;
    auto temp = std::filesystem::temp_directory_path(ec);
    if (ec) {
        check(false, "temporary path for file persistence");
        return fails;
    }
    auto file = temp / ("sao-settings-test-" +
                        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".conf");
    const auto beforePath = configPath;
    configPath = file;
    current = s;
    save();
    current = Settings{};
    settingsLoad();
    check(current.keys == s.keys && current.fullscreen == s.fullscreen && current.fps == s.fps &&
              fabsf(current.sensitivity - s.sensitivity) < .00001f && settingsServiceInvertX() &&
              settingsServiceInvertY(),
          "save/load from isolated settings file including service orbit directions");
    std::filesystem::remove(file, ec);
    check(!ec, "isolated settings file cleanup");
    configPath = beforePath;
    current = before;
    return fails;
}
