// Controller navigation exercised against the real ImGui frame loop.
#include "settings_panel.h"
#ifdef MHXX_IPAD
#include "settings_locale.h"
#endif
#include "config.h"
#include "app_actions.h"
#include "overlay.h"
#include "modorder.h"
#include "net/net.h"
#include "voice.h"
#include "imgui_internal.h"
#include <SDL3/SDL.h>
#include <cassert>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <thread>
#include <filesystem>
#include <fstream>
#include <string>
static int requested;
extern "C" const char *g_game_dir = "obj/settings-test/game";  // (modorder.c compares archives with the game's)
extern "C" void ui_request_action(bool restart) { requested = restart ? 2 : 1; }
extern "C" void ui_request_exit_to_launcher(void) { requested = 20; }
extern "C" bool ui_action_failed(void) { return false; }
static int import_requested;
static const char *picked_folder;  // (what the folder picker "chose": ui_take_picked_folder hands it out once)
extern "C" void ui_request_import(int what) { import_requested = what; }
extern "C" int ui_take_picked_folder(char *out, size_t size) {
    if (!picked_folder) return 0;
    SDL_strlcpy(out, picked_folder, size);
    picked_folder = nullptr;
    return 4;
}
extern "C" int ldn_hub_status(const char *, const char *, bool, int *, int *) { return 0; }
extern "C" void ldn_hub_check(const char *, const char *, bool) {}
// No connected controller, other players or audio devices in the panel test.
static bool test_paused;
extern "C" bool pause_wanted(void) { return test_paused; }
extern "C" void pause_toggle(void) { test_paused = !test_paused; }
extern "C" int host_pad_layout(void) { return -1; }
extern "C" int ldn_players(uint32_t *, char (*)[33], int) { return 0; }
static bool testing_mic;
extern "C" void voice_test(bool on) { testing_mic = on; }
extern "C" bool voice_test_on(void) { return testing_mic; }
extern "C" float voice_mic_level(void) { return 0; }
extern "C" const char *voice_error(void) { return ""; }
extern "C" void voice_preview(int, int) {}
extern "C" int voice_player_volume(uint32_t) { return 100; }
extern "C" void voice_set_player_volume(uint32_t, int) {}
// (cheats.c: two cheats, a master code and one that can be turned off)
static bool cheat_on[2] = {true, true};
extern "C" int cheats_count(void) { return 2; }
extern "C" void cheats_rescan(void) {}
extern "C" const char *cheats_name(int i) { return i ? "Test cheat" : "Master"; }
extern "C" const char *cheats_file(int i) { (void)i; return "test.txt"; }
extern "C" bool cheats_master(int i) { return i == 0; }
extern "C" bool cheats_on(int i) { return cheat_on[i]; }
extern "C" bool cheats_set(const bool *on, int n, char *, size_t) {
    for (int i = 0; i < n && i < 2; i++)
        cheat_on[i] = on[i];
    return true;
}
extern "C" bool cheats_add(const char *, char *err, size_t n) {  // (Add a cheat: not reached here)
    snprintf(err, n, "not in the test");
    return false;
}
extern "C" int overlay_face_position(int semantic) {
    const int p[] = {1, 0, 3, 2};
    return p[semantic];
}
static bool opened = true;
static void frame() {
    settings_panel_before_frame(opened);
    ImGui::NewFrame();
    settings_panel(&opened);
    ImGui::Render();
}
static void idle(int n = 3) {
    while (n--)
        frame();
}
static void press(ImGuiKey key) {
    ImGui::GetIO().AddKeyEvent(key, true);
    idle();
    ImGui::GetIO().AddKeyEvent(key, false);
    idle();
}
static ImGuiID id(const char *name) {  // (a dropdown's choices are in a window of their own)
    auto *w = ImGui::FindWindowByName(strncmp(name, "choice.", 7) ? "Settings##main" : "Settings##dropdown");
    assert(w);
    return ImHashStr("###row", 0, ImHashStr(name, 0, w->ID));
}
static void selected(const char *name) {
    auto &g = *ImGui::GetCurrentContext();
    if (g.NavId != id(name))
        fprintf(stderr, "focus %s: %x != %x\n", name, g.NavId, id(name));
    assert(g.NavId == id(name));
    assert(g.NavCursorVisible);
}
static float pinned_content_bottom() {
    auto *w = ImGui::FindWindowByName("Settings##main");
    float bottom = 0;
    for (const auto &command : w->DrawList->CmdBuffer) {
        auto clip = command.ClipRect;
        if (command.ElemCount && clip.x == w->InnerClipRect.Min.x && clip.z == w->InnerClipRect.Max.x &&
            clip.w < w->InnerClipRect.Max.y - 1 && clip.w > bottom)
            bottom = clip.w;
    }
    assert(bottom > w->InnerClipRect.Min.y);
    return bottom;
}
static float pinned_content_top() {
    auto *w = ImGui::FindWindowByName("Settings##main");
    float top = 0;
    for (const auto &command : w->DrawList->CmdBuffer) {
        auto clip = command.ClipRect;
        if (command.ElemCount && clip.x == w->InnerClipRect.Min.x && clip.z == w->InnerClipRect.Max.x &&
            clip.w < w->InnerClipRect.Max.y - 1 && clip.y > top)
            top = clip.y;
    }
    assert(top > w->InnerClipRect.Min.y);
    return top;
}
static void down(int n = 1) {
    while (n--)
        press(ImGuiKey_GamepadDpadDown);
}
// Row counts vary with the platform, voice settings and available features.
static void down_to(const char *name) {
    const auto &nav = ImGui::GetCurrentContext()->NavId;
    for (int step = 0; step < 64 && nav != id(name); ++step) {
        ImGuiID before = nav;
        down();
        if (nav == before) break;
    }
    selected(name);
}
static void tab() { press(ImGuiKey_GamepadR1); }
static void back() { press(ImGuiKey_GamepadFaceRight); }
static void confirm() { press(ImGuiKey_GamepadFaceDown); }
#ifdef MHXX_IPAD
static void tap(float x, float y) {
    auto &io = ImGui::GetIO();
    // A finger lift sends position, down and up together without a hover frame.
    io.AddMousePosEvent(x, y);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    idle(5);
}
static void ipad_panel() {
    const auto *translated = settings_mod_ko("FreeGathering");
    assert(translated && !strcmp(translated->label, "도구 없이 채집"));
    assert(settings_mod_ko("_FreeGathering") == translated);
    assert(!settings_mod_ko("FreeGatheringExtra"));
    auto &io = ImGui::GetIO();
    io.DisplaySize = ImVec2(2360, 1640);
    ImGui::GetStyle().ScaleAllSizes(io.DisplaySize.y / 720.f);
    ImGui::GetStyle().FontScaleDpi = io.DisplaySize.y / 720.f;
    g_config = config_editable();
    g_config.render_w = 1640;
    g_config.render_h = 1024;
    idle(6);
    selected("fps");
    auto *w = ImGui::FindWindowByName("Settings##main");
    auto cap = [w](float x) {
        ImRect row = w->NavRectRel[ImGuiNavLayer_Main];
        assert(row.GetHeight() >= 87);
        tap(w->Pos.x + row.Min.x + row.GetWidth() * x, w->Pos.y + row.GetCenter().y);
    };
    auto footer = [w](float x) {
        tap(w->InnerRect.Min.x + x * w->InnerRect.GetWidth(), w->InnerRect.Max.y - 60);
    };
    cap(.72f);
    assert(settings_panel_dirty() && config_live_fps() == 60);
    footer(.89f);
    selected("fps");
    assert(!settings_panel_dirty() && config_live_fps() == 30);
    cap(.89f);
    press(ImGuiKey_GamepadFaceUp);
    assert(config_live_fps() == 60 && !settings_panel_dirty());
    down();
    selected("pause");
    cap(.5f);
    assert(test_paused && !settings_panel_dirty());
    cap(.5f);
    assert(!test_paused);
    down();
    selected("render.auto");
    ImVec2 label = w->NavRectRel[ImGuiNavLayer_Main].GetCenter();
    label.x += w->Pos.x - w->Size.x * .25f;
    label.y += w->Pos.y;
    tap(label.x, label.y);
    selected("choice.0");
    tap(label.x, label.y + 100);  // Dismiss over the FPS counter; do not toggle it.
    selected("render.auto");
    assert(!settings_panel_dirty());
    confirm();
    selected("choice.0");
    auto *popup = ImGui::FindWindowByName("Settings##dropdown");
    auto first = popup->NavRectRel[ImGuiNavLayer_Main];
    tap(popup->Pos.x + first.GetCenter().x, popup->Pos.y + first.GetCenter().y +
        first.GetHeight() + ImGui::GetStyle().ItemSpacing.y);
    selected("render.auto");
    assert(settings_panel_dirty() && !config_editable().render_w);
    footer(.89f);
    Config saved = config_editable();
    assert(saved.render_w == 1280 && saved.render_h == 800 && config_restart_required(&saved));
    assert(g_config.render_w == 1640 && g_config.render_h == 1024);
    confirm();
    press(ImGuiKey_End);
    confirm();
    down();
    selected("render.width");
    down_to("reset");
    confirm();
    down();
    confirm();
    press(ImGuiKey_GamepadFaceUp);
    saved = config_editable();
    assert(!saved.render_w && !saved.render_h && !config_restart_required(&saved));
    assert(saved.width == 1920 && saved.height == 1080 && saved.fps == 60);
    press(ImGuiKey_Home);
    down_to("show.battery");
    press(ImGuiKey_GamepadDpadLeft);
    footer(.89f);
    assert(config_show_battery() == BATTERY_ALONE && !config_show_fps());
    tab();
    selected("ipad.preset");
    confirm();
    selected("choice.1");
    press(ImGuiKey_Home);
    confirm();
    assert(settings_panel_dirty() && config_live_fps() == 60);
    footer(.89f);
    saved = config_editable();
    assert(config_live_fps() == 30 && saved.render_w == 1280 && saved.render_h == 800 && saved.anisotropy == 1);
    assert(g_config.render_w == 1640 && config_restart_required(&saved));
    confirm();
    selected("choice.0");
    down(2);
    confirm();
    footer(.89f);
    saved = config_editable();
    assert(saved.fps == 60 && saved.render_w == 1920 && saved.render_h == 1200 && saved.anisotropy == 3);
    assert(saved.msaa == 1 && saved.fxaa && saved.fxaa_mode == FXAA_ORIGINAL && !saved.fsr);
    assert(saved.texture_pack == g_config.texture_pack && saved.show_battery == BATTERY_ALONE);
    confirm();
    selected("choice.2");
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    footer(.89f);
    saved = config_editable();
    assert(saved.fps == 60 && !saved.render_w && !saved.render_h && saved.anisotropy == 2);
    assert(!config_restart_required(&saved));
    // A custom antialiasing choice survives tab changes. Picking a preset
    // explicitly restores all the preset fields while preserving unrelated fields.
    down_to("fsr");
    confirm();
    press(ImGuiKey_GamepadFaceUp);
    assert(config_editable().fsr);
    tab();
    press(ImGuiKey_GamepadL1);
    selected("ipad.preset");
    assert(config_editable().fsr && !settings_panel_dirty());
    confirm();
    selected("choice.0");
    down();
    confirm();
    press(ImGuiKey_GamepadFaceUp);
    assert(!config_editable().fsr && !settings_panel_dirty());
    down();
    selected("volume");
    down(2);
    selected("ipad.voice");
    assert(!testing_mic && config_editable().voice_mode == 0);
    confirm();
    down();
    selected("voice.mode");
    confirm();
    selected("choice.0");
    down(2);
    confirm();
    down();
    selected("voice.button");
    assert(config_voice_mode() == 0);
    press(ImGuiKey_GamepadFaceUp);
    assert(config_voice_mode() == 2 && config_talk_button() == 6);
    down_to("voice.test");
    confirm();
    assert(testing_mic);
    tab();
    assert(!testing_mic);
    press(ImGuiKey_GamepadL1);
    down_to("voice.mode");
    confirm();
    press(ImGuiKey_Home);
    confirm();
    press(ImGuiKey_GamepadFaceUp);
    assert(config_voice_mode() == 0);
    down_to("voice.test");
    confirm();
    assert(testing_mic);
    press(ImGuiKey_Home);
    down_to("ipad.voice");
    confirm();
    assert(!testing_mic);
    down();
    selected("vsync");
    press(ImGuiKey_GamepadDpadLeft);
    footer(.11f);
    assert(opened && settings_panel_confirming());
    selected("dialog.cancel");
    down(2);
    confirm();
    assert(!opened && config_editable().vsync);
    // The current 3D size must stay above the first row even with two lines of tabs.
    saved = config_editable();
    saved.menu_scale = 200;
    config_store_loaded(&saved);
    opened = true;
    idle(6);
    press(ImGuiKey_GamepadL1);
    selected("fps");
    assert(w->Scroll.y == 0);
    footer(.11f);
    assert(!opened);
    opened = true;
    idle(5);
    tab();
    tab();
    selected("padbinds");
    confirm();
    selected("pad.0");
    back();
    down_to("hunt.sprint");
    confirm();
    down_to("hunt.rxa");
    confirm();
    down();
    confirm();
    down_to("stick.left");
    press(ImGuiKey_GamepadDpadLeft);
    down_to("stick.right");
    press(ImGuiKey_GamepadDpadRight);
    down_to("stick.smoothing");
    confirm();
    down_to("rumble.stop");
    down_to("walk.fix");
    press(ImGuiKey_GamepadFaceUp);
    assert(config_live_sprint_sheathe() && config_live_chord_rxa() == 1);
    assert(config_live_left_deadzone() == 38 && config_live_right_deadzone() == 40);
    assert(!config_live_stick_smoothing() && config_live_fix_walk_cycle() && config_live_stop_stale_rumble());
    down_to("ipad.keyboard");
    confirm();
    down();
    selected("mouse");
    down();
    selected("keybinds");
    tab();
    selected("consent");
    down_to("ipad.network");
    confirm();
    down_to("port");
    down_to("key");
    assert(!settings_panel_dirty());
    tab();
    selected("hp.solo");
    down_to("hp.stagger");
    tab();
    selected("mod.Aaa");
    tab();
    selected("cheats.add");
    tab();
    selected("icloud.history");
    confirm();
    assert(import_requested == 8);
    down_to("ipad.cheats");
    confirm();
    assert(settings_panel_dirty());
    press(ImGuiKey_GamepadFaceUp);
    assert(!settings_panel_dirty() && cheats_on(1));
    assert(!config_editable().show_cheats_tab);
    {
        std::ifstream ini(std::getenv("MHGU_CONFIG"));
        std::string contents((std::istreambuf_iterator<char>(ini)), std::istreambuf_iterator<char>());
        assert(contents.find("ShowCheatsTab = Off") != std::string::npos);
    }
    press(ImGuiKey_GamepadL1);
    selected("mod.Aaa");
    tab();
    selected("icloud.history");
    down_to("ipad.cheats");
    confirm();
    press(ImGuiKey_GamepadL1);
    selected("cheats.add");
    back();
    down_to("dialog.discard");
    confirm();
    assert(!opened);
    opened = true;
    idle(6);
    selected("icloud.history"); // Discard left us on a tab that is hidden again.
    down_to("ipad.cheats");
    confirm();
    press(ImGuiKey_GamepadFaceUp);
    press(ImGuiKey_GamepadL1);
    selected("cheats.add");
    back();
    assert(!opened);
}
#endif
int main() {
#ifdef _WIN32
    _putenv_s("MHGU_CONFIG", "obj/settings-test/panel-settings.ini");
#else
    setenv("MHGU_CONFIG", "obj/settings-test/panel-settings.ini", 1);
#endif
    // Mods tab fixtures: Aaa (two files) and Bbb (one) both replace a.bin, Ccc stands alone, Ddd is off ('_')
    namespace fs = std::filesystem;
    fs::remove_all("obj/settings-test/mods");
    auto put = [](const char *path, const char *text) {
        fs::create_directories(fs::path(path).parent_path());
        std::ofstream(path, std::ios::binary) << text;
    };
    put("obj/settings-test/mods/Aaa/romfs/a.bin", "1");
    put("obj/settings-test/mods/Aaa/romfs/b.bin", "bb");
    put("obj/settings-test/mods/Bbb/romfs/a.bin", "22");
    put("obj/settings-test/mods/Ccc/romfs/c.bin", "3");
    put("obj/settings-test/mods/_Ddd/romfs/d.bin", "4");
#ifdef _WIN32
    _putenv_s("MHGU_MODS_DIR", "obj/settings-test/mods");
#else
    setenv("MHGU_MODS_DIR", "obj/settings-test/mods", 1);
#endif
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.DeltaTime = 1.f / 60;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.Fonts->AddFontDefault();
    io.Fonts->Build();
    Config baseline = config_defaults();
#ifdef MHXX_IPAD
    baseline.width = 1920;
    baseline.height = 1080;
#endif
    config_store_loaded(&baseline);
    config_runtime_init(&baseline);

#ifdef MHXX_IPAD
    ipad_panel();
    ImGui::DestroyContext();
    puts("iPad settings panel passed");
    return 0;
#endif
    idle();
    selected("display.mode");
    // A click outside the menu unfocuses every window; the menu takes its focus back (it used to assert in SetNavID)
    io.AddMousePosEvent(4, 4);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    idle();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    idle();
    selected("display.mode");
    confirm();
    selected("choice.2");
    back();
    selected("display.mode");
    down(2);
    selected("display.width");
    confirm();
    selected("key.0");
    back();
    selected("display.width");
    assert(opened && !settings_panel_confirming() &&
           !settings_panel_dirty()); // Cancelling numeric input leaves the value alone.
    press(ImGuiKey_GamepadDpadRight);
    assert(settings_panel_dirty());
    back();
    selected("dialog.cancel");
    down(2);
    confirm();
    assert(!opened);
    frame();
    opened = true;
    idle();
    selected("display.mode");
    io.AddKeyEvent(ImGuiKey_GamepadR1, true);
    idle(35);
    selected("volume");  // (Audio first)
    down_to("show.fps");
#if defined(__ANDROID__) || defined(__APPLE__)
    down();
    selected("show.battery");
#endif
    down();
    selected("fps");
    io.AddKeyEvent(ImGuiKey_GamepadR1, false);
    idle();
    // The frame rate: Confirm lists the common ones, left / right go a frame at a time
    confirm();
    selected("choice.1");  // (60, the one it has)
    down();
    confirm();
    selected("fps");
    press(ImGuiKey_GamepadDpadRight);
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(config_editable().fps == 91);
    press(ImGuiKey_Home);
    down_to("fps");
    confirm();
    selected("choice.2");  // (91 is none of them: the one below)
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    assert(config_editable().fps == 60);
    press(ImGuiKey_Home);
    down_to("fps");
    confirm();
    selected("choice.1");
    back();  // (Back closes the dropdown, nothing changed)
    selected("fps");
    assert(!settings_panel_dirty() && opened);
    tab();
    selected("face");
    // The Keybinds submenu: a key chosen for B, then a mouse button as its second; the recomp's own keys refused
    press(ImGuiKey_Home);
    down_to("keybinds");
    confirm();
    selected("bind.0");  // (past the section's title)
    down(6);             // (past the Buttons title)
    selected("bind.6");
    confirm();
    selected("choice.0");  // Set key
    confirm();
    selected("capture.cancel");
    assert(settings_panel_key(SDL_SCANCODE_F12));
    idle();
    selected("capture.cancel");  // (refused: still choosing)
    assert(settings_panel_key(SDL_SCANCODE_G));
    idle();
    selected("bind.6");
    confirm();
    down();
    selected("choice.1");  // Add a second key
    confirm();
    assert(settings_panel_mouse(SDL_BUTTON_MIDDLE));
    idle();
    selected("bind.6");
    assert(!settings_panel_mouse(SDL_BUTTON_LEFT));  // (not choosing: a click is the menu's)
    back();
    selected("keybinds");
    assert(settings_panel_dirty());
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(config_live_bind(BIND_B, 0) == SDL_SCANCODE_G && config_live_bind(BIND_B, 1) == KEY_MOUSE + SDL_BUTTON_MIDDLE);
    press(ImGuiKey_Home);
    down_to("keybinds");
    confirm();
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("bind.reset");
    confirm();
    back();
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    assert(config_live_bind(BIND_B, 0) == SDL_SCANCODE_SPACE && !config_live_bind(BIND_B, 1));
    tab();
    selected("port");
    press(ImGuiKey_GamepadL1);
    selected("face");
    tab();
    tab();
    selected("village");  // (small monster sync is unavailable in MHXX)
    down_to("hp.0");
    down_to("hp.solo");
    confirm();
    assert(settings_panel_dirty());
    down();
    selected("hp.solo.village");
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    assert(!settings_panel_dirty());
    tab();
    selected("mod.Aaa");
    // The Mods tab: the conflict scan runs on another thread; Aaa and Bbb both replace a.bin
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    idle();
    down(4);  // (Aaa, Bbb, Ccc, then _Ddd that is off)
    selected("mods.conflicts");  // one row for them all
    down();
    selected("mods.rescan");  // (the suggested order is the one it has: Aaa changes more files, so Bbb comes after)
    press(ImGuiKey_Home);
    down();
    selected("mod.Bbb");
    confirm();
    down();  // Move up
    confirm();
    selected("mod.Bbb");
    assert(settings_panel_dirty());
    press(ImGuiKey_Home);
    selected("mod.Bbb");
    down(5);  // (Bbb, Aaa, Ccc, _Ddd, the conflict)
    selected("mods.suggest");  // Bbb now wins over the bigger Aaa: the order is suggested back
    confirm();
    press(ImGuiKey_Home);
    selected("mod.Aaa");
    down(2);
    selected("mod.Ccc");
    press(ImGuiKey_GamepadDpadLeft);  // off
    assert(settings_panel_dirty());
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(!settings_panel_dirty());
    {
        std::ifstream in("obj/settings-test/mods/load_order.txt");
        std::string list((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        assert(list.find("\nAaa\nBbb\n") != std::string::npos);
        assert(list.find("\nCcc\n") == std::string::npos && list.find("# off: Ccc\n") != std::string::npos);
        assert(list.find("\n_Ddd\n") == std::string::npos);
    }
    // Choosing which of two conflicting mods is used moves it below the other
    press(ImGuiKey_Home);
    down(4);  // (Aaa, Bbb, then the off ones _Ddd and Ccc)
    selected("mods.conflicts");
    confirm();
    selected("mods.conflict.0");
    confirm();
    selected("choice.1");  // (Use Bbb, the one used now)
    press(ImGuiKey_GamepadDpadUp);
    selected("choice.0");  // Use Aaa
    confirm();
    selected("mods.conflict.0");
    down();
    selected("conflicts.back");
    confirm();
    selected("mods.conflicts");
    assert(settings_panel_dirty());
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    {
        std::ifstream in("obj/settings-test/mods/load_order.txt");
        std::string list((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        assert(list.find("\nBbb\nAaa\n") != std::string::npos);
    }
    // A mod that is off keeps its place in the list: turned on again, it loads where it was
    {
        ModEntry order[] = {{"Bbb", true}, {"Ccc", false}, {"Aaa", true}, {"_Ddd", false}};
        char error[256];
        assert(mods_save_order(order, 4, error, sizeof error));
        ModEntry list[MODS_MAX];
        assert(mods_installed(list, MODS_MAX) == 4);
        for (int i = 0; i < 4; i++)
            assert(!strcmp(list[i].name, order[i].name) && list[i].on == order[i].on);
    }
    // A mod folder added after the Mods tab saved loads (on), after the ones it lists
    put("obj/settings-test/mods/Eee/romfs/e.bin", "5");
    {
        ModEntry list[MODS_MAX];
        int n = mods_installed(list, MODS_MAX);
        assert(n == 5);
        const char *want[] = {"Bbb", "Ccc", "Aaa", "_Ddd", "Eee"};
        const bool on[] = {true, false, true, false, true};
        for (int i = 0; i < n; i++)
            assert(!strcmp(list[i].name, want[i]) && list[i].on == on[i]);
    }
    fs::remove_all("obj/settings-test/mods/Eee");
    tab();
    selected("cheats.add");  // (the Cheats tab: Add a cheat, then the cheats)
    tab();
    selected("language");
    tab();
    selected("display.mode");
    tab();
    selected("volume");
    confirm();
    selected("key.0");
    back();
    selected("volume");
    press(ImGuiKey_GamepadDpadLeft);
    assert(settings_panel_dirty());
    settings_panel_request_back();
    idle();
    selected("dialog.cancel");
    back();
    selected("volume");
    settings_panel_request_close();
    idle();
    selected("dialog.cancel");
    assert(!requested);
    back();
    selected("volume");
    // Former save/discard shortcuts do nothing, including while held.
    io.AddKeyEvent(ImGuiKey_GamepadFaceLeft, true);
    idle(50);
    assert(!ImGui::GetCurrentContext()->NavWindowingTarget);
    io.AddKeyEvent(ImGuiKey_GamepadFaceLeft, false);
    idle();
    assert(settings_panel_dirty());
    press(ImGuiKey_GamepadFaceUp);  // (Y, the top face button, saves)
    assert(!settings_panel_dirty());
    assert(config_editable().volume == 99);
    selected("reset");  // (as after Save)
    press(ImGuiKey_Home);
    selected("volume");
    press(ImGuiKey_GamepadDpadRight);  // (100 again, not saved)
    assert(settings_panel_dirty());
    press(ImGuiKey_End);
    selected("reset");
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(!settings_panel_dirty());
    assert(config_editable().volume == 100);
    press(ImGuiKey_Home);
    selected("volume");
    press(ImGuiKey_GamepadDpadLeft);
    back();
    selected("dialog.cancel");
    down(2);
    confirm();
    assert(!opened);
    assert(config_editable().volume == 100);
    frame();
    opened = true;
    idle();
    selected("volume");
    tab();
    tab();
    selected("port");
    confirm();
    selected("key.0");
    back();
    selected("port");
    press(ImGuiKey_GamepadDpadRight);
    assert(settings_panel_dirty());
#ifdef _WIN32
    _putenv_s("MHGU_CONFIG", "missing-settings-parent/panel.ini");
#else
    setenv("MHGU_CONFIG", "missing-settings-parent/panel.ini", 1);
#endif
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(settings_panel_dirty());
    assert(config_editable().ldn_port == 39500);
#ifdef _WIN32
    _putenv_s("MHGU_CONFIG", "obj/settings-test/panel-settings.ini");
#else
    setenv("MHGU_CONFIG", "obj/settings-test/panel-settings.ini", 1);
#endif
    back();
    selected("dialog.cancel");
    down(2);
    confirm();
    assert(!opened);
    frame();
    opened = true;
    idle();
    selected("port");
    down();
    selected("hosts");
    confirm();
    selected("key.0");
    io.AddInputCharactersUTF8("localhost:39500");
    idle();
    settings_panel_request_close();
    idle();
    selected("dialog.cancel");
    assert(settings_panel_dirty());
    back();
    selected("key.0");
    back();
    selected("hosts");
    assert(!settings_panel_dirty());
    settings_panel_request_close();
    idle();
    selected("dialog.cancel");
    press(ImGuiKey_GamepadDpadUp);
    selected("dialog.yes");
    confirm();
    assert(requested == 1);
    back();
    selected("hosts");
    requested = 0;
    tab();
    tab();
    tab();
    tab();  // (Misc, Mods, Cheats, Menu Options)
    selected("language");
    // The menu's confirm button (Menu controls): saved, it applies to the menu right away
    down(4);  // (theme, scale, detach, menu.confirm)
    selected("menu.confirm");
    press(ImGuiKey_GamepadDpadRight);
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(config_live_menu_confirm() == MENU_CONFIRM_SOUTH);
    assert(config_editable().face_buttons == FACE_POSITION);
    assert(!config_restart_required(&baseline));
    press(ImGuiKey_Home);
    down(4);
    selected("menu.confirm");
    press(ImGuiKey_GamepadDpadLeft);
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    assert(config_live_menu_confirm() == MENU_CONFIRM_ORIGINAL);
    press(ImGuiKey_Home);
    selected("language");
    // Save folder (PC): Choose folder opens the system's picker, whose folder lands in the draft; Save keeps it
    down_to("bonus");
    down();
    selected("save.location");
    down();
    selected("save.location.pick");
    confirm();
    assert(import_requested == 4);
    picked_folder = "/games/MHGU saves";
    idle();
    picked_folder = "/bad;folder";  // (the settings file can't hold it: not taken)
    idle();
    down();
    selected("save.location.reset");  // (enabled now: a folder is set)
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(!strcmp(config_editable().save_location, "/games/MHGU saves"));
    { Config saved = config_editable(); assert(config_restart_required(&saved)); }
    press(ImGuiKey_Home);
    down_to("save.location.reset");
    confirm();
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    confirm();
    assert(!config_editable().save_location[0]);
    press(ImGuiKey_Home);
    down_to("save.location.pick");
    down();  // (Use the default folder: disabled again, skipped)
    selected("restart");
    confirm();
    selected("dialog.cancel");
    back();
    selected("restart");
    confirm();
    down();
    confirm();
    assert(requested == 2);
    back();
    requested = 0;
    opened = false;
    frame();
    baseline = config_editable();
    io.DisplaySize = ImVec2(640, 480);
    baseline.menu_scale = 200;
    baseline.language = 1;
    config_store_loaded(&baseline);
    opened = true;
    idle();
    auto *w = ImGui::FindWindowByName("Settings##main");
    assert(w->Size.x <= io.DisplaySize.x);
    assert(w->ContentSize.x <= w->InnerRect.GetWidth() + 1);
    float top = w->Pos.y;
    press(ImGuiKey_GamepadL1);
    press(ImGuiKey_GamepadL1);
    press(ImGuiKey_GamepadL1);  // (Cheats, Mods, Misc)
    selected("village");  // (small monster sync is unavailable in MHXX)
    down_to("hp.0");
    down_to("hp.advanced");
    confirm();
    idle();
    assert(w->Pos.y == top);
    press(ImGuiKey_End);
    selected("reset");
    idle(12);
    assert(w->Scroll.y > 0);
    press(ImGuiKey_GamepadDpadUp);
    selected("hp.add");
    confirm();
    assert(settings_panel_dirty());
    down(5);
    confirm();
    selected("hp.add");
    assert(!settings_panel_dirty());
    press(ImGuiKey_Home);
    press(ImGuiKey_GamepadDpadRight);
    press(ImGuiKey_End);
    selected("reset");
    confirm();
    selected("dialog.cancel");
    down();
    confirm();
    selected("reset");
    assert(!settings_panel_dirty());
    io.DisplaySize = ImVec2(640, 480);
    idle(12);
    assert(w->Size.x <= 640);
    assert(w->Size.y <= 480);
    assert(w->ContentSize.x <= w->InnerRect.GetWidth() + 1);
    press(ImGuiKey_GamepadL1);
    press(ImGuiKey_GamepadL1);
    press(ImGuiKey_GamepadL1);
    selected("volume");
    down_to("fsr");
    confirm();
    assert(settings_panel_dirty());
    down();
    selected("fsr.quality");
    press(ImGuiKey_GamepadDpadRight);
    press(ImGuiKey_End);
    press(ImGuiKey_GamepadDpadUp);
    selected("save");
    confirm();
    assert(config_editable().fsr == 1);
    assert(config_editable().fsr_quality == FSR_QUALITY);
    Config fsr_saved = config_editable();
    assert(config_restart_required(&fsr_saved));
    opened = false;
    frame();
    g_config.fsr = 1;
    opened = true;
    idle();
    selected("volume");
    assert(!settings_panel_dirty()); // FSR-owned AA rows are disabled, not misleading live toggles.
    idle(20);
    float pinned_bottom = pinned_content_bottom();
    float pinned_top = pinned_content_top();
    assert(pinned_bottom - pinned_top >= 2 * 2.1f * w->FontRefSize);  // Room for two rows at 200% scale.
    press(ImGuiKey_End);
    idle(40);
    selected("reset");
    auto *root = ImGui::FindWindowByName("Settings##main");
    assert(root->Scroll.y > 0);
    assert(pinned_content_bottom() == pinned_bottom); // Guide position does not follow the scroll.
    assert(pinned_content_top() == pinned_top);
    assert(root->NavRectRel[ImGuiNavLayer_Main].Max.y + root->Pos.y <= pinned_bottom + 1);
    press(ImGuiKey_Home);
    idle(40);
    selected("volume");
    assert(pinned_content_bottom() == pinned_bottom);
    assert(pinned_content_top() == pinned_top);
    assert(root->NavRectRel[ImGuiNavLayer_Main].Min.y + root->Pos.y >= pinned_top - 1);
    press(ImGuiKey_End);
    idle(20);
    float font = root->FontRefSize;
    io.AddMousePosEvent(root->Pos.x + ImGui::GetStyle().WindowPadding.x + font * 2.6f,
                        root->Pos.y + ImGui::GetStyle().WindowPadding.y + font * .8f);
    idle();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMouseButtonEvent(0, false);
    idle(8);
    selected("display.mode"); // Pinned tabs remain clickable when the option list is scrolled.
    press(ImGuiKey_GamepadR1);
    selected("volume");
    // iPad taps enqueue both edges and the position together after the finger lifts.
    io.AddMousePosEvent(4, 4);
    idle();
    io.AddMousePosEvent(root->Pos.x + ImGui::GetStyle().WindowPadding.x + font * 2.6f,
                        root->Pos.y + ImGui::GetStyle().WindowPadding.y + font * .8f);
    io.AddMouseButtonEvent(0, true);
    io.AddMouseButtonEvent(0, false);
    idle(8);
    selected("display.mode");
    settings_panel_request_back();
    idle();
    assert(!opened);
    opened = false;
    frame();
    assert(!settings_panel_dirty());
    ImGui::DestroyContext();
    remove("obj/settings-test/panel-settings.ini");
    puts("settings panel: inline numbers, explicit Save/Reset, Back guide, dirty discard, focus and layout "
         "OK");
}
