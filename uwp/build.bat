@echo off
rem Builds the UWPT host: the UWP exe, the layout folder, the MSIX and its signature.
rem The engine objects come from build_engine.py and build_thirdparty.py (see uwp/README.md).
setlocal
set "ROOT=%~dp0"
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.26100.0"
set "VC=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207"

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (
  echo error: vcvars64.bat failed
  exit /b 1
)
rem The store CRT: /MD under WindowsStore resolves to vcruntime140_app.dll and msvcrt,
rem which the Microsoft.VCLibs framework package in the manifest carries.
set "LIB=%VC%\lib\x64\store;%LIB%"
set "PATH=%VC%\bin\Hostx64\x64;%SDK%\bin\%SDKVER%\x64;%PATH%"
set "PATH=%VC%\Tools\Llvm\x64\bin;%PATH%"
set "CLANG=clang-cl"

set "SDL_DIR=%ROOT%..\build\sdl3-uwp"
if not exist "%SDL_DIR%\SDL3.lib" (
  echo [build] SDL3 for UWP is missing, building it first
  call "%ROOT%build-sdl3-uwp.bat" || exit /b 1
)

if not exist "%ROOT%obj" mkdir "%ROOT%obj"
if not exist "%ROOT%layout" mkdir "%ROOT%layout"
if not exist "%ROOT%layout\Assets" mkdir "%ROOT%layout\Assets"

rem The flags go in a response file: nested quotes in a `set "INC=..."` line break the
rem command, and a 6-path include list written inline is exactly where that happens.
rem One echo per line, no parenthesised block: "Program Files (x86)" inside a block ends
rem it at the first ')', quoted or not.
set "RSP=%ROOT%obj\common.rsp"
echo /nologo /std:c++20 /EHsc /MD /O2 /W3 > "%RSP%"
echo /D_WIN32_WINNT=0x0A00 /DWINAPI_FAMILY=WINAPI_FAMILY_APP /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS>> "%RSP%"
echo /I "%ROOT%..\SDL3-uwp-dev\include">> "%RSP%"
echo /I "%SDK%\Include\%SDKVER%\cppwinrt">> "%RSP%"
echo /I "%SDK%\Include\%SDKVER%\um">> "%RSP%"
echo /I "%SDK%\Include\%SDKVER%\shared">> "%RSP%"
echo /I "%SDK%\Include\%SDKVER%\ucrt">> "%RSP%"
echo /I "%SDK%\Include\%SDKVER%\winrt">> "%RSP%"

rem where, not `if exist "%CLANG%"`: a quoted path with "(x86)" inside an if closes the
rem block at its ')' when the line is parsed ("\Microsoft was unexpected at this time").
where clang-cl >nul 2>&1
if errorlevel 1 (
  echo [build] clang-cl not on PATH under the Visual Studio install
  exit /b 1
)
set "CLANG=clang-cl"

rem clang-cl writes one object per source; destroy them first so a failure cannot link
rem yesterday's objects (the Surreal build learned this one).
del /q "%ROOT%obj\*.obj" 2>nul

rem One /Fo per source, named explicitly: a directory here makes clang-cl read the
rem trailing backslash as an escaped quote and the compile silently does nothing.
"%CLANG%" @"%ROOT%obj\common.rsp" /Fo"%ROOT%obj\main.obj" /c "%ROOT%app\main.cpp"
if errorlevel 1 (
  echo [build] FAILED to compile main.cpp
  exit /b 1
)
"%CLANG%" @"%ROOT%obj\common.rsp" /DSDL_MAIN_HANDLED /Fo"%ROOT%obj\engine_entry.obj" /c "%ROOT%app\engine_entry.cpp"
if errorlevel 1 (
  echo [build] FAILED to compile engine_entry.cpp
  exit /b 1
)
rem The app family does not export these few: uwp_shims.cpp gives them the "nothing" answer.
rem onecore.lib is not linked: it pulls USER32.dll, which a package cannot load on the console.
"%CLANG%" @"%ROOT%obj\common.rsp" /FI"%ROOT%app\uwp_compat.h" /Fo"%ROOT%obj\uwp_shims.obj" /c "%ROOT%app\uwp_shims.cpp"
if errorlevel 1 (
  echo [build] FAILED to compile uwp_shims.cpp
  exit /b 1
)

rem The engine and third-party objects come from build_engine.py and build_thirdparty.py,
rem listed one per line in link-objs.rsp.
if not exist "%ROOT%..\build\pt-uwp\link-objs.rsp" (
  echo [build] engine objects are missing: run python uwp/build_engine.py and python uwp/build_thirdparty.py
  exit /b 1
)
"%CLANG%" /nologo /MD ^
  /Fe"%ROOT%layout\UWPT.exe" "%ROOT%obj\main.obj" "%ROOT%obj\engine_entry.obj" "%ROOT%obj\uwp_shims.obj" ^
  @"%ROOT%..\build\pt-uwp\link-objs.rsp" ^
  /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MACHINE:x64 /APPCONTAINER ^
  "%SDL_DIR%\SDL3.lib" ^
  d3d12.lib dxgi.lib xaudio2.lib windowsapp.lib runtimeobject.lib
if errorlevel 1 (
  echo [build] FAILED to link UWPT.exe
  exit /b 1
)

rem Only the exe, the manifest and the tile art belong in the package: drop the
rem intermediates an earlier build left next to them.
del /q "%ROOT%layout\*.obj" "%ROOT%layout\*.lib" "%ROOT%layout\*.exp" "%ROOT%layout\*.winmd" 2>nul
rem SDL3.dll carries the WinRT (C++/CX) backends; the package loads it from its own folder.
copy /y "%SDL_DIR%\SDL3.dll" "%ROOT%layout\SDL3.dll" >nul || (echo [build] missing SDL3.dll & exit /b 1)
copy /y "%ROOT%AppxManifest.xml" "%ROOT%layout\AppxManifest.xml" >nul
copy /y "%ROOT%assets\*.*" "%ROOT%layout\Assets\" >nul

"%SDK%\bin\%SDKVER%\x64\makeappx.exe" pack /d "%ROOT%layout" /p "%ROOT%UWPT.msix" /o
if errorlevel 1 exit /b 1

rem An unsigned package is refused by the deployment API (0x800B0100). Signed with the
rem dev certificate the console trusts (make-cert.ps1, trusted on the console first).
"%SDK%\bin\%SDKVER%\x64\signtool.exe" sign /fd SHA256 /f "%ROOT%PTPCDev.pfx" /p ptpc "%ROOT%UWPT.msix"
exit /b %errorlevel%
