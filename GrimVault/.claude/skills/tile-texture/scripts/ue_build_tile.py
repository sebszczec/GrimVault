"""Import a tile texture set into Unreal and make sure its materials exist.

Run headless (editor closed) through the pythonscript commandlet, see SKILL.md.
args: --kind floor|wall --theme Cathedral --tile Floor --variant Plain [--index 01] [--rebuild]

Texture sets come from GrimVault/Dungeon/Art/<Theme>/<Tile>/:
  floor: T_<Theme>_<Tile>_<Variant>_<NN>_{D,N,R,AO,H}.png
  wall:  T_<Theme>_<Tile>_<Variant>_<NN>_{Face,Top}_{D,N,R,AO,H}.png
- Always (re)imports the set into /Game/Dungeon/<Theme>/<Tile>/Textures.
- Creates the master M_<Theme>_<Tile> only if missing (or with --rebuild, which resets it).
- Creates MI_<Theme>_<Tile>_<Variant> if missing and points its texture parameters at this set,
  keeping any scalar values tuned in the editor.

Both masters map textures by world position (tiles are boxes of different sizes) and build
the pixel normal in world space, so normal maps light correctly whatever the mesh tangents are.
"""
import argparse
import os
import stat
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--kind", required=True, choices=["floor", "wall"])
parser.add_argument("--theme", required=True)
parser.add_argument("--tile", required=True)
parser.add_argument("--variant", required=True)
parser.add_argument("--index", default="01")
parser.add_argument("--rebuild", action="store_true")
# Optional instance tints as "R,G,B" (omitted = keep the instance's current value).
parser.add_argument("--tint", help="overall Color tint")
parser.add_argument("--face-tint", help="wall only: FaceTint")
parser.add_argument("--top-tint", help="wall only: TopTint")
parser.add_argument("--height-ratio", type=float, help="floor only: HeightRatio scalar")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = f"{PROJECT}Dungeon/Art/{args.theme}/{args.tile}"
BASE = f"/Game/Dungeon/{args.theme}/{args.tile}"
TEX_DIR, MAT_DIR = f"{BASE}/Textures", f"{BASE}/Materials"
SET = f"T_{args.theme}_{args.tile}_{args.variant}_{args.index}"
MASTER = f"M_{args.theme}_{args.tile}"
INSTANCE = f"MI_{args.theme}_{args.tile}_{args.variant}"
PARTS = [""] if args.kind == "floor" else ["Face", "Top"]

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
    "H": (False, GRAY, "HeightMap", LINEAR_GRAY),
}


def make_writable(folder):
    if not os.path.isdir(folder):
        return
    for name in os.listdir(folder):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            os.chmod(path, os.stat(path).st_mode | stat.S_IWRITE)


content_tile = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()),
                            "Dungeon", args.theme, args.tile)
make_writable(os.path.join(content_tile, "Textures"))
make_writable(os.path.join(content_tile, "Materials"))


def file_name(part, suffix):
    return f"{SET}_{part}_{suffix}" if part else f"{SET}_{suffix}"


# --- import ---------------------------------------------------------------------------------
tasks = []
for part in PARTS:
    for suffix in MAPS:
        task = unreal.AssetImportTask()
        task.filename = f"{SRC}/{file_name(part, suffix)}.png"
        task.destination_path = TEX_DIR
        task.automated = True
        task.replace_existing = True
        tasks.append(task)
asset_tools.import_asset_tasks(tasks)

textures = {}  # (part, suffix) -> texture
for part in PARTS:
    for suffix, (srgb, compression, _, _) in MAPS.items():
        tex = eal.load_asset(f"{TEX_DIR}/{file_name(part, suffix)}")
        if tex is None:
            raise RuntimeError(f"import failed: {SRC}/{file_name(part, suffix)}.png")
        tex.set_editor_property("srgb", srgb)
        tex.set_editor_property("compression_settings", compression)
        # World-aligned UVs fool the streamer's mesh-UV estimate and tiles spawn at runtime,
        # so streamed mips stay blurry on first play. Tile textures are always on screen anyway.
        tex.set_editor_property("never_stream", True)
        eal.save_loaded_asset(tex)
        textures[(part, suffix)] = tex


# --- material helpers -----------------------------------------------------------------------
def scalar(mat, param, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", param)
    node.set_editor_property("default_value", value)
    return node


def vector(mat, param, rgb, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", param)
    node.set_editor_property("default_value", unreal.LinearColor(*rgb, 1))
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


def sampler(mat, part, suffix, uv, uv_out, x, y):
    _, _, param, sampler_type = MAPS[suffix]
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", part + param)
    node.set_editor_property("texture", textures[(part, suffix)])
    node.set_editor_property("sampler_type", sampler_type)
    lib.connect_material_expressions(uv, uv_out, node, "UVs")
    return node


def finish(mat, base_color, normal_ws, roughness, ao):
    # "Color" tint keeps mapping.json's optional colour override working (white = no tint).
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, -700)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    tint = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, -500)
    lib.connect_material_expressions(base_color[0], base_color[1], tint, "A")
    lib.connect_material_expressions(color, "", tint, "B")
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 300)
    lib.connect_material_expressions(roughness[0], roughness[1], rough, "A")
    lib.connect_material_expressions(scalar(mat, "RoughnessScale", 1.0, -500, 450), "", rough, "B")

    lib.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(normal_ws, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(ao[0], ao[1], unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    mat.set_editor_property("tangent_space_normal", False)
    # DungeonLevelActor renders tiles as instanced static meshes; without this the game
    # silently falls back to the grey checker default material.
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    try:
        mat.set_editor_property("used_with_nanite", True)
    except Exception:
        pass
    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)


FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


# --- floor master: world XY UVs + parallax occlusion ----------------------------------------
def build_floor_master():
    mat = asset_tools.create_asset(MASTER, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    world = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, 0)
    uv = custom(mat, "WorldXY_UV", "return P.xy / Size;",
                [("P", world, ""), ("Size", scalar(mat, "TextureWorldSize", 600.0, -1900, 150), "")],
                FLOAT2, -1650, 50)

    height = lib.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -1650, 400)
    height.set_editor_property("parameter_name", "HeightMap")
    height.set_editor_property("texture", textures[("", "H")])
    height.set_editor_property("sampler_type", LINEAR_GRAY)
    channel = lib.create_material_expression(mat, unreal.MaterialExpressionConstant4Vector, -1650, 600)
    channel.set_editor_property("constant", unreal.LinearColor(1, 0, 0, 0))
    pom = lib.create_material_expression(mat, unreal.MaterialExpressionMaterialFunctionCall, -1300, 400)
    pom.set_editor_property("material_function", unreal.load_asset(
        "/Engine/Functions/Engine_MaterialFunctions01/Texturing/ParallaxOcclusionMapping"))
    for src, pin in [
        (height, "Heightmap Texture"),
        (scalar(mat, "HeightRatio", 0.055, -1650, 700), "Height Ratio"),
        (scalar(mat, "MinSteps", 8.0, -1650, 800), "Min Steps"),
        (scalar(mat, "MaxSteps", 32.0, -1650, 900), "Max Steps"),
        (uv, "UVs"),
        (channel, "Heightmap Channel"),
    ]:
        if not lib.connect_material_expressions(src, "", pom, pin):
            raise RuntimeError(f"POM pin not connected: {pin}")

    s = {sfx: sampler(mat, "", sfx, pom, "Parallax UVs", -900, -300 + 300 * i)
         for i, sfx in enumerate(("D", "N", "R", "AO"))}
    # Texture u = +X, image-up = -Y, out of surface = +Z.
    normal_ws = custom(mat, "FloorNormalWS", "return normalize(float3(T.x, -T.y, T.z));",
                       [("T", s["N"], "RGB")], FLOAT3, -500, 0)

    macro_var = custom(mat, "FloorMacroVar", "\n".join([
        "float2 q = P.xy / Scale;",
        "float2 i = floor(q), f = frac(q);",
        "float2 u = f * f * (3.0 - 2.0 * f);",
        "#define H(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)",
        "float n1 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "q = q * 2.3 + float2(5.1, -2.7);",
        "i = floor(q); f = frac(q); u = f * f * (3.0 - 2.0 * f);",
        "float n2 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "#undef H",
        "return n1 * 0.65 + n2 * 0.35;",
    ]), [("P", world, ""), ("Scale", scalar(mat, "MacroScale", 1100.0, -900, 800), "")], FLOAT1, -650, 750)

    wet_mask = custom(mat, "FloorWetMask", "\n".join([
        "float2 q = P.xy / 1350.0 + float2(13.7, -7.2);",
        "float2 i = floor(q), f = frac(q);",
        "float2 u = f * f * (3.0 - 2.0 * f);",
        "#define H(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)",
        "float n1 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "q = q * 2.5 + float2(-4.3, 8.9);",
        "i = floor(q); f = frac(q); u = f * f * (3.0 - 2.0 * f);",
        "float n2 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "#undef H",
        "float patch = n1 * 0.65 + n2 * 0.35;",
        "float crevice = saturate((1.0 - AO) * 1.4);",
        "return smoothstep(1.0 - Amount, 1.0 - Amount * 0.25, patch + crevice * 0.28);",
    ]), [("P", world, ""), ("AO", s["AO"], "R"),
         ("Amount", scalar(mat, "WetnessAmount", 0.45, -900, 950), "")], FLOAT1, -650, 950)

    color_mod = custom(mat, "FloorColorMod",
                       "return C * lerp(1.0 - MacroStrength, 1.0 + MacroStrength * 0.75, Macro) * lerp(1.0, 0.74, Wet);",
                       [("C", s["D"], "RGB"), ("Macro", macro_var, ""),
                        ("MacroStrength", scalar(mat, "MacroStrength", 0.15, -650, -550), ""),
                        ("Wet", wet_mask, "")], FLOAT3, -450, -350)

    rough_mod = custom(mat, "FloorRoughMod", "return lerp(R, WetRough, Wet);",
                       [("R", s["R"], "R"), ("Wet", wet_mask, ""),
                        ("WetRough", scalar(mat, "WetnessRoughness", 0.18, -650, 500), "")], FLOAT1, -450, 350)

    pit_hole_mask(mat, world)
    finish(mat, (color_mod, ""), normal_ws, (rough_mod, ""), (s["AO"], "R"))
    return mat


def pit_collection():
    """/Game/Dungeon/MPC_Dungeon: PitHole = (x, y, half x, half y) in world uu, set by AGrimVaultPit; 0 size = no hole."""
    path = "/Game/Dungeon/MPC_Dungeon"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    mpc = asset_tools.create_asset("MPC_Dungeon", "/Game/Dungeon", unreal.MaterialParameterCollection,
                                   unreal.MaterialParameterCollectionFactoryNew())
    param = unreal.CollectionVectorParameter()
    param.set_editor_property("parameter_name", "PitHole")
    param.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    mpc.set_editor_property("vector_parameters", [param])
    eal.save_loaded_asset(mpc)
    return mpc


PIT_HOLE_CODE = "return (H.z <= 0 || any(abs(P.xy - H.xy) > H.zw)) ? 1.0 : 0.0;"


def pit_hole_mask(mat, world):
    """Masked floor with a rectangular hole over the stairs-down shaft, which reaches past its own cell."""
    hole = lib.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, -500, 1100)
    hole.set_editor_property("collection", pit_collection())
    hole.set_editor_property("parameter_name", "PitHole")
    mask = custom(mat, "PitHoleMask", PIT_HOLE_CODE,
                  [("P", world, ""), ("H", hole, "")], FLOAT1, -250, 1100)
    lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)


# --- wall master: face texture on the sides, top texture on the caps -------------------------
def build_wall_master():
    mat = asset_tools.create_asset(MASTER, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    world = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, 0)
    vnormal = lib.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1900, 200)
    side_uv = custom(mat, "WallSideUV",
                     "float2 uv = abs(N.x) > 0.5 ? float2(P.y, -P.z) : float2(P.x, -P.z);\nreturn uv / Size;",
                     [("P", world, ""), ("N", vnormal, ""),
                      ("Size", scalar(mat, "FaceWorldSize", 400.0, -1900, 350), "")],
                     FLOAT2, -1500, -200)
    top_uv = custom(mat, "WallTopUV", "return P.xy / Size;",
                    [("P", world, ""), ("Size", scalar(mat, "TopWorldSize", 300.0, -1900, 500), "")],
                    FLOAT2, -1500, 500)
    is_top = custom(mat, "IsTop", "return abs(N.z) > 0.5 ? 1.0 : 0.0;",
                    [("N", vnormal, "")], FLOAT1, -1500, 150)

    face = {sfx: sampler(mat, "Face", sfx, side_uv, "", -1150, -900 + 250 * i)
            for i, sfx in enumerate(("D", "N", "R", "AO"))}
    top = {sfx: sampler(mat, "Top", sfx, top_uv, "", -1150, 200 + 250 * i)
           for i, sfx in enumerate(("D", "N", "R", "AO"))}

    def pick(sfx, out, y):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -750, y)
        lib.connect_material_expressions(face[sfx], out, node, "A")
        lib.connect_material_expressions(top[sfx], out, node, "B")
        lib.connect_material_expressions(is_top, "", node, "Alpha")
        return node

    # Side textures: u = +Y (x-facing) or +X (y-facing), image-up = +Z, out = face normal.
    # Top texture: u = +X, image-up = -Y, out = +Z.
    normal_ws = custom(mat, "WallNormalWS", "\n".join([
        "float3 n;",
        "if (abs(N.z) > 0.5) n = float3(TopN.x, -TopN.y, TopN.z);",
        "else if (abs(N.x) > 0.5) n = float3(sign(N.x) * FaceN.z, FaceN.x, FaceN.y);",
        "else n = float3(FaceN.x, sign(N.y) * FaceN.z, FaceN.y);",
        "return normalize(n);",
    ]), [("FaceN", face["N"], "RGB"), ("TopN", top["N"], "RGB"), ("N", vnormal, "")], FLOAT3, -750, 0)
    # Contrast against the warm floor (art_cathedral.md): faces mid and cool, caps dark and cold
    # so impassable mass recedes and the walkable floor reads from the high camera.
    tint = lib.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -750, -800)
    lib.connect_material_expressions(vector(mat, "FaceTint", (0.72, 0.76, 0.86), -1000, -1000), "", tint, "A")
    lib.connect_material_expressions(vector(mat, "TopTint", (0.11, 0.12, 0.16), -1000, -1150), "", tint, "B")
    lib.connect_material_expressions(is_top, "", tint, "Alpha")

    wall_shade = custom(mat, "WallSideShade", "\n".join([
        "if (IsTop > 0.5) return 1.0;",
        "float2 q = float2(P.x + P.y * 1.31, P.z * 0.7) / 750.0;",
        "float2 i = floor(q), f = frac(q);",
        "float2 u = f * f * (3.0 - 2.0 * f);",
        "#define H(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)",
        "float n1 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "q = q * 2.4 + float2(7.3, -3.1);",
        "i = floor(q); f = frac(q); u = f * f * (3.0 - 2.0 * f);",
        "float n2 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "#undef H",
        "float macro = n1 * 0.65 + n2 * 0.35;",
        "float grimeH = 115.0 + (macro - 0.5) * 65.0;",
        "float bottomGrime = lerp(0.50, 1.0, smoothstep(0.0, grimeH, P.z));",
        "float topFade = lerp(1.0, 0.30, smoothstep(WallHeight - 95.0, WallHeight, P.z));",
        "float macroShade = lerp(0.84, 1.12, macro);",
        "return bottomGrime * topFade * macroShade;",
    ]), [("P", world, ""), ("WallHeight", scalar(mat, "WallHeight", 500.0, -1000, -700), ""),
         ("IsTop", is_top, "")], FLOAT1, -750, -600)

    wall_rough = custom(mat, "WallRoughMod", "\n".join([
        "if (IsTop > 0.5) return R;",
        "float damp = lerp(0.80, 1.0, smoothstep(0.0, 95.0, P.z));",
        "return R * damp;",
    ]), [("R", pick("R", "R", 300), ""), ("P", world, ""), ("IsTop", is_top, "")], FLOAT1, -500, 300)

    base = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -550, -600)
    lib.connect_material_expressions(pick("D", "RGB", -500), "", base, "A")
    lib.connect_material_expressions(tint, "", base, "B")
    shaded = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, -600)
    lib.connect_material_expressions(base, "", shaded, "A")
    lib.connect_material_expressions(wall_shade, "", shaded, "B")
    finish(mat, (shaded, ""), normal_ws, (wall_rough, ""), (pick("AO", "R", 500), ""))
    return mat


# --- master + instance ----------------------------------------------------------------------
master_path = f"{MAT_DIR}/{MASTER}"
if args.rebuild and eal.does_asset_exist(master_path):
    eal.delete_asset(master_path)
if eal.does_asset_exist(master_path):
    master = eal.load_asset(master_path)
else:
    master = build_floor_master() if args.kind == "floor" else build_wall_master()

instance_path = f"{MAT_DIR}/{INSTANCE}"
if eal.does_asset_exist(instance_path):
    mi = eal.load_asset(instance_path)
else:
    mi = asset_tools.create_asset(INSTANCE, MAT_DIR, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
lib.set_material_instance_parent(mi, master)
for (part, suffix), tex in textures.items():
    if args.kind == "wall" and suffix == "H":
        continue  # walls have no parallax; the height map only feeds make_pbr's normal/AO
    lib.set_material_instance_texture_parameter_value(mi, part + MAPS[suffix][2], tex)
for param, value in [("Color", args.tint), ("FaceTint", args.face_tint), ("TopTint", args.top_tint)]:
    if value:
        rgb = [float(c) for c in value.split(",")]
        lib.set_material_instance_vector_parameter_value(mi, param, unreal.LinearColor(*rgb, 1))
if args.kind == "floor" and args.height_ratio is not None:
    lib.set_material_instance_scalar_parameter_value(mi, "HeightRatio", args.height_ratio)
eal.save_loaded_asset(mi)

unreal.log_warning(f"TILE_BUILD_OK {instance_path}.{INSTANCE}")
