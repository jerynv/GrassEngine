"""Compile the actual valley graphics passes in a scratch directory beside the meadow probe."""
import argparse
from pathlib import Path
import re
import shutil
import sys

sys.dont_write_bytecode = True
from prepare import SHADERS, compile_shader, run


def build(options):
    shutil.copyfile(SHADERS / "CloudCells.bytes", "CloudCells.bytes")
    Path("Fells").mkdir(exist_ok=True)
    for scan in (SHADERS / "Fells").glob("*.jpg"):
        shutil.copyfile(scan, Path("Fells") / scan.name)
    for kernel in ("CloudDensityBake", "CloudLightBake", "CloudMapBake", "CloudHold"):
        compile_shader(options, SHADERS / "ValleyCloudBake.compute", kernel, "cs_6_0")
    count = 0
    for shader in ("Valley", "ValleyWater", "ValleySky", "ValleyCloudSky", "ValleyRanges", "ValleyHighlands"):
        text = (SHADERS / (shader + ".shader")).read_text()
        common = re.search(r"HLSLINCLUDE(.*?)ENDHLSL", text, re.S)[1]
        for program in re.findall(r"HLSLPROGRAM(.*?)ENDHLSL", text, re.S):
            vertex = re.search(r"#pragma vertex (\w+)", program)[1]
            fragment = re.search(r"#pragma fragment (\w+)", program)[1]
            source = Path(vertex + ".hlsl")
            source.write_text(common + "\n" + program)
            for entry, target in ((vertex, "vs_6_0"), (fragment, "ps_6_0")):
                foliage = {"Valley": "VALLEY_LEAVES", "ValleyRanges": "VALLEY_WOODS"}.get(shader)
                if entry == "ChannelFragment":
                    foliage = "VALLEY_LOCH"
                for leaves in ((), (foliage,)) if foliage else ((),):
                    variants = [leaves]
                    if shader == "Valley" and target == "ps_6_0":
                        variants.append(leaves + ("LOD_FADE_CROSSFADE",))
                    if entry in ("SurfaceFragment", "ChannelFragment", "FellFragment"):
                        variants += [leaves + (shadow, "_SHADOWS_SOFT_MEDIUM", "FOG_EXP2")
                                     for shadow in ("_MAIN_LIGHT_SHADOWS", "_MAIN_LIGHT_SHADOWS_CASCADE",
                                                    "_MAIN_LIGHT_SHADOWS_SCREEN")]
                    if entry in ("RangeVertex", "RangeFragment"):
                        variants.extend([leaves + ("FOG_LINEAR",), leaves + ("FOG_EXP2",)])
                    if "NormalFragment" in entry:
                        variants.append(leaves + ("_GBUFFER_NORMALS_OCT",))
                    if entry == "CloudFragment":
                        variants.append(("CLOUD_DIRECT_REFERENCE",))
                    if entry == "SurfaceShadowVertex":
                        variants.append(leaves + ("_CASTING_PUNCTUAL_LIGHT_SHADOW",))
                    for defines in variants:
                        compile_shader(options, source, entry, target, defines)
                        if defines == ("CLOUD_DIRECT_REFERENCE",):
                            run(options.spirv_cross, entry + defines[0] + ".spv", "--msl", "--msl-version",
                                "24000", "--output", entry + "Direct.metal")
                        if foliage and defines == (foliage,):
                            suffix = "Loch" if foliage == "VALLEY_LOCH" else "Leaves"
                            run(options.spirv_cross, entry + foliage + ".spv", "--msl", "--msl-version",
                                "24000", "--output", entry + suffix + ".metal")
                        count += 1
    # Exercise the package's single-directional-shadow receiver in the standalone render.
    for stem, tag in (("Surface", ""), ("Surface", "Leaves"), ("Channel", ""), ("Channel", "Loch"),
                      ("Fell", ""), ("Grass", "")):
        variants = {"Leaves": ("VALLEY_LEAVES",), "Loch": ("VALLEY_LOCH",), "": ()}
        defines = variants[tag] + ("_MAIN_LIGHT_SHADOWS",)
        source = Path(stem + "Vertex.hlsl")
        entry = stem + "Fragment"
        compile_shader(options, source, entry, "ps_6_0", defines)
        run(options.spirv_cross, entry + "".join(defines) + ".spv", "--msl", "--msl-version",
            "24000", "--output", entry + tag + "Shade.metal")
    compile_shader(options, Path("FellVertex.hlsl"), "FellFragment", "ps_6_0",
                   ("_MAIN_LIGHT_SHADOWS", "FELL_ALL_LAYERS"))
    run(options.spirv_cross, "FellFragment_MAIN_LIGHT_SHADOWSFELL_ALL_LAYERS.spv", "--msl",
        "--msl-version", "24000", "--output", "FellFragmentDirect.metal")
    print(f"Compiled {count} valley stages/variants plus four cloud kernels and six shadow receivers, plus the terrain reference.")
    run("clang++", "-fobjc-arc", "-std=c++17", "-O2", "-framework", "Foundation",
        "-framework", "Metal", "-framework", "CoreGraphics", "-framework", "ImageIO",
        Path(__file__).resolve().with_name("ValleyProbe.mm"), "-o", "ValleyProbe")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--graphics", type=Path, required=True)
    parser.add_argument("--cg-includes", type=Path, required=True)
    parser.add_argument("--spirv-cross", default="spirv-cross")
    compiler = parser.add_mutually_exclusive_group()
    compiler.add_argument("--dxc", default="dxc")
    compiler.add_argument("--ue-engine", type=Path, help="Use the DxcDriver built by prepare.py")
    if Path.cwd().is_relative_to(SHADERS.parents[2]):
        parser.error("Run in a scratch folder outside the Unity package.")
    build(parser.parse_args())
