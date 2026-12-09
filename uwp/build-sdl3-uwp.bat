@echo off
rem SDL3 for the console, built from the UWP fork in SDL3-uwp-dev. WindowsStore makes SDL
rem compile its WinRT video, audio and gamepad backends and define SDL_PLATFORM_WINRT. A DLL,
rem built with MSVC: the WinRT driver is C++/CX and needs /ZW.
rem WASAPI and the D3D11/D3D9 render drivers are off: they import MMDevAPI.dll, d3d11.dll and
rem d3d9.dll, which the console's system does not have, and the loader then fails.
rem The store import libraries must come first in LIB. With the desktop ones the DLL imports
rem msvcp140.dll / vccorlib140.dll, which an app container cannot load, and every packaged app
rem that statically imports it dies at activation (0x7E for a manual load).
setlocal
set "VCROOT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC"
call "%VCROOT%\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (
  echo error: vcvars64.bat failed
  exit /b 1
)

set "STORELIB="
for /d %%V in ("%VCROOT%\Tools\MSVC\*") do set "STORELIB=%%V\lib\x64\store"
if not exist "%STORELIB%\msvcprt.lib" (
  echo error: the store import libraries were not found
  exit /b 1
)
set "LIB=%STORELIB%;%LIB%"

rem The SDL fork lives next to the repository root and is not part of this repository.
if not exist "%~dp0..\SDL3-uwp-dev\CMakeLists.txt" (
  git clone https://github.com/worleydl/SDL3-uwp-dev "%~dp0..\SDL3-uwp-dev" || exit /b 1
  git -C "%~dp0..\SDL3-uwp-dev" checkout ec2e0e7 || exit /b 1
)

cmake -S "%~dp0..\SDL3-uwp-dev" -B "%~dp0..\build\sdl3-uwp" -G Ninja ^
  -DCMAKE_SYSTEM_NAME=WindowsStore ^
  -DCMAKE_SYSTEM_VERSION=10.0.26100.0 ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DSDL_STATIC=OFF ^
  -DSDL_SHARED=ON ^
  -DSDL_TESTS=OFF ^
  -DSDL_INSTALL_TESTS=OFF ^
  -DSDL_INSTALL=OFF ^
  -DSDL_EXAMPLES=OFF ^
  -DSDL_WASAPI=OFF -DSDL_RENDER_D3D=OFF -DSDL_RENDER_D3D11=OFF ^
  -DSDL_JOYSTICK_WGI=1 -DHAVE_WINDOWS_GAMING_INPUT_H=1 -DHAVE_ROAPI_H=1
if errorlevel 1 exit /b 1

cmake --build "%~dp0..\build\sdl3-uwp" --parallel 12
exit /b %errorlevel%
