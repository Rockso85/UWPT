# Third-party components

`LICENSE` is the GPL-3.0 text that covers pt-pc, the engine this fork builds on, and the UWP
changes in `uwp/`. `ADDITIONAL-TERMS.md` holds the upstream additional terms. This page
summarises what matters when redistributing a build or a binary.

## The fork

- **pt-pc / Hallway Engine** — GPL-3.0, Copyright (C) LoreanXavier. <https://github.com/LoreanXavier/pt-pc>
  This repository is a fork of it; the UWP host (`uwp/`), the console build scripts and the
  platform edits are the changes. Every change stays under the same licence.
- The engine's third-party libraries keep their own terms. The ones below are the copies in
  `uwp/third_party/`.

## Bundled libraries (all under `uwp/third_party/`)

| Component | Licence |
| --- | --- |
| SDL3 (built separately from [SDL3-uwp-dev](https://github.com/worleydl/SDL3-uwp-dev)) | zlib |
| Dear ImGui | MIT |
| GLM | MIT |
| zlib | zlib |
| Zstandard | BSD-3-Clause |
| Lua 5.1 | MIT |
| stb | Public domain / MIT |
| libogg, libvorbis | BSD-3-Clause |
| BlueZ SBC | LGPL-2.1-or-later |
| D3D12MemoryAllocator | MIT |
| DirectX 12 Agility SDK | Microsoft licence, redistributable |

`uwp/third_party/sbc/include/sbc.h` carries one local change: `int16_t alignas(sizeof(int))`
became `alignas(sizeof(int)) int16_t`, because clang rejects the original placement and the
UWP build uses clang-cl. The behaviour is the same.

## Framework and runtime

- **Microsoft.VCLibs.140.00** is a framework dependency in `uwp/AppxManifest.xml`. The package
  does not contain it; the console provides it.
- **SDL3.dll** is built from the SDL3-uwp-dev fork and copied into the package. It is zlib.
- The DirectX 12 shaders are built from the engine's own GLSL sources with glslc, spirv-opt
  and DXC, at shader model 6.4 for the console.

## Not in the package

Vulkan, the ray tracing and path tracing passes, whisper.cpp, DirectInput, crash dump
collection and the DualSense speaker path are not compiled or shipped. Their source stays in
the tree with its own notice.
