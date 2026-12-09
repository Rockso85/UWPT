// P.T. on Xbox: the UWP platform layer.
//
// Built with clang-cl and C++/WinRT (no /ZW). The activation factory the manifest's
// EntryPoint="UWPT.App" needs is written out below, the same way the Soulbrandt and
// Surreal ports on this machine do it: /ZW pulls vccorlib's CX main stub, which fights
// wWinMain, and the engine cannot be compiled as C++/CX in any case.
//
// This module is only the platform: it activates, owns the CoreWindow, logs, and runs
// the game on the UI thread. SDL3's WinRT video driver reads the CoreWindow from the
// calling thread, so the game loop must be this thread; the engine entry pumps the
// CoreWindow's dispatcher once per frame.
#include <windows.h>

#include <winrt/base.h>

#include "uwp_paths.h"
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.ViewManagement.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <thread>

#include "engine_entry.h"

namespace UWPT {

using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::UI::Core;

// The game folder on the console's drive: chunk1.psarc, texture.qar and
// pathid_list_ps4.bin, copied from the PS4 dump by the installer or by hand.
constexpr wchar_t const* kGameDir = L"E:\\PT\\game\\CUSA01127";
constexpr wchar_t const* kGameDirFlat = L"E:\\PT\\game";

static void Log(wchar_t const* msg);

// The package's LocalState: the only writable folder besides E:\ (see uwp_paths.h).
static std::string LocalStateDir() { return uwp_paths::LocalState(); }

// Logs go to the package's LocalState (readable from the PC at
// %LOCALAPPDATA%\Packages\<PFN>\LocalState\pt-uwp.log) and to the drive root, which
// survives a reinstall and is the only trail when the console never gets a debugger.
static void Log(wchar_t const* msg) {
    OutputDebugStringW(msg);
    OutputDebugStringW(L"\n");
    try {
        const std::string dir = LocalStateDir();
        if (!dir.empty()) {
            FILE* f = nullptr;
            const std::string path = dir + "\\pt-uwp.log";
            if (fopen_s(&f, path.c_str(), "a") == 0 && f) {
                fwprintf(f, L"%ls\n", msg);
                fclose(f);
            }
        }
    } catch (...) {
    }
    FILE* usb = nullptr;
    if (_wfopen_s(&usb, L"E:\\pt-uwp.log", L"a") == 0 && usb) {
        fwprintf(usb, L"%ls\n", msg);
        fflush(usb);
        fclose(usb);
    }
}

static void LogDrive() {
    wchar_t line[512];
    const DWORD mask = GetLogicalDrives();
    swprintf_s(line, L"[uwp] drives mask=0x%08lX", static_cast<unsigned long>(mask));
    Log(line);
    for (wchar_t const* dir : {kGameDir, kGameDirFlat}) {
        swprintf_s(line, L"[uwp] probe %ls attrs=0x%08lX", dir,
                   static_cast<unsigned long>(GetFileAttributesW(dir)));
        Log(line);
    }
    for (wchar_t const* name : {L"chunk1.psarc", L"texture.qar", L"pathid_list_ps4.bin"}) {
        const std::wstring path = std::wstring(kGameDir) + L"\\" + name;
        WIN32_FILE_ATTRIBUTE_DATA data{};
        const BOOL ok = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data);
        swprintf_s(line, L"[uwp] game file %ls %ls (0x%08lX)", name, ok ? L"present" : L"MISSING",
                   ok ? 0ul : static_cast<unsigned long>(GetLastError()));
        Log(line);
    }
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* info) {
    wchar_t line[256];
    const DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    swprintf_s(line, L"[uwp] crash: exception 0x%08lX", static_cast<unsigned long>(code));
    Log(line);
    return EXCEPTION_EXECUTE_HANDLER;
}

struct AppView : winrt::implements<AppView, IFrameworkViewSource, IFrameworkView> {
    CoreWindow window{nullptr};
    HMODULE self = nullptr;

    IFrameworkView CreateView() { return *this; }

    void Initialize(CoreApplicationView const& view) {
        Log(L"[uwp] initialize");
        view.Activated([](CoreApplicationView const&, winrt::Windows::ApplicationModel::Activation::IActivatedEventArgs const&) {
            CoreWindow::GetForCurrentThread().Activate();
        });
    }

    void SetWindow(CoreWindow const& w) {
        window = w;
        Log(L"[uwp] set window");
        // On Xbox a back request the app ignores closes the app: claim it, the game maps
        // its own buttons.
        try {
            winrt::Windows::UI::Core::SystemNavigationManager::GetForCurrentView().BackRequested(
                [](auto&&, winrt::Windows::UI::Core::BackRequestedEventArgs const& args) { args.Handled(true); });
        } catch (...) {
        }
    }

    void Load(winrt::hstring const&) {}
    void Uninitialize() {}

    // The window is activated before the game starts: a CoreWindow swap chain made for a
    // window that is not active draws into a surface nothing composites, which reads back
    // as a correct frame while the television stays black (the Soulbrandt and Surreal
    // ports both learned this one).
    void Run() {
        window.Activate();
        Log(L"[uwp] app activated");
        // A CoreWindow swapchain made before the window is active draws into a surface that
        // nothing composites: the render is correct and the television stays black. Pump the
        // dispatcher until the window reports Active (the Soulbrandt and Surreal ports wait
        // here too).
        auto dispatcher = window.Dispatcher();
        int waited = 0;
        // 3 is CoreWindowActivationMode_ActivatedInForeground, 2 is activated not in foreground.
        while (static_cast<int>(window.ActivationMode()) < 3 && waited < 2000) {
            dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
            Sleep(10);
            waited += 10;
        }
        {
            wchar_t mode[128];
            swprintf_s(mode, L"[uwp] activation mode %d after %d ms", static_cast<int>(window.ActivationMode()), waited);
            Log(mode);
        }
        dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
        try {
            auto view = winrt::Windows::UI::ViewManagement::ApplicationView::GetForCurrentView();
            Log(view.TryEnterFullScreenMode() ? L"[uwp] full screen" : L"[uwp] full screen refused");
        } catch (...) {
            Log(L"[uwp] ApplicationView unavailable");
        }
        dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
        LogDrive();

        std::string log_path;
        try {
            const std::string dir = LocalStateDir();
            if (!dir.empty()) log_path = dir + "\\pt.log";
        } catch (...) {
        }
        const std::string fallback = "E:\\pt.log";
        if (log_path.empty()) log_path = fallback;

        Log(L"[uwp] starting the game");
        const int rc = pt::xbox::Run(winrt::get_abi(window), log_path.c_str());
        wchar_t done[128];
        swprintf_s(done, L"[uwp] the game returned %d", rc);
        Log(done);
    }
};

}  // namespace UWPT

// The activation factory the manifest's EntryPoint="UWPT.App" needs. Without these the
// package installs but the shell fails to start it ("The app didn't start").
struct AppFactory : winrt::implements<AppFactory, winrt::Windows::Foundation::IActivationFactory> {
    winrt::Windows::Foundation::IInspectable ActivateInstance() const {
        return winrt::make<UWPT::AppView>();
    }
};

extern "C" __declspec(dllexport) HRESULT __stdcall DllCanUnloadNow() { return S_FALSE; }

extern "C" __declspec(dllexport) HRESULT __stdcall DllGetActivationFactory(void* classId, void** factory) {
    (void)classId;  // one activatable class in this module: UWPT.App
    if (!factory) return E_POINTER;
    *factory = winrt::detach_abi(winrt::make<AppFactory>());
    return S_OK;
}

int __stdcall wWinMain(HINSTANCE self, HINSTANCE, PWSTR, int) {
    UWPT::Log(L"[uwp] wWinMain entered");
    SetUnhandledExceptionFilter(UWPT::CrashFilter);
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        auto view = winrt::make_self<UWPT::AppView>();
        view->self = self;
        winrt::Windows::ApplicationModel::Core::CoreApplication::Run(*view);
        UWPT::Log(L"[uwp] CoreApplication::Run returned");
    } catch (winrt::hresult_error const& e) {
        UWPT::Log((L"[uwp] hresult 0x" + std::to_wstring(static_cast<uint32_t>(e.code())) + L": " +
                   std::wstring(e.message()))
                      .c_str());
    } catch (...) {
        UWPT::Log(L"[uwp] unknown exception");
    }
    return 0;
}
