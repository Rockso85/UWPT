// The one writable place a packaged app has besides the USB drive (E:\) is its LocalState
// folder. Two ways to find it: the WinRT storage object, and the app model's own account
// path (LOCALAPPDATA\Packages\<family>\LocalState). Each candidate is checked by writing a
// small file, because a path that exists but cannot be written is worse than none.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <appmodel.h>
#include <cstdio>
#include <string>

#include <winrt/Windows.Storage.h>
#include <winrt/base.h>

namespace uwp_paths {

inline bool Writable(const std::string& dir) {
    if (dir.empty()) return false;
    const std::string probe = dir + "\\write-test.tmp";
    FILE* file = nullptr;
    if (fopen_s(&file, probe.c_str(), "wb") != 0 || !file) return false;
    std::fclose(file);
    std::remove(probe.c_str());
    return true;
}

inline std::string LocalState() {
    try {
        const std::string path = winrt::to_string(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
        if (Writable(path)) return path;
    } catch (...) {
    }

    wchar_t local[MAX_PATH] = {};
    wchar_t family[PACKAGE_FAMILY_NAME_MAX_LENGTH] = {};
    UINT32 length = PACKAGE_FAMILY_NAME_MAX_LENGTH;
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH) > 0 &&
        GetCurrentPackageFamilyName(&length, family) == ERROR_SUCCESS) {
        const std::wstring wide = std::wstring(local) + L"\\Packages\\" + family + L"\\LocalState";
        const std::string path = winrt::to_string(winrt::hstring(wide));
        if (Writable(path)) return path;
    }
    return {};
}

}  // namespace uwp_paths
