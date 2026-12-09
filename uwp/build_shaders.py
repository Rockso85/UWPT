"""Builds the DXIL shaders for the D3D12 backend, the chain in pt-pc/cmake/D3D12Shaders.cmake.

glslc -DPT_D3D12 -> SPIR-V, spirv-opt -O --preserve-interface, the SPIR-V -> HLSL translator
(build/tools/spirv_to_hlsl.exe), dxc SM 6.6, dxv. The .dxil and .dxil.json land in
uwp/layout/shaders, where the engine finds them next to UWPT.exe (ResourceDir).

Tools: from the DXC v1.9.2609 package and the SPIRV-Cross 6c09849 build, in build/tools.
"""
import glob
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHADERS = os.path.join(ROOT, "shaders")
WORK = os.path.join(ROOT, "build", "pt-uwp", "d3d12_work")
OUT = os.path.join(ROOT, "uwp", "layout", "shaders")
VULKAN = os.environ.get("VULKAN_SDK", r"C:\VulkanSDK\1.4.363.0")
GLSLC = os.path.join(VULKAN, "Bin", "glslc.exe")
SPIRV_OPT = os.path.join(VULKAN, "Bin", "spirv-opt.exe")
TO_HLSL = os.path.join(ROOT, "build", "tools", "spirv_to_hlsl.exe")
DXC = os.path.join(ROOT, "build", "tools", "dxc", "bin", "x64", "dxc.exe")
DXV = os.path.join(ROOT, "build", "tools", "dxc", "bin", "x64", "dxv.exe")
SM = os.environ.get("PT_SM", "66")

# These passes need shader model 6.6 and the Xbox UWP limit is 6.4. They are the ray tracing
# and path tracing passes, which the console build turns off (the GPU reports no ray tracing).
SM64_SKIP = {
    "light_contact.frag", "light_full.frag", "light_rt.frag", "reflect_make_rt.frag",
    "pt_direct.comp", "pt_indirect.comp", "pt_indirect_rr.comp", "pt_layer.comp", "pt_reference.comp",
    "rt_ao.comp", "rt_gi.comp", "rt_glossy.comp", "rt_light_classify.comp",
}


def run(cmd):
    result = subprocess.run(cmd, cwd=SHADERS, capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"failed: {' '.join(cmd)}\n{result.stdout}\n{result.stderr}")


def main():
    for tool in (GLSLC, SPIRV_OPT, TO_HLSL, DXC):
        if not os.path.exists(tool):
            raise SystemExit(f"missing shader tool: {tool} (run build/tools/make-shader-tools.bat and unpack DXC)")
    os.makedirs(WORK, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    shaders = []
    for ext in (".vert", ".frag", ".comp"):
        shaders += sorted(glob.glob(os.path.join(SHADERS, "*" + ext)))
    failures = 0
    skipped = 0
    for shader in shaders:
        name = os.path.basename(shader)
        if SM != "66" and name in SM64_SKIP:
            print(f"skip {name} (needs shader model 6.6, ray tracing is off here)")
            skipped += 1
            continue
        stage = "vs" if name.endswith(".vert") else "ps" if name.endswith(".frag") else "cs"
        flip = ["--flip-y"] if stage == "vs" else []
        spv = os.path.join(WORK, name + ".spv")
        hlsl = os.path.join(WORK, name + ".hlsl")
        dxil = os.path.join(OUT, name + ".dxil")
        js = os.path.join(OUT, name + ".dxil.json")
        try:
            run([GLSLC, "--target-env=vulkan1.3", "-DPT_D3D12", shader, "-o", spv + ".raw"])
            run([SPIRV_OPT, "--target-env=vulkan1.3", "-O", "--preserve-interface", spv + ".raw", "-o", spv])
            run([TO_HLSL, spv, hlsl, "--sm", SM] + flip + ["--json", js])
            run([DXC, "-nologo", "-T", f"{stage}_6_{SM[1]}", "-E", "main", "-Fo", dxil, hlsl])
            if os.path.exists(DXV):
                check = subprocess.run([DXV, dxil], capture_output=True, text=True)
                if check.returncode != 0:
                    print(f"FAIL {name}: dxv\n{check.stdout}{check.stderr}")
                    failures += 1
                    continue
            print(f"ok   {name}")
        except SystemExit as error:
            print(f"FAIL {name}: {error}")
            failures += 1
    print(f"\n[shaders] {len(shaders) - failures}/{len(shaders)} built into {OUT}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
