"""Import a decal sheet (e.g. blood symbols on walls) into Unreal and build its decal material.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_tile.py.
args: --theme Cathedral --name WallSymbols [--src "Dungeon/Art/Cathedral/Wall symbols"] [--frames 3] [--rebuild]

Sources are T_<Theme>_<Name>_{D,N,H}.png made by make_decal.py (D is RGBA: alpha = paint coverage).
- Always (re)imports them into /Game/Dungeon/<Theme>/<Name>.
- Creates the master M_<Theme>_<Name> only if missing (or with --rebuild, which resets it).
- Points MI_<Theme>_<Name> at the textures. Existing instance tuning is kept.
The master is a deferred decal. The sheet is a grid of frames: the decal shows frame `Frame`
(0 = top left, row by row), mirrored left-right when `Mirror` is 1. The dungeon loader sets both
(and `Opacity`) on a dynamic instance per decal; see "decals" in DungeonLevelActor.h.
"""
import argparse
import os
import stat
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--theme", required=True)
parser.add_argument("--name", required=True)
parser.add_argument("--src", help="source folder relative to the project (default Dungeon/Art/<Theme>/<Name>)")
parser.add_argument("--frames", type=int, default=3, help="frames per row and column of the sheet")
parser.add_argument("--rebuild", action="store_true")
parser.add_argument("--tint", help="instance Color as R,G,B (omitted = keep the current value)")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = f"{PROJECT}{args.src or f'Dungeon/Art/{args.theme}/{args.name}'}"
BASE = f"/Game/Dungeon/{args.theme}/{args.name}"
NAME = f"{args.theme}_{args.name}"
MASTER = f"M_{NAME}"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

# suffix -> (srgb, compression, parameter, sampler type)
MAPS = {
    "D": (True, unreal.TextureCompressionSettings.TC_DEFAULT, "BaseColorMap", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
    "N": (False, unreal.TextureCompressionSettings.TC_NORMALMAP, "NormalMap", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
    "H": (False, unreal.TextureCompressionSettings.TC_GRAYSCALE, "HeightMap", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE),
}

# .uasset files are LFS "lockable", so git checks them out read-only; that only blocks saving.
folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), "Dungeon", args.theme, args.name)
for file in os.listdir(folder) if os.path.isdir(folder) else []:
    os.chmod(os.path.join(folder, file), os.stat(os.path.join(folder, file)).st_mode | stat.S_IWRITE)

# --- textures -------------------------------------------------------------------------------
tasks = []
for suffix in MAPS:
    task = unreal.AssetImportTask()
    task.filename = f"{SRC}/T_{NAME}_{suffix}.png"
    task.destination_path = BASE
    task.automated = True
    task.replace_existing = True
    tasks.append(task)
asset_tools.import_asset_tasks(tasks)

textures = {}
for suffix, (srgb, compression, _, _) in MAPS.items():
    tex = eal.load_asset(f"{BASE}/T_{NAME}_{suffix}")
    if tex is None:
        raise RuntimeError(f"import failed: {SRC}/T_{NAME}_{suffix}.png")
    tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("compression_settings", compression)
    # Frames sit side by side: clamp so the sheet never wraps, and never stream (decals spawn at runtime).
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    # The game camera sees the decal small, on low mips: sharpen them so the strokes keep their shape.
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN4)
    eal.save_loaded_asset(tex)
    textures[suffix] = tex


# --- material -------------------------------------------------------------------------------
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


def multiply(mat, a, a_out, b, b_out, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    lib.connect_material_expressions(a, a_out, node, "A")
    lib.connect_material_expressions(b, b_out, node, "B")
    return node


def build_master():
    mat = asset_tools.create_asset(MASTER, BASE, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    # Decal UVs run 0..1 across the decal box: U along its local Z, V along its local Y.
    texcoord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1400, -100)
    uv = custom(mat, "FrameUV",
                "float2 uv = saturate(UV);\n"
                "if (Mirror > 0.5) uv.x = 1 - uv.x;\n"
                "float f = floor(Frame + 0.5);\n"
                "return (uv + float2(fmod(f, Grid), floor(f / Grid))) / Grid;",
                [("UV", texcoord, ""), ("Frame", scalar(mat, "Frame", 0.0, -1400, 0), ""),
                 ("Mirror", scalar(mat, "Mirror", 0.0, -1400, 100), ""),
                 ("Grid", scalar(mat, "Grid", float(args.frames), -1400, 200), "")],
                FLOAT2, -1150, 0)

    samplers = {}
    for i, (suffix, (_, _, param, sampler_type)) in enumerate(MAPS.items()):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -300 + 300 * i)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("texture", textures[suffix])
        node.set_editor_property("sampler_type", sampler_type)
        lib.connect_material_expressions(uv, "", node, "UVs")
        samplers[suffix] = node

    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -450)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    lib.connect_material_property(multiply(mat, samplers["D"], "RGB", color, "", -350, -350), "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)

    world = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, -550)
    time_node = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -900, 650)

    eroded_alpha = custom(mat, "DecalErosion", "\n".join([
        "float2 q1 = (P.xy + float2(P.z * 0.73, -P.z * 0.41)) / 36.0;",
        "float2 q2 = (P.xy + float2(-P.z * 0.51, P.z * 0.89)) / 110.0;",
        "#define H2(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)",
        "float2 i1 = floor(q1), f1 = frac(q1), u1 = f1 * f1 * (3.0 - 2.0 * f1);",
        "float n1 = lerp(lerp(H2(i1), H2(i1 + float2(1, 0)), u1.x), lerp(H2(i1 + float2(0, 1)), H2(i1 + 1), u1.x), u1.y);",
        "float2 i2 = floor(q2), f2 = frac(q2), u2 = f2 * f2 * (3.0 - 2.0 * f2);",
        "float n2 = lerp(lerp(H2(i2), H2(i2 + float2(1, 0)), u2.x), lerp(H2(i2 + float2(0, 1)), H2(i2 + 1), u2.x), u2.y);",
        "#undef H2",
        "float grunge = n1 * 0.55 + n2 * 0.45;",
        "float chip = grunge * Wear * (1.15 - H * 0.65);",
        "return saturate((Alpha - chip) / max(1.0 - chip * 0.5, 0.2)) * Opacity;",
    ]), [("Alpha", samplers["D"], "A"), ("H", samplers["H"], "R"),
         ("P", world, ""), ("Opacity", scalar(mat, "Opacity", 1.0, -600, -150), ""),
         ("Wear", scalar(mat, "WearAmount", 0.38, -600, -50), "")], FLOAT1, -350, -150)
    lib.connect_material_property(eroded_alpha, "", unreal.MaterialProperty.MP_OPACITY)

    soft_normal = custom(mat, "DecalNormal", "return normalize(lerp(float3(0.0, 0.0, 1.0), N, Strength));",
                         [("N", samplers["N"], "RGB"),
                          ("Strength", scalar(mat, "NormalStrength", 0.55, -600, 100), "")], FLOAT3, -350, 50)
    lib.connect_material_property(soft_normal, "", unreal.MaterialProperty.MP_NORMAL)

    # Thick crust is glossier than thin smears, so torchlight glints on the strokes.
    rough = custom(mat, "CrustRoughness", "return lerp(Thin, Thick, H);",
                   [("H", samplers["H"], "R"), ("Thin", scalar(mat, "RoughnessThin", 0.85, -600, 250), ""),
                    ("Thick", scalar(mat, "RoughnessThick", 0.28, -600, 350), "")],
                   FLOAT1, -350, 250)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    ecolor = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 500)
    ecolor.set_editor_property("parameter_name", "EmissiveColor")
    ecolor.set_editor_property("default_value", unreal.LinearColor(1.0, 0.16, 0.02, 1.0))
    emissive = custom(mat, "SigilEmissive", "\n".join([
        "float pulse = 0.68 + 0.32 * sin(T * 1.6 + Phase) * (0.85 + 0.15 * sin(T * 3.7 + Phase * 2.1));",
        "float core = pow(saturate(H), 1.6) * saturate(Alpha);",
        "return EColor.rgb * (Strength * pulse * core);",
    ]), [("H", samplers["H"], "R"), ("Alpha", eroded_alpha, ""),
         ("T", time_node, ""),
         ("Strength", scalar(mat, "EmissiveStrength", 0.0, -600, 620), ""),
         ("Phase", scalar(mat, "EmissivePhase", 0.0, -600, 720), ""),
         ("EColor", ecolor, "")], FLOAT3, -350, 520)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


master_path = f"{BASE}/{MASTER}"
if args.rebuild and eal.does_asset_exist(master_path):
    eal.delete_asset(master_path)
master = eal.load_asset(master_path) if eal.does_asset_exist(master_path) else build_master()

mi_name = f"MI_{NAME}"
mi_path = f"{BASE}/{mi_name}"
if eal.does_asset_exist(mi_path):
    mi = eal.load_asset(mi_path)
else:
    mi = asset_tools.create_asset(mi_name, BASE, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
lib.set_material_instance_parent(mi, master)
for suffix, (_, _, param, _) in MAPS.items():
    lib.set_material_instance_texture_parameter_value(mi, param, textures[suffix])
lib.set_material_instance_scalar_parameter_value(mi, "Grid", float(args.frames))
if args.tint:
    r, g, b = (float(v) for v in args.tint.split(","))
    lib.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(r, g, b, 1))
eal.save_loaded_asset(mi)
unreal.log_warning(f"DECAL_BUILD_OK {mi_path} frames={args.frames}x{args.frames} domain={master.get_editor_property('material_domain')}")
