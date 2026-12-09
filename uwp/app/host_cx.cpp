// P.T. on Xbox: the UWP platform layer, C++/CX — the same shape as the Surreal and
// Soulbrandt ports on this machine, which start on this console. The compiler writes the
// activation factory for PTPC.App (the manifest's EntryPoint) and the main() bridge, so the
// shell finds the class the way it expects.
//
// This file is the only /ZW translation unit. The engine and its host glue stay clang-cl
// objects; the C++ ABI is the same, so the two link together.
#include <windows.h>

#include <collection.h>
#include <cstdio>
#include <cwchar>
#include <string>

#include "engine_entry.h"

using namespace Platform;
using namespace Windows::ApplicationModel::Activation;
using namespace Windows::ApplicationModel::Core;
using namespace Windows::Foundation;
using namespace Windows::UI::Core;
using namespace Windows::UI::ViewManagement;

namespace PTPC {

static void Log(const wchar_t* text) {
    OutputDebugStringW(text);
    OutputDebugStringW(L"\n");
    try {
        const std::wstring dir(Windows::Storage::ApplicationData::Current->LocalFolder->Path->Data());
        const std::wstring path = dir + L"\\pt-uwp.log";
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"a") == 0 && f) {
            fwprintf(f, L"%ls\n", text);
            fclose(f);
        }
    } catch (...) {
    }
    FILE* usb = nullptr;
    if (_wfopen_s(&usb, L"E:\\pt-uwp.log", L"a") == 0 && usb) {
        fwprintf(usb, L"%ls\n", text);
        fclose(usb);
    }
}

static std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size > 0 ? static_cast<size_t>(size) : 0, '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

public ref class View sealed : public IFrameworkView {
public:
    virtual void Initialize(CoreApplicationView^ applicationView) {
        Log(L"[uwp] initialize");
        applicationView->Activated += ref new TypedEventHandler<CoreApplicationView^, IActivatedEventArgs^>(
            [](CoreApplicationView^, IActivatedEventArgs^) {
                try {
                    CoreWindow::GetForCurrentThread()->Activate();
                } catch (...) {
                }
            });
    }

    virtual void SetWindow(CoreWindow^ window) {
        window_ = window;
        Log(L"[uwp] set window");
        try {
            SystemNavigationManager::GetForCurrentView()->BackRequested +=
                ref new EventHandler<BackRequestedEventArgs^>([](Object^, BackRequestedEventArgs^ args) { args->Handled = true; });
        } catch (...) {
        }
    }

    virtual void Load(String^ entryPoint) { (void)entryPoint; }
    virtual void Uninitialize() {}

    virtual void Run();

private:
    CoreWindow^ window_ = nullptr;
};

public ref class App sealed : public IFrameworkViewSource {
public:
    virtual IFrameworkView^ CreateView() { return ref new View(); }
};

void View::Run() {
    Log(L"[uwp] run");
    try {
        window_->Activate();
    } catch (...) {
    }
    try {
        Log(ApplicationView::GetForCurrentView()->TryEnterFullScreenMode() ? L"[uwp] full screen" : L"[uwp] full screen refused");
    } catch (...) {
        Log(L"[uwp] ApplicationView unavailable");
    }

    std::wstring log_path = L"E:\\pt.log";
    try {
        log_path = std::wstring(Windows::Storage::ApplicationData::Current->LocalFolder->Path->Data()) + L"\\pt.log";
    } catch (...) {
    }

    Log(L"[uwp] starting the game");
    const int rc = pt::xbox::Run(nullptr, ToUtf8(log_path).c_str());
    wchar_t done[128];
    swprintf_s(done, L"[uwp] the game returned %d", rc);
    Log(done);
}

}  // namespace PTPC

int main(Array<String^>^) {
    CoreApplication::Run(ref new PTPC::App());
    return 0;
}
