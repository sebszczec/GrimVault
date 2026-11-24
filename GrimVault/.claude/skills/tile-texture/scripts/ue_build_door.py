"""Import the door texture sets into Unreal and build the door materials.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_tile.py.
args: --theme Cathedral [--variant Plain] [--index 01] [--rebuild]

Texture sets come from GrimVault/Dungeon/Art/<Theme>/Door/:
  T_<Theme>_Door_<Variant>_<NN>_{Leaf,Lintel,Edge}_{D,N,R,AO}.png
- Always (re)imports them into /Game/Dungeon/<Theme>/Door/Textures.
- Creates the master M_<Theme>_Door only if missing (or with --rebuild, which resets it).
- Points three instances at the sets: MI_<Theme>_Door_LeafLeft and _LeafRight (each shows its
  half of the double-door image) and MI_<Theme>_Door_Lintel (wall cap texture on top).

Door pieces are scaled /Engine/BasicShapes/Cube boxes that move (the leaves swing), so the master
uses mesh UVs, not world position. Faces whose local normal is +-Y are the "front" (the door
image); every other face gets the "side" texture. The cube's -Y face is flipped in U, so both
sides of a leaf show its half of the image the right way round.
"""
import argparse
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--theme", required=True)
parser.add_argument("--variant", default="Plain")
parser.add_argument("--index", default="01")
parser.add_argument("--rebuild", action="store_true")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = f"{PROJECT}Dungeon/Art/{args.theme}/Door"
BASE = f"/Game/Dungeon/{args.theme}/Door"
TEX_DIR, MAT_DIR = f"{BASE}/Textures", f"{BASE}/Materials"
SET = f"T_{args.theme}_Door_{args.variant}_{args.index}"
WALL_TOP = f"/Game/Dungeon/{args.theme}/Wall/Textures/T_{args.theme}_Wall_Plain_01_Top"
MASTER = f"M_{args.theme}_Door"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
GRAY = unreal.TextureCompressionSettings.TC_GRAYSCALE
LINEAR_GRAY = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE

# suffix -> (srgb, compression, parameter suffix, sampler type)
MAPS = {
    "D": (True, unreal.TextureCompressionSettings.TC_DEFAULT, "BaseColorMap", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
    "N": (False, unreal.TextureCompressionSettings.TC_NORMALMAP, "NormalMap", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
    "R": (False, GRAY, "RoughnessMap", LINEAR_GRAY),
    "AO": (False, GRAY, "AOMap", LINEAR_GRAY),
}
PARTS = ["Leaf", "Lintel", "Edge"]

# --- import ---------------------------------------------------------------------------------
tasks = []
for part in PARTS:
    for suffix in MAPS:
        task = unreal.AssetImportTask()
        task.filename = f"{SRC}/{SET}_{part}_{suffix}.png"
        task.destination_path = TEX_DIR
        task.automated = True
        task.replace_existing = True
        tasks.append(task)
asset_tools.import_asset_tasks(tasks)

textures = {}  # (part, suffix) -> texture
for part in PARTS:
    for suffix, (srgb, compression, _, _) in MAPS.items():
        tex = eal.load_asset(f"{TEX_DIR}/{SET}_{part}_{suffix}")
        if tex is None:
            raise RuntimeError(f"import failed: {SRC}/{SET}_{part}_{suffix}.png")
        tex.set_editor_property("srgb", srgb)
        tex.set_editor_property("compression_settings", compression)
        # Doors spawn at runtime, so streamed mips start blurry; they are small anyway.
        tex.set_editor_property("never_stream", True)
        eal.save_loaded_asset(tex)
        textures[(part, suffix)] = tex
for suffix in MAPS:
    tex = eal.load_asset(f"{WALL_TOP}_{suffix}")
    if tex is None:
        raise RuntimeError(f"missing wall top texture {WALL_TOP}_{suffix}; build the wall first")
    textures[("WallTop", suffix)] = tex


# --- master ---------------------------------------------------------------------------------
def scalar(mat, param, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", param)
    node.set_editor_property("default_value", value)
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


def sampler(mat, prefix, default, suffix, uv, x, y):
    _, _, param, sampler_type = MAPS[suffix]
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", prefix + param)
    node.set_editor_property("texture", textures[(default, suffix)])
    node.set_editor_property("sampler_type", sampler_type)
    lib.connect_material_expressions(uv, "", node, "UVs")
    return node


def build_master():
    mat = asset_tools.create_asset(MASTER, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    texcoord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 0)
    vnormal = lib.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1900, 200)
    local = lib.create_material_expression(mat, unreal.MaterialExpressionTransform, -1700, 200)
    local.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    local.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    lib.connect_material_expressions(vnormal, "", local, "")

    front_uv = custom(mat, "DoorFrontUV",
                      "float u = N.y < 0 ? 1 - UV.x : UV.x;\nreturn float2(u * UScale + UOffset, UV.y);",
                      [("UV", texcoord, ""), ("N", local, ""),
                       ("UScale", scalar(mat, "UScale", 1.0, -1900, 400), ""),
                       ("UOffset", scalar(mat, "UOffset", 0.0, -1900, 500), "")],
                      unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1450, -200)
    is_front = custom(mat, "IsFront", "return abs(normalize(N).y) > 0.5 ? 1.0 : 0.0;",
                      [("N", local, "")], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -1450, 150)

    front = {sfx: sampler(mat, "Front", "Leaf", sfx, front_uv, -1100, -900 + 250 * i)
             for i, sfx in enumerate(MAPS)}
    side = {sfx: sampler(mat, "Side", "Edge", sfx, texcoord, -1100, 200 + 250 * i)
            for i, sfx in enumerate(MAPS)}

    def pick(sfx, out, y):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -750, y)
        lib.connect_material_expressions(side[sfx], out, node, "A")
        lib.connect_material_expressions(front[sfx], out, node, "B")
        lib.connect_material_expressions(is_front, "", node, "Alpha")
        return node

    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -750, -700)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    tint = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -450, -500)
    lib.connect_material_expressions(pick("D", "RGB", -500), "", tint, "A")
    lib.connect_material_expressions(color, "", tint, "B")
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -450, 300)
    lib.connect_material_expressions(pick("R", "R", 300), "", rough, "A")
    lib.connect_material_expressions(scalar(mat, "RoughnessScale", 1.0, -750, 450), "", rough, "B")

    lib.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(pick("N", "RGB", 0), "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(pick("AO", "R", 600), "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


master_path = f"{MAT_DIR}/{MASTER}"
if args.rebuild and eal.does_asset_exist(master_path):
    eal.delete_asset(master_path)
master = eal.load_asset(master_path) if eal.does_asset_exist(master_path) else build_master()


# --- instances ------------------------------------------------------------------------------
def instance(name, front, side, scalars):
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        mi = eal.load_asset(path)
    else:
        mi = asset_tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, master)
    for suffix, (_, _, param, _) in MAPS.items():
        lib.set_material_instance_texture_parameter_value(mi, "Front" + param, textures[(front, suffix)])
        lib.set_material_instance_texture_parameter_value(mi, "Side" + param, textures[(side, suffix)])
    for param, value in scalars.items():
        lib.set_material_instance_scalar_parameter_value(mi, param, value)
    eal.save_loaded_asset(mi)
    unreal.log_warning(f"DOOR_BUILD_OK {path}.{name}")


instance(f"MI_{args.theme}_Door_LeafLeft", "Leaf", "Edge", {"UScale": 0.5, "UOffset": 0.0})
instance(f"MI_{args.theme}_Door_LeafRight", "Leaf", "Edge", {"UScale": 0.5, "UOffset": 0.5})
instance(f"MI_{args.theme}_Door_Lintel", "Lintel", "WallTop", {"UScale": 1.0, "UOffset": 0.0})
