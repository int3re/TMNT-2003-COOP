#include "mod/settings_ui.h"

#include <windows.h>

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

#include "common/log.h"
#include "mod/ambient.h"
#include "mod/autosave.h"
#include "mod/audio.h"
#include "mod/binds.h"
#include "mod/csel.h"
#include "mod/dinput_hook.h"
#include "mod/display.h"
#include "mod/net_host.h"
#include "mod/ui.h"
#include "mod/widescreen.h"

#include "common/ui_language.h"

namespace settings_ui {
namespace {

Config g_cfg;
std::wstring g_ini;
bool g_restart = false;      // something waits for the next start
bool g_save_failed = false;  // tmntnet.ini is not writable (Program Files?)

const ImVec4 kGreen(0.36f, 0.72f, 0.24f, 1.0f);
const ImVec4 kAmber(0.98f, 0.75f, 0.25f, 1.0f);
const ImVec4 kMuted(0.70f, 0.72f, 0.68f, 1.0f);

void save(const char* section, const char* key, const std::string& value) {
  if (ini_set(g_ini, section, key, value)) {
    LOGI("settings: [%s] %s=%s", section, key, value.c_str());
  } else {
    g_save_failed = true;
    LOGW("settings: cannot write [%s] %s to tmntnet.ini", section, key);
  }
}

void note(const char* text) {
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 36.0f);
  ImGui::TextColored(kMuted, "%s", text);
  ImGui::PopTextWrapPos();
}

// Labels to the left, the controls of a page lined up in one column.
float g_column = 0.0f;
void set_column(std::initializer_list<const char*> labels) {
  float w = 0.0f;
  for (const char* l : labels) w = std::max(w, ImGui::CalcTextSize(l).x);
  g_column = w + ImGui::GetStyle().ItemSpacing.x * 3.0f;
}
void label(const char* text) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text);
  ImGui::SameLine(g_column);
}

// A row of radio buttons; true when the choice changed.
bool choice(const char* row, int* value, std::initializer_list<const char*> options) {
  label(row);
  bool changed = false;
  int i = 0;
  ImGui::PushID(row);
  for (const char* o : options) {
    if (i) ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
    changed |= ImGui::RadioButton(o, value, i++);
  }
  ImGui::PopID();
  return changed;
}

std::string size_text(int w, int h) { return std::to_string(w) + "x" + std::to_string(h); }

void footer() {
  if (g_restart) {
    ImGui::Spacing();
    ImGui::TextColored(kAmber, lang::pick("Часть изменений вступит в силу после перезапуска игры.",
                                          "Some changes take effect after restarting the game."));
  }
  if (g_save_failed)
    ImGui::TextColored(kAmber, lang::pick("Не удалось сохранить tmntnet.ini: нет прав на запись в папку игры.",
                                          "Could not write tmntnet.ini. Check access to the game folder."));
}

// --- Screen --------------------------------------------------------------------

// Do not walk the game's adapter table on unrecognised builds.
const std::vector<std::pair<int, int>>& desktop_modes() {
  static const auto list = [] {
    std::vector<std::pair<int, int>> modes;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i)
      if (dm.dmBitsPerPel == 32 && dm.dmPelsWidth >= 640 && dm.dmPelsHeight >= 480)
        modes.emplace_back(dm.dmPelsWidth, dm.dmPelsHeight);
    if (g_cfg.res_mode == 2) modes.emplace_back(g_cfg.res_w, g_cfg.res_h);
    std::sort(modes.begin(), modes.end());
    modes.erase(std::unique(modes.begin(), modes.end()), modes.end());
    return modes;
  }();
  return list;
}

void display_page() {
  static int mode = -1, window = -1, res = -1, vsync = -2, fps = -1;
  static bool wide = true, resize = true, background = false;
  static int hud = 0, pics = 0, bars = 0;
  if (mode < 0) {  // the values the game started with
    mode = g_cfg.display == "borderless" ? 1 : g_cfg.display == "windowed" ? 2 : 0;
    wide = g_cfg.widescreen;
    resize = g_cfg.window_resize;
    background = g_cfg.background_run;
    hud = g_cfg.hud_center ? 0 : 1;
    pics = g_cfg.fullscreen_pillarbox ? 0 : 1;
    bars = g_cfg.side_bars_blur ? 0 : 1;
    vsync = g_cfg.vsync;
    fps = g_cfg.fps_limit;
  }
  set_column({lang::pick("Режим", "Mode"), lang::pick("Размер окна", "Window size"),
              lang::pick("Разрешение", "Resolution"), lang::pick("Интерфейс в игре", "In-game HUD"),
              lang::pick("Меню, ролики, картинки", "Menus and movies"), lang::pick("Поля по бокам", "Side bars"),
              lang::pick("Вертикальная синхронизация", "Vertical sync"),
              lang::pick("Ограничение кадров", "FPS limit")});
  const float combo = ImGui::GetFontSize() * 11.0f;

  if (g_cfg.local_only)
    note(lang::pick("Сеть отключена. Настройки мода доступны здесь по F2. Для заставки откройте «Запуск».",
                    "Networking is off. Use F2 for mod settings and the Startup tab for the intro."));
  ui::section(lang::pick("Окно", "Window"));
  int before = mode;
  if (choice(lang::pick("Режим", "Mode"), &mode,
             {lang::pick("Полный экран", "Fullscreen"), lang::pick("Без рамок", "Borderless"),
              lang::pick("В окне", "Windowed")}) &&
      mode != before) {
    static const char* kNames[] = {"fullscreen", "borderless", "windowed"};
    save("video", "display", kNames[mode]);
    if (!display::switch_mode(mode)) g_restart = true;
  }
  if (mode == 2) {
    static const int kSizes[][2] = {{0, 0}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}};
    if (window < 0) {
      window = 0;
      for (int i = 1; i < 5; ++i)
        if (kSizes[i][0] == g_cfg.window_w && kSizes[i][1] == g_cfg.window_h) window = i;
    }
    label(lang::pick("Размер окна", "Window size"));
    std::string cur = window ? size_text(kSizes[window][0], kSizes[window][1])
                             : lang::pick("по разрешению игры", "match game resolution");
    ImGui::SetNextItemWidth(combo);
    if (ImGui::BeginCombo("##window", cur.c_str())) {
      for (int i = 0; i < 5; ++i) {
        std::string text =
            i ? size_text(kSizes[i][0], kSizes[i][1]) : lang::pick("по разрешению игры", "match game resolution");
        if (ImGui::Selectable(text.c_str(), window == i)) {
          window = i;
          display::set_window_size(kSizes[i][0], kSizes[i][1]);
          save("video", "window_size", i ? text : "");
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
    if (ImGui::Checkbox(lang::pick("тянуть мышью", "drag to resize"), &resize)) {
      display::set_window_resize(resize);
      save("video", "window_resize", resize ? "1" : "0");
    }
  }
  note(
      lang::pick("«Без рамок» — окно во весь экран: Alt+Tab без мигания. Alt+Enter в игре переключает «без рамок» "
                 "и «в окне».",
                 "Borderless fills the screen and avoids flicker when switching apps. Press Alt+Enter to switch "
                 "between borderless and windowed."));

  ui::section(lang::pick("Изображение", "Picture"));
  const auto& modes = g_cfg.local_only ? desktop_modes() : widescreen::video_modes();
  std::pair<int, int> now = g_cfg.local_only ? std::make_pair(0, 0) : widescreen::current_mode();
  if (res > (int)modes.size()) res = -1;
  if (res < 0) {
    res = 0;  // desktop
    if (g_cfg.res_mode == 2)
      for (size_t i = 0; i < modes.size(); ++i)
        if (modes[i].first == g_cfg.res_w && modes[i].second == g_cfg.res_h) res = (int)i + 1;
  }
  label(lang::pick("Разрешение", "Resolution"));
  std::string cur =
      res ? size_text(modes[res - 1].first, modes[res - 1].second) : lang::pick("как у рабочего стола", "desktop");
  ImGui::SetNextItemWidth(combo);
  if (ImGui::BeginCombo("##resolution", cur.c_str())) {
    if (ImGui::Selectable(lang::pick("как у рабочего стола", "desktop"), res == 0)) {
      res = 0;
      save("video", "resolution", "desktop");
      g_restart = true;
    }
    for (size_t i = 0; i < modes.size(); ++i) {
      std::string text = size_text(modes[i].first, modes[i].second);
      if (ImGui::Selectable(text.c_str(), res == (int)i + 1)) {
        res = (int)i + 1;
        save("video", "resolution", text);
        g_restart = true;
      }
    }
    ImGui::EndCombo();
  }
  if (now.first) {
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
    ImGui::TextColored(kMuted, lang::pick("сейчас %s", "current %s"), size_text(now.first, now.second).c_str());
  }
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + g_column);
  if (ImGui::Checkbox(lang::pick("Широкий экран: 16:9 без растяжения", "Widescreen 16:9 without stretching"), &wide)) {
    save("video", "widescreen", wide ? "1" : "0");
    g_restart = true;
  }
  if (choice(lang::pick("Интерфейс в игре", "In-game HUD"), &hud,
             {lang::pick("по центру 4:3", "center 4:3"), lang::pick("растянуть", "stretch")})) {
    widescreen::set_hud_center(hud == 0);
    save("video", "hud", hud == 0 ? "center" : "stretch");
  }
  if (choice(lang::pick("Меню, ролики, картинки", "Menus and movies"), &pics,
             {lang::pick("4:3 без искажений", "original 4:3"), lang::pick("на весь экран", "fill screen")})) {
    widescreen::set_pillarbox(pics == 0);
    save("video", "fullscreen_images", pics == 0 ? "pillarbox" : "stretch");
  }
  if (pics == 0 && choice(lang::pick("Поля по бокам", "Side bars"), &bars,
                          {lang::pick("размытые", "blurred"), lang::pick("чёрные", "black")})) {
    ambient::set_blur(bars == 0);
    save("video", "side_bars", bars == 0 ? "blur" : "black");
  }

  ui::section(lang::pick("Кадры", "Frame rate"));
  const char* kVsync[] = {lang::pick("как в игре", "game default"), lang::pick("выключена", "off"),
                          lang::pick("включена", "on")};
  int vs = vsync + 1;
  label(lang::pick("Вертикальная синхронизация", "Vertical sync"));
  ImGui::SetNextItemWidth(combo);
  if (ImGui::Combo("##vsync", &vs, kVsync, 3)) {
    vsync = vs - 1;
    save("video", "vsync", vsync < 0 ? "game" : vsync ? "on" : "off");
    g_restart = true;
  }
  label(lang::pick("Ограничение кадров", "FPS limit"));
  ImGui::SetNextItemWidth(combo);
  ImGui::SliderInt("##fps", &fps, 0, 240, fps ? lang::pick("%d в секунду", "%d fps") : lang::pick("нет", "none"));
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    display::set_fps_limit(fps);
    save("video", "fps_limit", std::to_string(fps));
  }
  if (ImGui::Checkbox(lang::pick("Игра не встаёт на паузу, когда окно не активно", "Keep playing in the background"),
                      &background)) {
    display::set_background_run(background);
    save("video", "background", background ? "run" : "pause");
    g_restart = true;  // sound buffers pick it up at the next start
  }
  if (g_cfg.local_only)
    note(lang::pick("Для режимов «Без рамок» и «В окне».", "For Borderless and Windowed modes."));
  else
    note(lang::pick("Для «без рамок» и «в окне». Удобно хосту сетевой игры: можно переключиться в другое окно, а "
                    "второй игрок продолжит играть.",
                    "In Borderless and Windowed modes, the host can switch to another app while player 2 keeps playing."));
  footer();
}

// --- Sound -----------------------------------------------------------------------

void intro_setting() {
  if (!g_cfg.intro_available) {
    note(lang::pick("Пропуск заставки недоступен. Мод не смог определить главное меню или подключиться к вводу.",
                    "Intro skip unavailable. The mod could not detect the main menu or access keyboard input."));
    return;
  }
  static bool skip = g_cfg.intro_skip;
  if (ImGui::Checkbox(lang::pick("Пропускать заставку при запуске: сразу в главное меню",
                                 "Skip the intro and go straight to the main menu"),
                      &skip)) {
    save("audio", "intro", skip ? "skip" : "play");
    g_restart = true;
  }
}

void startup_page() {
  ui::section(lang::pick("Заставка", "Intro"));
  intro_setting();
  ui::section(lang::pick("Совместимость", "Compatibility"));
  note(lang::pick("В локальном режиме мод не меняет меню игры. Сетевая игра, автосохранения мода, "
                  "назначения кнопок мыши и управление громкостью роликов отключены.",
                  "Local mode leaves the game menus unchanged. Online co-op, mod autosaves, "
                  "mouse bindings and movie volume controls are off."));
  note(lang::pick("Версия игры и результаты проверки записаны в tmntnet.log в папке игры.",
                  "See tmntnet.log in the game folder for the executable version and compatibility checks."));
  footer();
}

void sound_page() {
  static int volume = -1;
  static bool follow = true;
  if (volume < 0) {
    volume = g_cfg.movie_volume;
    follow = g_cfg.movie_follow;
  }
  set_column({lang::pick("Ещё тише", "Quieter")});
  ui::section(lang::pick("Ролики", "Movies"));
  note(
      lang::pick("Игра не применяет к роликам свои настройки звука: заставка при запуске звучит на полную, громче "
                 "музыки даже на максимуме.",
                 "The original game plays the intro at full volume, even when music is turned down."));
  if (ImGui::Checkbox(lang::pick("Громкость роликов — как у музыки в настройках игры", "Match movie volume to music"),
                      &follow)) {
    audio::set_movie_follow(follow);
    save("audio", "movie_follow", follow ? "1" : "0");
  }
  label(lang::pick("Ещё тише", "Quieter"));
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
  ImGui::SliderInt("##movie", &volume, 0, 100, volume >= 100 ? lang::pick("не убавлять", "full volume") : "%d%%");
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    audio::set_movie_volume(volume);
    save("audio", "movie_volume", std::to_string(volume));
  }
  intro_setting();
  ui::section(lang::pick("Музыка, звуки, голоса", "Music, effects and voices"));
  note(lang::pick("Их громкость — в настройках самой игры: главное меню, ПАРАМЕТРЫ.",
                  "Change these levels in the game’s Options menu."));
  footer();
}

// --- Game ------------------------------------------------------------------------

void game_page() {
  static bool loaded = false, autopick = true;
  static float delay_s = 1.5f;
  static int pick = 0;  // 0 random, 1 the first free
  if (!loaded) {
    autopick = g_cfg.p2_autopick;
    delay_s = g_cfg.p2_autopick_delay_ms / 1000.0f;
    pick = g_cfg.p2_character == -2 ? 1 : 0;
    loaded = true;
  }
  set_column({lang::pick("Через", "Delay"), lang::pick("Черепашка", "Turtle")});

  ui::section(lang::pick("Сохранение", "Saving"));
  bool on = autosave::enabled();
  if (ImGui::Checkbox(lang::pick("Сохранять игру после каждого пройденного уровня", "Save after each completed level"),
                      &on)) {
    autosave::set_enabled(on);
    save("mod", "autosave", on ? "1" : "0");
  }
  note(lang::pick(
      "Сама игра сохраняется только в конце главы и спрашивает «ВЫ ХОТИТЕ СОХРАНИТЬСЯ?» с курсором на «НЕТ». С "
      "галочкой мод записывает savegame.dat после каждого уровня (внизу появится «Игра сохранена»), а АВТОЗАПИСЬ игры "
      "(ПАРАМЕТРЫ → ПРОЧИЕ ПАРАМЕТРЫ) включена: в конце главы игра сохраняется без вопроса. Прошлое сохранение "
      "остаётся рядом как savegame.dat.bak.",
      "The game normally asks to save at the end of each chapter, with NO selected. Enable this to save to "
      "savegame.dat after each level. A confirmation appears on screen. The mod also enables Auto Save in Options → "
      "Other Settings, so chapters save without a prompt. Your previous save is kept as savegame.dat.bak."));

  ui::section(lang::pick("Второй игрок не подключён", "When player 2 is offline"));
  bool changed = ImGui::Checkbox(lang::pick("Мод выбирает черепашку за второго игрока и отвечает «ДА»",
                                            "Automatically select a turtle for player 2 and confirm"),
                                 &autopick);
  if (autopick) {
    label(lang::pick("Через", "Delay"));
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11.0f);
    ImGui::SliderFloat("##delay", &delay_s, 0.5f, 10.0f, lang::pick("%.1f с", "%.1f s"));
    changed |= ImGui::IsItemDeactivatedAfterEdit();
    changed |= choice(lang::pick("Черепашка", "Turtle"), &pick,
                      {lang::pick("случайная", "random"), lang::pick("первая свободная", "first available")});
  }
  if (changed) {
    int ms = (int)(delay_s * 1000.0f + 0.5f);
    csel::set_autopick(autopick, ms, pick ? -2 : -1);
    save("mod", "p2_autopick", autopick ? "1" : "0");
    save("mod", "p2_autopick_delay_ms", std::to_string(ms));
    save("mod", "p2_character", pick ? "first" : "auto");
  }
  note(
      lang::pick("Story Mode на двоих без второго игрока по сети. Если второй игрок сидит рядом, он успевает выбрать "
                 "сам: мод ничего не делает, пока его курсор кто-то двигает.",
                 "Use this for two-player Story Mode without a remote player. A local player can still choose a turtle "
                 "by moving the cursor."));
  footer();
}

// --- Controls --------------------------------------------------------------------

struct Row {
  int slot;
  lang::Label<char> name;
};
const Row kRows[] = {{12, {"Вверх", "Up"}},
                     {14, {"Вниз", "Down"}},
                     {15, {"Влево", "Left"}},
                     {13, {"Вправо", "Right"}},
                     {6, {"Атака / выбрать", "Attack / Select"}},
                     {7, {"Сильная атака / отмена", "Strong attack / Back"}},
                     {5, {"Прыжок", "Jump"}},
                     {4, {"Сюрикен", "Shuriken"}},
                     {3, {"Смена сюрикена", "Change shuriken"}},
                     {0, {"Рывок", "Dash"}},
                     {1, {"Удар в воздухе", "Air attack"}},
                     {2, {"Спецприём", "Special attack"}},
                     {11, {"Старт", "Start"}},
                     {8, {"Пауза", "Pause"}}};

const char* slot_name(int slot) {
  for (const Row& r : kRows)
    if (r.slot == slot) return r.name.get();
  return "—";
}

// --- mouse buttons ([mouse])
const char* kMouseKeys[5] = {"left", "right", "middle", "x1", "x2"};
const int kMouseActions[] = {-1, 6, 7, 5, 4, 3, 0, 1, 2, 11, 8};  // "nothing" first
int g_mouse_player = -1;
int g_mouse_slot[5];

void mouse_section() {
  const char* kMouseButtons[5] = {
      lang::pick("Левая кнопка", "Left button"), lang::pick("Правая кнопка", "Right button"),
      lang::pick("Средняя кнопка", "Middle button"), lang::pick("Боковая «назад»", "Back button"),
      lang::pick("Боковая «вперёд»", "Forward button")};

  if (g_mouse_player < 0) {
    g_mouse_player = g_cfg.mouse_on ? g_cfg.mouse_player[0] : 0;
    for (int i = 0; i < 5; ++i) g_mouse_slot[i] = g_cfg.mouse_slot[i];
  }
  ui::section(lang::pick("Мышь", "Mouse"));
  set_column({lang::pick("Кнопки мыши", "Mouse buttons"), kMouseButtons[3], kMouseButtons[4]});
  const float combo = ImGui::GetFontSize() * 11.0f;
  const char* kWho[] = {lang::pick("выключены", "off"), lang::pick("у игрока 1", "player 1"),
                        lang::pick("у игрока 2", "player 2")};
  label(lang::pick("Кнопки мыши", "Mouse buttons"));
  ImGui::SetNextItemWidth(combo);
  bool changed = false;
  if (ImGui::Combo("##mouse_player", &g_mouse_player, kWho, 3)) {
    save("mouse", "player", std::to_string(g_mouse_player));
    changed = true;
  }
  if (g_mouse_player > 0) {
    for (int i = 0; i < 5; ++i) {
      label(kMouseButtons[i]);
      ImGui::SetNextItemWidth(combo);
      ImGui::PushID(i);
      if (ImGui::BeginCombo("##mouse_button", g_mouse_slot[i] < 0 ? "—" : slot_name(g_mouse_slot[i]))) {
        for (int a : kMouseActions)
          if (ImGui::Selectable(a < 0 ? "—" : slot_name(a), g_mouse_slot[i] == a)) {
            g_mouse_slot[i] = a;
            save("mouse", kMouseKeys[i], mouse_button_value(g_mouse_player, a));
            changed = true;
          }
        ImGui::EndCombo();
      }
      ImGui::PopID();
    }
    note(
        lang::pick("Кнопки мыши нажимают клавиши этого игрока, пока окно игры активно и указатель над ним. Щелчок, "
                   "которым вы переключились в игру, не считается.",
                   "Mouse buttons act as keys while the game is active and the pointer is over it. Clicking to return "
                   "to the game does not trigger an action."));
  }
  if (changed) {
    int players[5];
    for (int& p : players) p = g_mouse_player == 2 ? 2 : 1;
    set_mouse_binds(g_mouse_player != 0, players, g_mouse_slot);
  }
}

// "мышь: левая — атака, правая — сильная атака"
std::string mouse_summary(int p) {
  if (g_mouse_player != p + 1) return "";
  const char* kShort[5] = {lang::pick("левая", "left"), lang::pick("правая", "right"), lang::pick("средняя", "middle"),
                           lang::pick("«назад»", "back"), lang::pick("«вперёд»", "forward")};
  const struct {
    int slot;
    const char* name;
  } kActions[] = {{6, lang::pick("атака", "attack")},
                  {7, lang::pick("сильная атака", "strong attack")},
                  {5, lang::pick("прыжок", "jump")},
                  {4, lang::pick("сюрикен", "shuriken")},
                  {3, lang::pick("смена сюрикена", "change shuriken")},
                  {0, lang::pick("рывок", "dash")},
                  {1, lang::pick("удар в воздухе", "air attack")},
                  {2, lang::pick("спецприём", "special attack")},
                  {11, lang::pick("старт", "start")},
                  {8, lang::pick("пауза", "pause")}};
  std::string s;
  for (int i = 0; i < 5; ++i)
    for (const auto& a : kActions)
      if (a.slot == g_mouse_slot[i])
        s += (s.empty() ? lang::pick(";  мышь: ", "  ·  mouse ") : ", ") + std::string(kShort[i]) + " — " + a.name;
  return s;
}

int g_capture_player = -1, g_capture_slot = -1;
int g_page_frame = -10;    // the controls page was last drawn in this frame
int g_capture_end = -100;  // and a key capture ended in this one

// "ходьба ↑ ↓ ← →,  атака F,  прыжок Пробел,  старт Enter"
std::string main_keys(const binds::Snapshot& s, int p) {
  auto k = [&](int slot) { return binds::key_name(s.key[p][slot]); };
  return lang::pick("ходьба ", "move ") + k(12) + " " + k(14) + " " + k(15) + " " + k(13) +
         lang::pick(",  атака ", ",  attack ") + k(6) + lang::pick(",  прыжок ", ",  jump ") + k(5) +
         lang::pick(",  старт ", ",  start ") + k(11);
}

void player_line(int p, const std::string& text) {
  ImGui::PushFont(ui::bold_font(), 0.0f);
  ImGui::TextColored(p ? kAmber : kGreen, lang::pick("Игрок %d", "Player %d"), p + 1);
  ImGui::PopFont();
  ImGui::SameLine();
  ImGui::TextWrapped("%s", text.c_str());
}

bool preset_button(const char* text, binds::Preset p) {
  bool on = binds::matches(p);
  if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
  bool pressed = ImGui::Button(on ? (std::string(text) + lang::pick("  (сейчас)", "  (current)")).c_str() : text);
  if (on) ImGui::PopStyleColor();
  if (pressed) binds::apply_preset(p);
  return pressed;
}

void controls_page() {
  binds::Snapshot s{};
  bool have = binds::snapshot(s);
  HostStatus st = host_status();
  static bool lock = g_cfg.p2_lock;
  int frame = ImGui::GetFrameCount();
  if (g_capture_player >= 0 && frame - g_page_frame > 1) {  // the page was left mid-capture
    cancel_key_capture();
    g_capture_player = -1;
  }
  g_page_frame = frame;

  // A key being reassigned? Its Esc cancels the capture, not the window.
  if (have && g_capture_player >= 0) {
    ui::claim_escape();
    int code = take_captured_key();
    if (code == 0x01) {
      g_capture_player = -1;
      g_capture_end = frame;
    } else if (code > 0) {
      int keys[tmnp::kNumSlots];
      std::copy(s.key[g_capture_player], s.key[g_capture_player] + tmnp::kNumSlots, keys);
      keys[g_capture_slot] = code;
      binds::set_keys(g_capture_player, keys);
      binds::snapshot(s);
      g_capture_player = -1;
      g_capture_end = frame;
    }
  }

  if (g_mouse_player < 0) {
    g_mouse_player = g_cfg.mouse_on ? g_cfg.mouse_player[0] : 0;
    for (int i = 0; i < 5; ++i) g_mouse_slot[i] = g_cfg.mouse_slot[i];
  }
  ui::section(lang::pick("Кто чем управляет", "Control assignments"));
  bool remote = g_cfg.is_host() && st.p2 && lock;
  for (int p = 0; p < 2; ++p) {
    std::string text;
    if (p == 1 && remote) {
      text = lang::pick("играет по сети: ", "online — ") + st.p2_name +
             lang::pick(". Его клавиши и геймпад на этом ПК отключены.",
                        ". Local keyboard and gamepad input for this player is disabled.");
    } else {
      text = have ? lang::pick("клавиатура: ", "keyboard ") + main_keys(s, p) : lang::pick("клавиатура", "keyboard");
      int idx = s.pad_index[p];
      if (idx >= 0 && idx < (int)s.pads.size()) text += lang::pick(";  геймпад: ", "  ·  gamepad ") + s.pads[idx];
      text += mouse_summary(p);
      if (p == 1 && st.p2) text += lang::pick("  (и по сети: ", "  (online as well — ") + st.p2_name + ")";
    }
    player_line(p, text);
  }
  if (s.pads.empty())
    note(lang::pick("Геймпадов нет. Игра видит только те, что подключены до её запуска.",
                    "No gamepads found. Connect a controller before launching. If Windows sees it, check Steam Input "
                    "for this game."));
  if (g_cfg.is_host() &&
      ImGui::Checkbox(
          lang::pick("Пока второй игрок подключён по сети, клавиши и геймпад игрока 2 на этом ПК не работают",
                     "Disable local controls for player 2 while a remote player is connected"),
          &lock)) {
    set_p2_lock(lock);
    save("mod", "p2_lock", lock ? "1" : "0");
  }

  if (!have) {
    ImGui::Spacing();
    ImGui::TextColored(kAmber, lang::pick("Таблица клавиш игры не найдена: в этой версии игры раскладку не показать.",
                                          "Key bindings are unavailable for this version of the game."));
    footer();
    return;
  }

  if (binds::ready()) {
    ui::section(lang::pick("Готовые раскладки", "Presets"));
    preset_button(lang::pick("Двое за одной клавиатурой", "Two players on one keyboard"),
                  binds::Preset::TwoOnOneKeyboard);
    ImGui::SameLine();
    preset_button(lang::pick("Как в оригинале", "Original"), binds::Preset::Original);
    note(lang::pick(
        "«Двое за одной клавиатурой»: игрок 1 слева — WASD, атака J, сильная K, прыжок Пробел, старт Enter; "
        "игрок 2 справа — стрелки и цифровой блок: атака Num 4, сильная Num 5, прыжок Num 0, старт Num Enter.",
        "P1 uses WASD, J for attack, K for strong attack, Space to jump and Enter to start. P2 uses the arrows, Num 4, "
        "Num 5, Num 0 and Num Enter."));
  }

  mouse_section();

  ui::section(lang::pick("Клавиши", "Key bindings"));
  if (ImGui::BeginTable("keys", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn(lang::pick("Действие", "Action"));
    ImGui::TableSetupColumn(lang::pick("Игрок 1", "Player 1"));
    ImGui::TableSetupColumn(lang::pick("Игрок 2", "Player 2"));
    ImGui::TableSetupColumn(lang::pick("Геймпад", "Gamepad"));
    ImGui::TableHeadersRow();
    for (const Row& r : kRows) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(r.name.get());
      for (int p = 0; p < 2; ++p) {
        ImGui::TableNextColumn();
        int code = s.key[p][r.slot];
        bool clash = false;  // the same key does two things
        for (int q = 0; q < 2; ++q)
          for (int i = 0; i < tmnp::kNumSlots; ++i)
            if ((q != p || i != r.slot) && code > 0 && s.key[q][i] == code && !(r.slot == 8 && i == 8))
              clash = true;
        bool waiting = g_capture_player == p && g_capture_slot == r.slot;
        std::string text = waiting ? lang::pick("нажмите клавишу…", "press a key…") : binds::key_name(code);
        text += "##k" + std::to_string(p) + "_" + std::to_string(r.slot);
        if (clash) ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
        if (waiting) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        // (an Enter just captured must not press the button again)
        if (ImGui::Button(text.c_str(), ImVec2(ImGui::GetFontSize() * 7.5f, 0)) && binds::ready() &&
            frame - g_capture_end > 10) {
          g_capture_player = p;
          g_capture_slot = r.slot;
          begin_key_capture();
        }
        if (waiting) ImGui::PopStyleColor();
        if (clash) ImGui::PopStyleColor();
      }
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      if (r.slot >= 12) {
        ImGui::TextColored(kMuted, lang::pick("стик / крестовина", "stick / D-pad"));
      } else {
        int a = s.pad[0][r.slot], b = s.pad[1][r.slot];
        if (a < 0 && b < 0)
          ImGui::TextColored(kMuted, "—");
        else if (a == b || b < 0)
          ImGui::TextColored(kMuted, lang::pick("кнопка %d", "button %d"), a + 1);
        else
          ImGui::TextColored(kMuted, lang::pick("кнопка %d / %d", "button %d / %d"), a + 1, b + 1);
      }
    }
    ImGui::EndTable();
  }
  note(
      lang::pick("Нажмите на клавишу в таблице, затем новую клавишу (Esc — отмена). Жёлтым — клавиша, занятая дважды. "
                 "Раскладка сохраняется в настройки самой игры: её меню клавиш показывает то же.",
                 "Select a key in the table and press its replacement. Esc cancels. Duplicate keys appear in yellow. "
                 "Changes are saved in the game’s keyboard settings."));
  if (g_cfg.is_host())
    note(lang::pick("Второй игрок по сети управляет со своего ПК: его кнопки настраиваются в окне tmntnet-client.",
                    "Remote players configure their own controls in tmntnet-client."));
  footer();
}

}  // namespace

void install(const Config& cfg) {
  g_cfg = cfg;
  g_ini = module_dir(nullptr) + L"tmntnet.ini";
  ui::add_tab({"Экран###Display", "Display###Display"}, &display_page);
  if (cfg.local_only) {
    ui::add_tab({"Запуск###Startup", "Startup###Startup"}, &startup_page);
    return;
  }
  ui::add_tab({"Звук###Sound", "Sound###Sound"}, &sound_page);
  ui::add_tab({"Управление###Controls", "Controls###Controls"}, &controls_page);
  ui::add_tab({"Игра###Game", "Game###Game"}, &game_page);
}

}  // namespace settings_ui
