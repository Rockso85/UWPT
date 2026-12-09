#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Core.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "engine_entry.h"
#include "uwp_paths.h"

namespace {

FILE* g_log = nullptr;

void Log(const char* fmt, ...) {
    char line[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    OutputDebugStringA(line);
    OutputDebugStringA("\n");
    if (g_log) {
        fprintf(g_log, "%s\n", line);
        fflush(g_log);
    }
}

std::string LocalStateDir() { return uwp_paths::LocalState(); }

// Pad messages go to pt-uwp.log: the engine's own log file is open during the game, and
// these lines come from the host's frame pump.
void PadLog(const char* fmt, ...) {
    char line[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    OutputDebugStringA(line);
    OutputDebugStringA("\n");
    try {
        const std::string dir = LocalStateDir();
        if (dir.empty()) return;
        FILE* f = nullptr;
        const std::string path = dir + "\\pt-uwp.log";
        if (fopen_s(&f, path.c_str(), "a") == 0 && f) {
            fprintf(f, "[%llu] %s\n", static_cast<unsigned long long>(SDL_GetTicks()), line);
            fclose(f);
        }
    } catch (...) {
    }
}

// Windows.Gaming.Input into an SDL virtual gamepad.
// SDL's own Windows.Gaming.Input driver listens to RawGameController, and on this console
// that list stays empty, so the pad never reaches SDL. This is the Surreal route: the host
// polls Gamepad::Gamepads() itself and feeds one SDL virtual gamepad every frame. The engine
// then sees a normal gamepad, with its sticks, triggers, prompts and rumble path unchanged.
struct UwpPadState {
    winrt::Windows::Gaming::Input::Gamepad pad{nullptr};
    SDL_Joystick* joystick = nullptr;
    bool mapping_added = false;
    bool attach_failed = false;
    bool unavailable = false;
    Uint16 rumble_low = 0;   // left, large motor
    Uint16 rumble_high = 0;  // right, small motor
    Uint16 trigger_left = 0;
    Uint16 trigger_right = 0;
};

UwpPadState g_pad;

// The engine asks SDL to rumble; SDL calls these two callbacks. The values go straight to
// the Windows.Gaming.Input pad, so the same request reaches the real motors.
void ApplyVibration() {
    if (!g_pad.pad) return;
    try {
        winrt::Windows::Gaming::Input::GamepadVibration vibration{};
        vibration.LeftMotor = static_cast<double>(g_pad.rumble_low) / 65535.0;
        vibration.RightMotor = static_cast<double>(g_pad.rumble_high) / 65535.0;
        vibration.LeftTrigger = static_cast<double>(g_pad.trigger_left) / 65535.0;
        vibration.RightTrigger = static_cast<double>(g_pad.trigger_right) / 65535.0;
        g_pad.pad.Vibration(vibration);
    } catch (...) {
    }
}

bool SDLCALL VirtualRumble(void*, Uint16 low_frequency, Uint16 high_frequency) {
    g_pad.rumble_low = low_frequency;
    g_pad.rumble_high = high_frequency;
    static bool logged = false;
    if (!logged) {
        logged = true;
        PadLog("pad: rumble %u / %u", low_frequency, high_frequency);
    }
    ApplyVibration();
    return true;
}

bool SDLCALL VirtualRumbleTriggers(void*, Uint16 left, Uint16 right) {
    g_pad.trigger_left = left;
    g_pad.trigger_right = right;
    ApplyVibration();
    return true;
}

void PollGamepad() {
    using namespace winrt::Windows::Gaming::Input;

    if (!g_pad.pad) {
        try {
            auto pads = Gamepad::Gamepads();
            if (pads.Size() == 0) return;
            g_pad.pad = pads.GetAt(0);
            PadLog("pad: attached, %u gamepad(s) visible", pads.Size());
        } catch (...) {
            if (!g_pad.unavailable) {
                g_pad.unavailable = true;
                PadLog("pad: Windows.Gaming.Input is not available");
            }
            return;
        }
    }
    // SDL drops the gamepad-added event unless the gamepad subsystem is up, so bring up
    // SDL_INIT_GAMEPAD (it includes the joystick subsystem) before the virtual pad exists.
    static int last_subsystem = -1;
    const int subsystem = SDL_InitSubSystem(SDL_INIT_GAMEPAD) ? 1 : 0;
    if (subsystem != last_subsystem) {
        last_subsystem = subsystem;
        PadLog("pad: SDL gamepad subsystem %s", subsystem ? "ready" : SDL_GetError());
    }
    if (!subsystem) return;

    if (!g_pad.joystick) {
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0x045e;  // Microsoft
        desc.product_id = 0x0b13;  // Xbox Wireless Controller
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "Xbox One Controller";
        desc.userdata = &g_pad;
        desc.Rumble = VirtualRumble;
        desc.RumbleTriggers = VirtualRumbleTriggers;
        // SDL calls a virtual joystick a gamepad only when the mapping database has an entry
        // for its GUID, and a virtual joystick has no automatic mapping. Attach a probe to
        // learn the GUID, add the standard layout for it, detach the probe, then attach the
        // real pad: that one is then reported as a gamepad and the engine opens it.
        if (!g_pad.mapping_added) {
            const SDL_JoystickID probe = SDL_AttachVirtualJoystick(&desc);
            if (probe == 0) {
                if (!g_pad.attach_failed) {
                    g_pad.attach_failed = true;
                    PadLog("pad: SDL_AttachVirtualJoystick probe failed: %s", SDL_GetError());
                }
                return;
            }
            char guid[64] = {};
            SDL_GUIDToString(SDL_GetJoystickGUIDForID(probe), guid, sizeof(guid));
            SDL_DetachVirtualJoystick(probe);
            char mapping[512];
            snprintf(mapping, sizeof(mapping),
                     "%s,Xbox One Controller,a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"
                     "leftstick:b7,rightstick:b8,leftshoulder:b9,rightshoulder:b10,"
                     "dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,touchpad:b20,"
                     "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,",
                     guid);
            const int added = SDL_AddGamepadMapping(mapping);
            g_pad.mapping_added = true;
            PadLog("pad: SDL mapping for %s added (%d)", guid, added);
            if (added < 0) {
                PadLog("pad: SDL_AddGamepadMapping failed: %s", SDL_GetError());
            }
        }
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
        if (id == 0 && !g_pad.attach_failed) {
            g_pad.attach_failed = true;
            PadLog("pad: SDL_AttachVirtualJoystick failed: %s", SDL_GetError());
            return;
        }
        if (id == 0) return;
        g_pad.joystick = SDL_OpenJoystick(id);
        if (!g_pad.joystick) {
            SDL_DetachVirtualJoystick(id);
            if (!g_pad.attach_failed) {
                g_pad.attach_failed = true;
                PadLog("pad: SDL_OpenJoystick failed: %s", SDL_GetError());
            }
            return;
        }
        int gamepads = 0;
        SDL_JoystickID* list = SDL_GetGamepads(&gamepads);
        SDL_free(list);
        PadLog("pad: virtual gamepad %u attached, %d axes, %d buttons, SDL sees %d gamepad(s)", id, desc.naxes,
               desc.nbuttons, gamepads);
    }

    GamepadReading reading{};
    try {
        reading = g_pad.pad.GetCurrentReading();
    } catch (...) {
        SDL_CloseJoystick(g_pad.joystick);
        g_pad.joystick = nullptr;
        g_pad.pad = nullptr;
        PadLog("pad: read failed, detached");
        return;
    }

    const auto axis = [](SDL_GamepadAxis which, float value) {
        SDL_SetJoystickVirtualAxis(g_pad.joystick, static_cast<int>(which),
                                   static_cast<Sint16>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767.0f)));
    };
    // A stick is reported as two independent axes, so its travel covers a square and the
    // corner reads as 1.41. The camera scales with the length of the right stick, which made
    // diagonal look faster than cardinal and the area feel square. Clamp the right stick to
    // a circle, so a push in any direction reaches the same speed.
    float right_x = reading.RightThumbstickX;
    float right_y = reading.RightThumbstickY;
    const float right_length = std::sqrt(right_x * right_x + right_y * right_y);
    if (right_length > 1.0f) {
        right_x /= right_length;
        right_y /= right_length;
    }
    // SDL counts a stick pushed down as positive Y; Windows.Gaming.Input counts up as positive.
    axis(SDL_GAMEPAD_AXIS_LEFTX, reading.LeftThumbstickX);
    axis(SDL_GAMEPAD_AXIS_LEFTY, -reading.LeftThumbstickY);
    axis(SDL_GAMEPAD_AXIS_RIGHTX, right_x);
    axis(SDL_GAMEPAD_AXIS_RIGHTY, -right_y);
    axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, reading.LeftTrigger);
    axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, reading.RightTrigger);

    static const struct {
        GamepadButtons wgi;
        SDL_GamepadButton sdl;
    } kButtons[] = {
        {GamepadButtons::A, SDL_GAMEPAD_BUTTON_SOUTH},
        {GamepadButtons::B, SDL_GAMEPAD_BUTTON_EAST},
        {GamepadButtons::X, SDL_GAMEPAD_BUTTON_WEST},
        {GamepadButtons::Y, SDL_GAMEPAD_BUTTON_NORTH},
        {GamepadButtons::LeftShoulder, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
        {GamepadButtons::RightShoulder, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
        {GamepadButtons::View, SDL_GAMEPAD_BUTTON_BACK},
        {GamepadButtons::Menu, SDL_GAMEPAD_BUTTON_START},
        {GamepadButtons::LeftThumbstick, SDL_GAMEPAD_BUTTON_LEFT_STICK},
        {GamepadButtons::RightThumbstick, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
        {GamepadButtons::DPadUp, SDL_GAMEPAD_BUTTON_DPAD_UP},
        {GamepadButtons::DPadDown, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {GamepadButtons::DPadLeft, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
        {GamepadButtons::DPadRight, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
    };
    for (const auto& button : kButtons) {
        const bool down = (reading.Buttons & button.wgi) == button.wgi;
        SDL_SetJoystickVirtualButton(g_pad.joystick, static_cast<int>(button.sdl), down);
    }
}

std::string U8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

bool HasGameData(const std::filesystem::path& dir) {
    std::error_code ec;
    return std::filesystem::is_regular_file(dir / "chunk1.psarc", ec) ||
           std::filesystem::is_regular_file(dir / "texture.qar", ec);
}

// The game finds its data by itself. The folder is recognised by its files, so any of
// these works, and the first one with chunk1.psarc or texture.qar wins:
//   E:\PT\game\CUSA01127        the layout the other ports use
//   E:\PT\game, E:\PT, E:\CUSA01127
//   LocalState\game\CUSA01127   a copy made with Device Portal
//   LocalState\game, LocalState\CUSA01127, LocalState
// If none of them has the archives, a short scan (three folders deep, under E:\PT and
// LocalState) looks for a folder that does. The log names every place that was tried.
std::string GameDir() {
    namespace fs = std::filesystem;
    const std::string local = LocalStateDir();

    std::vector<fs::path> fixed = {fs::u8path("E:\\PT\\game\\CUSA01127"), fs::u8path("E:\\PT\\game"),
                                   fs::u8path("E:\\PT"), fs::u8path("E:\\CUSA01127")};
    if (!local.empty()) {
        const fs::path state = fs::u8path(local);
        fixed.push_back(state / "game" / "CUSA01127");
        fixed.push_back(state / "game");
        fixed.push_back(state / "CUSA01127");
        fixed.push_back(state);
    }
    for (const fs::path& dir : fixed) {
        if (HasGameData(dir)) {
            Log("data: game folder %s", U8(dir).c_str());
            return U8(dir);
        }
    }

    std::vector<fs::path> roots = {fs::u8path("E:\\PT")};
    if (!local.empty()) roots.push_back(fs::u8path(local));
    int seen = 0;
    for (const fs::path& start : roots) {
        std::error_code ec;
        if (!fs::is_directory(start, ec)) {
            Log("data: %s is not a folder (0x%08lX)", U8(start).c_str(), static_cast<unsigned long>(GetLastError()));
            continue;
        }
        std::deque<std::pair<fs::path, int>> queue{{start, 0}};
        while (!queue.empty() && seen < 4000) {
            const auto [dir, depth] = queue.front();
            queue.pop_front();
            ++seen;
            if (depth >= 3) continue;
            for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; it != end && !ec;
                 it.increment(ec)) {
                std::error_code file_ec;
                if (!it->is_directory(file_ec)) continue;
                if (HasGameData(it->path())) {
                    Log("data: game folder %s (found by scan)", U8(it->path()).c_str());
                    return U8(it->path());
                }
                queue.emplace_back(it->path(), depth + 1);
            }
        }
    }
    Log("data: no folder with chunk1.psarc or texture.qar under E:\\PT (or in LocalState); %d folders checked by the scan", seen);
    return {};
}

// Bring-up path: proves the platform chain on the console without the engine.
// SDL3 starts on the CoreWindow and SDL reports its WinRT driver; the engine entry then
// hands over to the game's own main (pt-pc/src/main.cpp), which draws with the DirectX 12
// backend. PT_UWP_SMOKE=1 runs this and exits after PT_UWP_SMOKE_FRAMES frames.
bool RunSmoke(const std::string& log) {
    (void)log;
    Log("smoke: starting SDL");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        Log("smoke: SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    Log("smoke: SDL video driver %s", SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "none");
    int pads = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&pads);
    Log("smoke: %d gamepad(s)", pads);
    SDL_free(ids);
    SDL_Window* window = SDL_CreateWindow("P.T.", 1920, 1080, SDL_WINDOW_FULLSCREEN);
    if (!window) {
        Log("smoke: SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }
    int w = 0, h = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GetWindowSizeInPixels(window, &pw, &ph);
    Log("smoke: window %dx%d, pixels %dx%d, driver %s", w, h, pw, ph, SDL_GetCurrentVideoDriver());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return true;
}

}  // namespace

// The game's own main (pt-pc/src/main.cpp). It is a plain main() because the UWP build
// compiles with SDL_MAIN_HANDLED: SDL's WinRT entry would run SDL's own C++/CX view, and
// this host owns the view instead. The host's activation factory calls wWinMain, which
// reaches this file.
extern int main(int argc, char** argv);

// Called from the engine's event pump (pt-pc/src/main.cpp) once a frame, on the thread that owns
// the CoreWindow. A UWP app that never runs its CoreWindow dispatcher gets no input events and no
// composited swapchain.
extern "C" void pt_uwp_pump_core_window() {
    try {
        auto window = winrt::Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (window) {
            window.Dispatcher().ProcessEvents(winrt::Windows::UI::Core::CoreProcessEventsOption::ProcessAllIfPresent);
        }
    } catch (...) {
    }
    // One gamepad poll per frame, on the thread that owns the window.
    PollGamepad();
}

// Read by the engine's UserDataDir() (pt-pc/src/main.cpp) when it is built for the console.
extern "C" const char* pt_uwp_data_dir = nullptr;

namespace pt::xbox {

int Run(void* core_window, const char* log_path) {
    (void)core_window;  // the engine reads it from SDL's window properties
    fopen_s(&g_log, log_path, "a");
    Log("engine entry: log %s", log_path);
    Log("engine entry: build " __DATE__ " " __TIME__);

    if (const char* smoke = std::getenv("PT_UWP_SMOKE"); smoke && *smoke == '1') {
        const bool ok = RunSmoke(log_path);
        Log("engine entry: smoke %s", ok ? "passed" : "failed");
        if (g_log) fclose(g_log);
        return ok ? 0 : 1;
    }

    const std::string game = GameDir();
    if (game.empty()) {
        Log("engine entry: no game data on the USB drive (E:\\PT) or in LocalState: copy chunk1.psarc, texture.qar and "
            "pathid_list_ps4.bin into E:\\PT\\game\\CUSA01127, or into LocalState\\game\\CUSA01127");
        if (g_log) fclose(g_log);
        return 2;
    }
    const std::string local = LocalStateDir();
    Log("engine entry: game %s", game.c_str());
    Log("engine entry: local state %s", local.empty() ? "(none)" : local.c_str());

    // The engine keeps its own data folder (upscaler files, notes) under the same place; the
    // install folder is read-only inside a package.
    const std::string data_dir = local + "\\data";
    CreateDirectoryW(std::wstring(data_dir.begin(), data_dir.end()).c_str(), nullptr);
    pt_uwp_data_dir = data_dir.c_str();
    std::string settings = local + "\\pt.ini";
    std::string saves = local + "\\save";
    std::string mods = local + "\\mods";

    // The console's own settings: DirectX 12 (Vulkan does not exist on Xbox), Xbox button
    // prompts, no update check (the GitHub route is a desktop feature), and the user data
    // in the package's LocalState, because the install folder is read-only.
    std::vector<std::string> args = {
        "PT.exe",
        "--game", game.c_str(),
        "--backend", "d3d12",
        "--prompts", "xbox",
        "--no-update-check",
        "--settings", settings.c_str(),
        "--save-dir", saves.c_str(),
        "--mods", mods.c_str(),
        "--log", (local + "\\engine.log").c_str(),
    };
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    // The pad comes from the host's Windows.Gaming.Input poll (PollGamepad), not from SDL's
    // own driver: that one listens to RawGameController and finds nothing on this console.
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
    // The host owns the window and the entry point, so SDL's own main was never used. SDL
    // refuses SDL_Init until this is called ("Application didn't initialize properly").
    SDL_SetMainReady();
    Log("engine entry: starting the game");
    extern int PT_UWP_ProbeCheck(int, char**);
    Log("engine entry: voice probe answer %d", PT_UWP_ProbeCheck(static_cast<int>(args.size()), argv.data()));
    // main() opens the same log file itself: let go of our handle first, or its open fails.
    if (g_log) {
        fclose(g_log);
        g_log = nullptr;
    }
    const int rc = main(static_cast<int>(args.size()), argv.data());
    fopen_s(&g_log, log_path, "a");
    Log("engine entry: the game returned %d", rc);
    if (g_log) fclose(g_log);
    return rc;
}

}  // namespace pt::xbox
