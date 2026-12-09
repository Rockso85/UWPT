"""Compiles the third-party sources the engine links, for the UWP build.

The engine's CMake would fetch and build these itself; this machine has no WindowsStore
CMake platform, so clang-cl builds them here with the same flags as uwp/build_engine.py.
The objects land next to the engine objects and are listed in build/pt-uwp/link-objs.rsp
for uwp/build.bat.

Usage:
    python uwp/build_thirdparty.py
"""
import glob
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_engine as be  # noqa: E402  (the flags, the compiler, the object folder)

TP = os.path.join(be.ROOT, "uwp", "third_party")
OUT = os.path.join(be.OUT, "tp")

# (folder, pattern, extra defines, C or C++, forced include)
LUA_FI = os.path.join(be.ROOT, "uwp", "app", "lua_uwp_compat.h")
GROUPS = [
    ("zlib", "*.c", [], "c", None),
    ("lua51/src", "l*.c", ["LUA_USE_WINDOWS"], "c", LUA_FI),
    ("zstd/lib/common", "*.c", ["ZSTD_DISABLE_ASM"], "c", None),
    ("zstd/lib/compress", "*.c", ["ZSTD_DISABLE_ASM"], "c", None),
    ("zstd/lib/decompress", "*.c", ["ZSTD_DISABLE_ASM"], "c", None),
    ("zstd/lib/dictBuilder", "*.c", ["ZSTD_DISABLE_ASM"], "c", None),
    ("ogg/src", "*.c", [], "c", None),
    ("vorbis/lib", "*.c", [], "c", None),
    ("sbc/src", "*.c", [], "c", None),
    ("volk", "volk.c", ["VK_NO_PROTOTYPES"], "c", None),
    ("imgui", "imgui*.cpp", [], "c++", None),
    ("imgui/backends", "imgui_impl_dx12.cpp", [], "c++", None),
    ("imgui/backends", "imgui_impl_sdl3.cpp", [], "c++", None),
    ("imgui/backends", "imgui_impl_vulkan.cpp", [], "c++", None),
    ("d3d12ma/src", "D3D12MemAlloc.cpp", [], "c++", None),
]


def wwise_codebooks():
    """The Wwise Vorbis codebook library, as a C file (cmake/Dependencies.cmake does the same).

    The game's .wem files need it; ww2ogg publishes the packed library and its hash.
    """
    import hashlib
    import urllib.request

    expected = "00a93eab267d281401b1efd54e888a2e183299b9e6c446c48d09f701a89d9d27"
    cache = os.path.join(be.OUT, "_deps", "ww2ogg")
    os.makedirs(cache, exist_ok=True)
    binary = os.path.join(cache, "packed_codebooks_aoTuV_603.bin")
    if not os.path.exists(binary):
        url = "https://raw.githubusercontent.com/hcs64/ww2ogg/master/packed_codebooks_aoTuV_603.bin"
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != expected:
            raise SystemExit("ww2ogg codebooks: the download does not match its hash")
        with open(binary, "wb") as out:
            out.write(data)
    source = os.path.join(cache, "wwise_codebooks.c")
    data = open(binary, "rb").read()
    with open(source, "w", encoding="ascii", newline="\r\n") as out:
        out.write("#include <stddef.h>\n")
        out.write("const unsigned char pt_wwise_codebooks[] = {")
        out.write(",".join("0x%02x" % byte for byte in data))
        out.write("};\nconst size_t pt_wwise_codebooks_size = %d;\n" % len(data))
    return source


def sources(folder, pattern):
    found = sorted(glob.glob(os.path.join(TP, folder, pattern)))
    # the Lua standalone interpreter and compiler have their own main()
    # lua.c/luac.c have their own main(); vorbis misc.c/psytune.c/tone.c are the
    # encoder's debug and tuning tools, not part of the decoder.
    skip = ("lua.c", "luac.c", "misc.c", "psytune.c", "tone.c", "barkmel.c")
    return [f for f in found if os.path.basename(f) not in skip]


def compile_one(job):
    path, defines, language, forced = job
    rel = os.path.relpath(path, TP).replace("\\", "/")
    if rel.startswith(".."):
        rel = "extern/" + os.path.basename(path)
    obj = os.path.join(OUT, rel.replace("/", "__") + ".obj")
    log = obj + ".log"
    cmd = [be.CLANG, "/nologo", "/c", "/MD", "/O2", "/W0", "/utf-8"]
    if language == "c++":
        cmd += ["/std:c++20", "/EHsc"]
    cmd += ["/D" + d for d in be.DEFINES + defines]
    cmd += ["/I" + i for i in be.INCLUDE]
    if forced:
        cmd += ["/FI" + forced]
    cmd += ["/Fo" + obj, path]
    with open(log, "w", encoding="utf-8", errors="replace") as out:
        code = subprocess.call(cmd, stdout=out, stderr=subprocess.STDOUT)
    if code == 0 and os.path.exists(obj):
        os.remove(log)
        return rel, None
    first = ""
    with open(log, encoding="utf-8", errors="replace") as text:
        for line in text:
            if " error " in line or line.lstrip().startswith("error"):
                first = line.strip()
                break
    return rel, first or "failed with no error line"


def main():
    os.makedirs(OUT, exist_ok=True)
    jobs = [(wwise_codebooks(), [], "c", None)]
    for folder, pattern, defines, language, forced in GROUPS:
        for path in sources(folder, pattern):
            jobs.append((path, defines, language, forced))
    print(f"[thirdparty] {len(jobs)} sources")
    failures = []
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 8) as pool:
        for rel, error in pool.map(compile_one, jobs):
            if error:
                failures.append(rel)
                print(f"FAIL {rel}\n     {error}")
    print(f"[thirdparty] compiled OK: {len(jobs) - len(failures)}  FAILED: {len(failures)}")

    # The link list: every engine object (the census in build_engine.py) and these.
    objects = sorted(glob.glob(os.path.join(be.OBJ, "*.obj")))
    if not objects:
        print("[thirdparty] no engine objects: run python uwp/build_engine.py first")
        return 1
    objects += sorted(glob.glob(os.path.join(OUT, "*.obj")))
    rsp = os.path.join(be.OUT, "link-objs.rsp")
    with open(rsp, "w", encoding="utf-8", newline="\r\n") as out:
        for obj in objects:
            out.write('"' + obj + '"\n')
    print(f"[thirdparty] {len(objects)} objects listed in {rsp}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
