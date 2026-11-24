"""Build the torch fire materials in /Game/Dungeon/FX.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_tile.py.
args: [--flipbook Dungeon/Art/FX/T_TorchFlame_Flipbook.png] [--frames 4]

The flame is drawn by AGrimVaultTorch as camera-facing cards (UMaterialBillboardComponent), not
particles, so everything here is a plain material with no hand-set assets:
- T_TorchFlame_Flipbook: the sheet, frames x frames cells, read left to right, top to bottom.
- M_TorchFlame: unlit, additive, tinted by Tint (towards red). Plays the sheet with Time (FPS frames per second, cross-fading
  neighbouring frames), offset by the per-torch Phase (0..1). Emissive = frame x EmissiveBoost x
  Brightness (the actor drives Brightness with its light flicker), softened where it meets walls.
- M_TorchGlow: unlit, additive soft radial halo in Color x GlowStrength x Brightness.
Both are rebuilt on every run; the actor sets their parameters per torch.
"""
import argparse
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--flipbook", default="Dungeon/Art/FX/T_TorchFlame_Flipbook.png",
                    help="sheet path, relative to the project folder")
parser.add_argument("--frames", type=int, default=4, help="cells per row and column of the sheet")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
FX_DIR = "/Game/Dungeon/FX"
TEXTURE = "T_TorchFlame_Flipbook"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2


def import_flipbook(path):
    task = unreal.AssetImportTask()
    task.filename = f"{PROJECT}{path}"
    task.destination_path = FX_DIR
    task.destination_name = TEXTURE
    task.automated = True
    task.replace_existing = True
    asset_tools.import_asset_tasks([task])
    tex = eal.load_asset(f"{FX_DIR}/{TEXTURE}")
    if tex is None:
        raise RuntimeError(f"import failed: {task.filename}")
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    # Torches spawn at runtime, so streamed mips would start blurry.
    tex.set_editor_property("never_stream", True)
    eal.save_loaded_asset(tex)
    return tex


def new_material(name):
    path = f"{FX_DIR}/{name}"
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, FX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    return mat


def scalar(mat, param, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", param)
    node.set_editor_property("default_value", value)
    return node


def constant(mat, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property("r", value)
    return node


def custom(mat, desc, code, inputs, output_type, x, y):
    """HLSL Custom node; `inputs` is a list of (pin name, source expression, source output)."""
    node = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("description", desc)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output_type)
    pins = []
    for name, _, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    for name, src, out in inputs:
        if not lib.connect_material_expressions(src, out, node, name):
            raise RuntimeError(f"{desc}: pin not connected: {name}")
    return node


def multiply(mat, a, a_out, b, b_out, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    lib.connect_material_expressions(a, a_out, node, "A")
    lib.connect_material_expressions(b, b_out, node, "B")
    return node


def soft_edge(mat, x, y):
    """1 away from geometry, fading to 0 where the card cuts into a wall or floor."""
    node = lib.create_material_expression(mat, unreal.MaterialExpressionDepthFade, x, y)
    node.set_editor_property("fade_distance_default", 15.0)
    return node


def finish(mat, emissive, name):
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log_warning(f"FIRE_BUILD_OK {FX_DIR}/{name}.{name}")


def build_flame(flipbook):
    mat = new_material("M_TorchFlame")
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1600, 0)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1600, 150)
    fps = scalar(mat, "FPS", 14.0, -1600, 250)
    phase = scalar(mat, "Phase", 0.0, -1600, 350)
    frames = constant(mat, float(args.frames), -1600, 450)
    clock = [("Time", time, ""), ("FPS", fps, ""), ("Phase", phase, ""), ("Frames", frames, "")]

    frame_uv = (
        "float n = Frames * Frames;\n"
        "float f = fmod(floor(Time * FPS + Phase * n) + Next, n);\n"
        "float2 cell = float2(fmod(f, Frames), floor(f / Frames));\n"
        "return (UV + cell) / Frames;")
    uv_now = custom(mat, "FrameUV", frame_uv, [("UV", uv, ""), *clock, ("Next", constant(mat, 0.0, -1600, 550), "")],
                    FLOAT2, -1200, -100)
    uv_next = custom(mat, "NextFrameUV", frame_uv, [("UV", uv, ""), *clock, ("Next", constant(mat, 1.0, -1600, 650), "")],
                     FLOAT2, -1200, 150)
    blend = custom(mat, "FrameBlend", "return frac(Time * FPS + Phase * Frames * Frames);", clock, FLOAT1, -1200, 400)

    samples = []
    for i, coords in enumerate((uv_now, uv_next)):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -100 + 250 * i)
        node.set_editor_property("parameter_name", "Flipbook")
        node.set_editor_property("texture", flipbook)
        lib.connect_material_expressions(coords, "", node, "UVs")
        samples.append(node)
    lerp = lib.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -600, 0)
    lib.connect_material_expressions(samples[0], "RGB", lerp, "A")
    lib.connect_material_expressions(samples[1], "RGB", lerp, "B")
    lib.connect_material_expressions(blend, "", lerp, "Alpha")

    tint = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 150)
    tint.set_editor_property("parameter_name", "Tint")
    # Pulls the sheet's yellow-orange towards ember red, to match the 1700 K torch light.
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 0.8, 0.65, 1.0))
    tinted = multiply(mat, lerp, "", tint, "", -500, 0)
    boost = multiply(mat, tinted, "", scalar(mat, "EmissiveBoost", 1.3, -600, 250), "", -400, 0)
    lit = multiply(mat, boost, "", scalar(mat, "Brightness", 1.0, -600, 350), "", -250, 0)
    finish(mat, multiply(mat, lit, "", soft_edge(mat, -400, 300), "", -100, 0), "M_TorchFlame")


def build_glow():
    mat = new_material("M_TorchGlow")
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    falloff = custom(mat, "GlowFalloff", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                     [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -800, 200)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.3, 0.06, 1.0))
    tinted = multiply(mat, falloff, "", color, "", -550, 0)
    strong = multiply(mat, tinted, "", scalar(mat, "GlowStrength", 0.3, -800, 400), "", -400, 0)
    lit = multiply(mat, strong, "", scalar(mat, "Brightness", 1.0, -800, 500), "", -250, 0)
    finish(mat, multiply(mat, lit, "", soft_edge(mat, -400, 300), "", -100, 0), "M_TorchGlow")


build_flame(import_flipbook(args.flipbook))
build_glow()

# The first version drew the flame with an unconfigured Niagara fountain; it is no longer used.
if eal.does_asset_exist(f"{FX_DIR}/NS_TorchFire"):
    eal.delete_asset(f"{FX_DIR}/NS_TorchFire")
    unreal.log_warning("FIRE_BUILD_OK removed NS_TorchFire")
