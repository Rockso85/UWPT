# The UWP host

This folder is the Xbox layer of UWPT: the app container package around pt-pc, the
platform shims, and the scripts that build and deploy it. The game itself is the pt-pc
source one level up.

```
uwp/
  AppxManifest.xml      package UWPT, EntryPoint=UWPT.App, E:\ access, full trust
  app/main.cpp          activation factory, CoreWindow, log, app lifecycle
  app/engine_entry.cpp  runs the game's own main() with console arguments; the pad bridge
  app/uwp_compat.h      Win32 declarations the app family hides
  app/uwp_shims.cpp     stand-ins for the ones that cannot work in an AppContainer
  app/engine_entry.h    host -> engine entry point
  third_party/          libraries the engine links (see ../THIRD-PARTY.md)
  generated/            build id and version headers for the engine
  assets/               tiles
  build_engine.py       compiles the engine and game sources for UWP
  build_thirdparty.py   compiles the bundled libraries, writes link-objs.rsp
  build_shaders.py      DXIL shaders at shader model 6.4 into layout/shaders
  build-sdl3-uwp.bat    SDL3.dll for WindowsStore, from the SDL3-uwp-dev fork
  build.bat             host exe, layout, UWPT.msix and its signature
  deploy.bat            WinAppDeployCmd install -file UWPT.msix -ip <console>
  make-cert.ps1         the CN=PTPCDev dev certificate
  run-local.ps1         registers the loose layout on a PC
  scan-dll.py           lists the backends a DLL contains (SDL debugging)
```

## Build order

```
uwp\build-sdl3-uwp.bat
powershell -File uwp\make-cert.ps1
python uwp\build_engine.py
python uwp\build_thirdparty.py
set PT_SM=64
python uwp\build_shaders.py
uwp\build.bat
uwp\deploy.bat <console-ip> [pin]
```

`build_engine.py` takes the same paths the upstream CMake does, for example
`python uwp\build_engine.py src/engine/platform`, which is the fast way to check one edit.
`build_thirdparty.py` rewrites `build/pt-uwp/link-objs.rsp` from every object, so run it after
`build_engine.py` before linking.

`build-sdl3-uwp.bat` clones <https://github.com/worleydl/SDL3-uwp-dev> into `SDL3-uwp-dev/` at
the repository root when the folder is absent, and pins it to `ec2e0e7`. The tree there is
pinned for a reason: HEAD does not configure, and this commit is the one the other Xbox ports
on this machine proved on hardware. SDL3 is a DLL, not a static library: a static /ZW archive
carries vccorlib's C++/CX main stub, and the clang-cl exe cannot satisfy it.

## What the console build changes

1. **Shaders.** A UWP app on Xbox gets shader model 6.4 at most. `build_shaders.py` builds 6.4
   DXIL (`PT_SM=64`) and leaves out the 13 ray tracing and path tracing passes.
   `d3d12_device_impl.cpp` requires 6.4 and turns ray tracing off under `PT_UWP`.
2. **Swap chain.** `DxgiPresenter` uses `CreateSwapChainForCoreWindow` with the window from
   `SDL_PROP_WINDOW_WINRT_WINDOW_POINTER`, `FLIP_SEQUENTIAL`, alpha ignored, no tearing flag.
3. **Window loop.** A UWP app that never runs its CoreWindow dispatcher gets no input and a
   swap chain that nothing composites. `engine_entry.cpp` exposes
   `pt_uwp_pump_core_window()`, and `src/main.cpp` calls it once a frame from its event pump.
4. **Adapter.** The device is made from the default adapter; `d3d12_device.cpp` finds its DXGI
   adapter by LUID when `IDXGIDevice::GetAdapter` fails.
5. **Audio.** The console session exposes no WASAPI device, so the engine's audio device opens
   an XAudio2 sink instead (`src/engine/audio/uwp_xaudio.cpp`).
6. **Gamepad.** SDL's own Windows.Gaming.Input driver listens to `RawGameController`, and that
   list stays empty on this console. The host polls `Gamepad::Gamepads()` itself and feeds an
   SDL virtual gamepad each frame: a probe attach learns the GUID, a standard mapping is added
   for it, and the real pad follows. The right stick is clamped to a circle before it goes in,
   because the camera scales with the stick length. The pad's rumble and trigger rumble
   callbacks drive `Gamepad.Vibration`.
7. **User data.** The install folder is read-only: settings, saves, mods and logs go to
   `LocalState`.
8. **Data staging.** The host finds the game folder by itself and logs every place it tried. A
   folder counts when it holds `chunk1.psarc` or `texture.qar`. Order: `E:\PT\game\CUSA01127`,
   `E:\PT\game`, `E:\PT`, `E:\CUSA01127`, then the same names in `LocalState`, then a scan three
   folders deep (at most 4000 folders).

## Logs

The host writes `LocalState\pt-uwp.log` and `E:\pt-uwp.log`; the game writes
`LocalState\engine.log`. `PT_UWP_SMOKE=1` runs only the platform smoke test and exits.

Read them from a PC with Device Portal:

```
https://<console>:11443/api/filesystem/apps/file?knownfolderid=LocalAppData
  &packagefullname=UWPT_1.0.0.0_x64__<hash>&path=\LocalState&filename=engine.log
```

## Known gaps

- Ray tracing and path tracing are off (no shader model 6.6 on the console).
- The DualSense speaker path and the gyro are not used by this pad bridge.
- The package is signed with a local dev certificate; it is not a Store identity.
