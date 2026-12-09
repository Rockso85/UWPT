"""Compiles the Hallway Engine sources for UWP and reports what fails.

The Windows SDK has no WindowsStore CMake platform on this machine (the Surreal port
documents the same thing), and the engine's CMake pulls desktop-only dependencies and
SDKs, so this drives clang-cl directly, the way the UWP builds on this machine are done.

Usage:
    python uwp/build_engine.py                 # every engine and game source
    python uwp/build_engine.py src/engine/core src/engine/platform
    python uwp/build_engine.py --limit 40
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = ROOT
OUT = os.path.join(ROOT, "build", "pt-uwp")
OBJ = os.path.join(OUT, "obj")
LOG = os.path.join(OUT, "logs")

VC = r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207"
SDK = r"C:\Program Files (x86)\Windows Kits\10"
SDKVER = "10.0.26100.0"
VULKAN = os.environ.get("VULKAN_SDK", r"C:\VulkanSDK\1.4.363.0")
VC_DIR = os.path.dirname(os.path.dirname(os.path.dirname(VC)))  # ...\VC (clang-cl lives beside MSVC)
CLANG = os.path.join(VC_DIR, r"Tools\Llvm\x64\bin\clang-cl.exe")
TP = os.path.join(ROOT, "uwp", "third_party")
GEN = os.path.join(ROOT, "uwp", "generated")

INCLUDE = [
    os.path.join(VC, "include"),
    os.path.join(SDK, "Include", SDKVER, "ucrt"),
    os.path.join(SDK, "Include", SDKVER, "um"),
    os.path.join(SDK, "Include", SDKVER, "shared"),
    os.path.join(SDK, "Include", SDKVER, "winrt"),
    os.path.join(SDK, "Include", SDKVER, "cppwinrt"),
    os.path.join(SRC, "src"),
    os.path.join(SRC, "installer", "Native"),
    GEN,
    os.path.join(ROOT, "SDL3-uwp-dev", "include"),
    os.path.join(TP, "glm"),
    os.path.join(TP, "imgui"),
    os.path.join(TP, "imgui", "backends"),
    os.path.join(TP, "vma", "include"),
    os.path.join(TP, "volk"),
    os.path.join(TP, "zstd", "lib"),
    os.path.join(TP, "lua51", "src"),
    os.path.join(TP, "stb"),
    os.path.join(OUT, "generated", "pt-sbc"),
    os.path.join(TP, "sbc", "include"),
    os.path.join(TP, "zlib"),
    os.path.join(TP, "d3d12ma", "include"),
    os.path.join(TP, "agility", "build", "native", "include"),
    os.path.join(TP, "ogg", "include"),
    os.path.join(TP, "vorbis", "include"),
    os.path.join(OUT, "generated"),
    os.path.join(VULKAN, "Include"),
]

DEFINES = [
    "NOMINMAX", "WIN32_LEAN_AND_MEAN", "GLM_FORCE_DEPTH_ZERO_TO_ONE", "GLM_FORCE_RADIANS",
    "VK_NO_PROTOTYPES", "IMGUI_IMPL_VULKAN_USE_VOLK", "PT_GAMEPLUS=1", "PT_UWP=1",
    "SDL_MAIN_HANDLED", "WINAPI_FAMILY=WINAPI_FAMILY_APP", "_WIN32_WINNT=0x0A00",
    # The console has DirectX 12 and no Vulkan, so the DirectX 12 backend is the game's
    # renderer here. Without this the build falls back to Vulkan and cannot open a window.
    "PT_D3D12_GAME=1",
    "UNICODE", "_UNICODE", "_CRT_SECURE_NO_WARNINGS", "ZSTD_DISABLE_ASM",
    'PT_SHADER_DIR="shaders"', 'PT_VOICE_MODEL_DIR="voice"',
    'PT_BUILD_ID="uwp"', 'PT_VERSION="1.1.2"',
]


def sources(paths):
    everything = not paths
    if not paths:
        paths = ["src/engine", "src/game"]
    found = []
    for rel in paths:
        base = os.path.join(SRC, rel.replace("\\", "/"))
        if os.path.isfile(base):
            found.append(base)
            continue
        for root, _dirs, files in os.walk(base):
            for name in files:
                # whisper.cpp is not built for UWP; uwp/app/voice_stub.cpp stands in.
                if name.endswith(".cpp") and name != "voice_recognizer.cpp":
                    found.append(os.path.join(root, name))
    if everything:
        # the game's entry point, pt-pc/src/main.cpp, is one level above the two folders
        found.append(os.path.join(SRC, "src", "main.cpp"))
        found.append(os.path.join(ROOT, "uwp", "app", "voice_stub.cpp"))
    return sorted(found)


def compile_one(path):
    rel = os.path.relpath(path, ROOT).replace("\\", "/")
    stem = rel.replace("/", "__")
    obj = os.path.join(OBJ, stem + ".obj")
    log = os.path.join(LOG, stem + ".log")
    cmd = [CLANG, "/nologo", "/c", "/std:c++20", "/EHsc", "/MD", "/O1", "/W0", "/utf-8"]
    cmd += ["/D" + d for d in DEFINES]
    cmd += ["/I" + i for i in INCLUDE]
    cmd += ["/FI" + os.path.join(ROOT, "uwp", "app", "uwp_compat.h")]
    cmd += ["/Fo" + obj, path]
    with open(log, "w", encoding="utf-8", errors="replace") as out:
        code = subprocess.call(cmd, stdout=out, stderr=subprocess.STDOUT)
    if code == 0 and os.path.exists(obj):
        os.remove(log)
        return rel, None
    first = ""
    try:
        with open(log, encoding="utf-8", errors="replace") as text:
            for line in text:
                if " error " in line or line.lstrip().startswith("error"):
                    first = line.strip()
                    break
    except OSError:
        pass
    return rel, first or "failed with no error line"


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    limit = 0
    for a in sys.argv[1:]:
        if a.startswith("--limit"):
            limit = int(a.split("=")[1]) if "=" in a else 0
    os.makedirs(OBJ, exist_ok=True)
    os.makedirs(LOG, exist_ok=True)
    files = sources(args)
    if limit:
        files = files[:limit]
    print(f"[build] {len(files)} translation units, clang-cl, WINAPI_FAMILY_APP")
    failures = []
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 8) as pool:
        for rel, error in pool.map(compile_one, files):
            if error:
                failures.append((rel, error))
                print(f"FAIL {rel}\n     {error}")
    print(f"\n[build] compiled OK: {len(files) - len(failures)}  FAILED: {len(failures)}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
