"""Rebuild the standalone validation harness from package sources and local toolchains."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
SHADERS = HERE.parents[1] / "Runtime" / "Resources" / "GrassEngine"


def run(*args):
    subprocess.run([str(arg) for arg in args], check=True)


def compile_shader(options, source, entry, target, variants=()):
    name = entry + "".join(variants)
    output = Path(name + ".spv")
    if options.ue_engine:
        cmd = ["./DxcDriver", source, output]
    else:
        cmd = [options.dxc, source, "-Fo", output]
    cmd += ["-T", target, "-E", entry, "-spirv", "-fspv-target-env=vulkan1.1", "-O3", "-I", SHADERS]
    if target != "cs_6_0":
        stage = "VERTEX" if target == "vs_6_0" else "FRAGMENT"
        cmd += ["-I", options.graphics, "-I", options.cg_includes,
                "-DUNITY_COMPILER_HLSL=1", "-DSHADER_API_D3D11=1", "-DSHADER_TARGET=45",
                "-DUNITY_VERSION=600000", "-DSHADER_STAGE_" + stage + "=1", "-HV", "2018"]
        cmd += ["-D" + variant for variant in variants]
    run(*cmd)
    if not variants:
        run(options.spirv_cross, output, "--msl", "--msl-version", "24000", "--output", entry + ".metal")


def build(options):
    if options.ue_engine:
        third = options.ue_engine / "Source" / "ThirdParty" / "ShaderConductor" / "ShaderConductor"
        headers = third / "External" / "DirectXShaderCompiler" / "include"
        libs = options.ue_engine / "Binaries" / "ThirdParty" / "ShaderConductor" / "Mac"
        run("clang++", "-std=c++17", "-I", headers, "-L", libs, "-Wl,-rpath," + str(libs),
            "-ldxcompiler", HERE / "DxcDriver.cpp", "-o", "DxcDriver")

    for kernel in ("CullPatches", "CullTufts", "CullTuftsSmooth"):
        compile_shader(options, SHADERS / "GrassCull.compute", kernel, "cs_6_0")

    # Use the actual shared and per-pass source. Only the outer ShaderLab metadata is excluded.
    text = (SHADERS / "Grass.shader").read_text()
    common = re.search(r"HLSLINCLUDE(.*?)ENDHLSL", text, re.S)[1]
    stages = {}
    for program in re.findall(r"HLSLPROGRAM(.*?)ENDHLSL", text, re.S):
        vertex = re.search(r"#pragma vertex (\w+)", program)[1]
        fragment = re.search(r"#pragma fragment (\w+)", program)[1]
        source = Path(vertex + ".hlsl")
        source.write_text(common + "\n" + program)
        stages[vertex] = (source, "vs_6_0")
        stages[fragment] = (source, "ps_6_0")

    variants = [(name, ()) for name in stages]
    variants += [("GrassFragment", (shadow, soft, "FOG_EXP2"))
                 for shadow in ("_MAIN_LIGHT_SHADOWS", "_MAIN_LIGHT_SHADOWS_CASCADE", "_MAIN_LIGHT_SHADOWS_SCREEN")
                 for soft in ("_SHADOWS_SOFT", "_SHADOWS_SOFT_MEDIUM")]
    variants.extend([("NormalFragment", ("_GBUFFER_NORMALS_OCT",)),
                     ("ShadowVertex", ("_CASTING_PUNCTUAL_LIGHT_SHADOW",)),
                     ("GrassVertex", ("FOG_LINEAR",))])
    for name, defines in variants:
        source, target = stages[name]
        compile_shader(options, source, name, target, defines)

    print(f"Compiled three compute entry points and {len(variants)} graphics stages/variants.")
    shutil.copyfile(HERE / "Backdrop.metal", "Backdrop.metal")
    for probe in ("MetalProbe", "TransitionProbe"):
        run("clang++", "-fobjc-arc", "-std=c++17", "-O2", "-framework", "Foundation",
            "-framework", "Metal", "-framework", "CoreGraphics", "-framework", "ImageIO",
            HERE / (probe + ".mm"), "-o", probe)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--graphics", type=Path, required=True,
                        help="Graphics checkout root containing Packages/com.unity.render-pipelines.*")
    parser.add_argument("--cg-includes", type=Path, required=True, help="Folder containing UnityIndirect.cginc")
    parser.add_argument("--spirv-cross", default="spirv-cross")
    compiler = parser.add_mutually_exclusive_group()
    compiler.add_argument("--dxc", default="dxc")
    compiler.add_argument("--ue-engine", type=Path, help="Use DXC from a local Unreal Engine 5.8 Engine folder")
    if Path.cwd().is_relative_to(HERE.parents[1]):
        parser.error("Run in a scratch folder outside the Unity package.")
    build(parser.parse_args())
