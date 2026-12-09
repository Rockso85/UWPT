// The declarations uwp_compat.h puts back, for the ones the app family does not export.
// Everything here returns the answer its callers already handle when the thing is absent:
// no foreground window, no module list, no dialog, no thread message.
#include <windows.h>
#include <fileapi.h>

extern "C" {


HWND WINAPI GetForegroundWindow(void) { return nullptr; }

BOOL WINAPI PostThreadMessageW(DWORD, UINT, WPARAM, LPARAM) { return FALSE; }

int WINAPI MessageBoxW(HWND, LPCWSTR text, LPCWSTR caption, UINT) {
    OutputDebugStringW(caption);
    OutputDebugStringW(L": ");
    OutputDebugStringW(text);
    OutputDebugStringW(L"\n");
    return IDOK;
}

BOOL WINAPI K32EnumProcessModules(HANDLE, HMODULE*, DWORD, LPDWORD needed) {
    if (needed) *needed = 0;
    return FALSE;
}


DWORD WINAPI GetWindowThreadProcessId(HWND, LPDWORD process_id) {
    if (process_id) *process_id = GetCurrentProcessId();
    return 0;
}

BOOL WINAPI GetWindowRect(HWND, LPRECT rect) {
    if (rect) {
        rect->left = 0;
        rect->top = 0;
        rect->right = 1920;
        rect->bottom = 1080;
    }
    return TRUE;
}




// These three are declared dllimport by the SDK headers but windowsapp.lib does not
// export them. The call sites go through the import pointer, so it points at the
// stand-in: no monitor and no module list outside the package.
extern "C" HMONITOR WINAPI PT_ShimMonitorFromWindow(HWND, DWORD) { return nullptr; }
extern "C" void* __imp_MonitorFromWindow = reinterpret_cast<void*>(&PT_ShimMonitorFromWindow);

extern "C" BOOL WINAPI PT_ShimModule32FirstW(HANDLE, LPMODULEENTRY32W) { return FALSE; }
extern "C" void* __imp_Module32FirstW = reinterpret_cast<void*>(&PT_ShimModule32FirstW);

extern "C" BOOL WINAPI PT_ShimModule32NextW(HANDLE, LPMODULEENTRY32W) { return FALSE; }
extern "C" void* __imp_Module32NextW = reinterpret_cast<void*>(&PT_ShimModule32NextW);

}  // extern "C"
