# UWPT — P.T. on Xbox

UWPT runs **P.T.**, the 2014 PS4 teaser, natively on Xbox in Developer Mode. It is built on
[pt-pc](https://github.com/LoreanXavier/pt-pc) (the Hallway Engine port) and drawn through
DirectX 12 in a UWP app: no emulator and no streaming. The package contains the engine only;
the game files are read from your own dump on a USB drive.

## Status

1.0 is a playable single-player build. Working on hardware: boot into the hallway, DirectX 12
rendering at 1080p, XAudio2 sound, gamepad movement and look, button prompts and rumble.

Not in this build: ray tracing and path tracing (the console allows shader model 6.4), the
DualSense speaker, and any form of retail Store distribution — this is a Developer Mode
homebrew package.

## Requirements

- An Xbox One or Xbox Series console in **Developer Mode**. A retail console cannot install this.
- The P.T. game files from your own copy (`chunk1.psarc`, `texture.qar`, and optionally
  `pathid_list_ps4.bin`).
- A USB drive formatted **NTFS**.
- A Windows PC with the Windows SDK, which provides `WinAppDeployCmd.exe`.

## Install

1. **Developer Mode.** Activate it on the console with Microsoft's Dev Mode activation app, and
   turn on Device Portal in Dev Home.
2. **Trust the signing certificate.** The package is signed with a self-signed certificate,
   `CN=PTPCDev`. Install `dist/PTPCDev.cer` on the console first — Device Portal → Certificates,
   or copy it over and choose *Install Certificate* → *Local Machine* → *Trusted People*.
   Without this the console refuses the package.
3. **Prepare the USB drive.** Dev Mode maps the stick to `E:\`. Put the game files in
   `E:\PT\game\CUSA01127\`. Any of these folders is found automatically: `E:\PT\game\CUSA01127`,
   `E:\PT\game`, `E:\PT`, `E:\CUSA01127`, and the same names inside the app's `LocalState`.
4. **Deploy.**

        WinAppDeployCmd.exe install -file UWPT-1.0.msix -ip <console-ip>

   The first pairing also needs `-pin <pin>` from Dev Home → *Show Visual Studio Pin*; later
   deploys only need the IP.

The app writes `pt-uwp.log` (host) and `engine.log` (game) to its `LocalState`.

## Build

Needs Visual Studio 2022 Build Tools with clang-cl, Windows SDK 10.0.26100, the Vulkan SDK
(for `glslc` and `spirv-opt`), Python 3, and CMake with Ninja for SDL3.

```
uwp\build-sdl3-uwp.bat                 # SDL3.dll for WindowsStore (clones SDL3-uwp-dev if absent)
powershell -File uwp\make-cert.ps1     # once: PTPCDev.pfx and .cer
python uwp\build_engine.py             # engine and game sources, clang-cl, WINAPI_FAMILY_APP
python uwp\build_thirdparty.py         # third-party sources the engine links
set PT_SM=64
python uwp\build_shaders.py            # DXIL shaders at shader model 6.4
uwp\build.bat                          # host exe, layout, UWPT.msix, signature
uwp\deploy.bat <console-ip> [pin]
```

`uwp/README.md` describes what the console build changes and why. The shader tools are not in
the repository: `build_shaders.py` expects them in `build/tools` (DXC 1.9 and a
`spirv_to_hlsl.exe` build). The shaders in this repository are prebuilt, so a playable package
does not need them.

## Support

Help support my projects: **[ko-fi.com/drrockso85](https://ko-fi.com/drrockso85)**

## Licence

The engine and this fork are **GPL-3.0** with the upstream additional terms: keep
"Built on Hallway Engine by LoreanXavier" in the credits and publish changes under the same
licence. See `LICENSE`, `ADDITIONAL-TERMS.md` and `THIRD-PARTY.md`.
