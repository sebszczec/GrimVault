"""Import a prop model (e.g. Torch, StairsUp) into Unreal and build its material.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_tile.py.
args: --theme Cathedral --prop Torch [--rebuild]

Sources come from GrimVault/Dungeon/Art/<Theme>/<Prop>/, made from a Meshy GLB with Blender:
  SM_<Theme>_<Prop>.fbx  (LOD group SM_..._LOD0..N, optional UCX_ collision, metres)
  T_<Theme>_<Prop>_{D,N,MR}.png  (MR is glTF metallic-roughness: G = roughness, B = metallic)
- Always (re)imports them into /Game/Dungeon/<Theme>/<Prop>, as Nanite: switching LODs changes a prop's outline,
  and its torch shadows (virtual shadow maps) jump as the camera moves away. The FBX LODs are only the fallback.
- Creates the master M_<Theme>_<Prop> only if missing (or with --rebuild, which resets it).
- Points MI_<Theme>_<Prop> at the textures and assigns it to the mesh. Existing instance tuning is kept.
- The master's emissive glows where the base colour is saturated red (EmissiveStrength, 0 by default;
  --emissive sets it on the instance). Masters made before that need --rebuild to get it.
--collision capsule fits an upright capsule to the mesh bounds; --collision box covers the bounds from their
bottom to at least 100 uu above the floor (for a pit); without it the mesh has no collision.
--slot-material Slot=/Game/... fills another material slot of the FBX (StairsDown's "Shaft" takes the wall instance).
EditorStaticMeshLibrary's collision calls do nothing in the commandlet, so the shape is written as
text through unreal.GrimVaultEditorTools (the GrimVault module must be built).
"""
import argparse
import os
import stat
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--theme", required=True)
parser.add_argument("--prop", required=True)
parser.add_argument("--rebuild", action="store_true")
parser.add_argument("--collision", choices=["none", "capsule", "box"], default="none",
                    help="simple collision fitted to the mesh bounds (UCX_ meshes do not survive a LOD-group FBX)")
parser.add_argument("--emissive", type=float,
                    help="set the instance's EmissiveStrength: the red parts of the base colour glow (0 = off, the default)")
parser.add_argument("--slot-material", action="append", default=[], metavar="SLOT=PATH",
                    help="material for another slot of the FBX, e.g. Shaft=/Game/.../MI_Cathedral_Wall_Plain")
parser.add_argument("--collision-radius", type=float,
                    help="capsule radius in uu instead of the fitted one, e.g. to keep a neighbouring cell free")
parser.add_argument("--tint", help="overall Color tint as R,G,B")
parser.add_argument("--roughness-scale", type=float, help="set RoughnessScale on the instance")
parser.add_argument("--normal-strength", type=float, help="set NormalStrength on the instance")
parser.add_argument("--ground-grime-height", type=float, help="set GroundGrimeHeight on the instance")
parser.add_argument("--macro-strength", type=float, help="set MacroStrength on the instance")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = f"{PROJECT}Dungeon/Art/{args.theme}/{args.prop}"
BASE = f"/Game/Dungeon/{args.theme}/{args.prop}"
NAME = f"{args.theme}_{args.prop}"
MASTER = f"M_{NAME}"


def make_writable(folder):
    if not os.path.isdir(folder):
        return
    for name in os.listdir(folder):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            os.chmod(path, os.stat(path).st_mode | stat.S_IWRITE)


make_writable(os.path.join(
    unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()),
    "Dungeon", args.theme, args.prop,
))

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

# suffix -> (srgb, compression, parameter, sampler type)
MAPS = {
    "D": (True, unreal.TextureCompressionSettings.TC_DEFAULT, "BaseColorMap", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
    "N": (False, unreal.TextureCompressionSettings.TC_NORMALMAP, "NormalMap", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
    "MR": (False, unreal.TextureCompressionSettings.TC_MASKS, "MetalRoughMap", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS),
}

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
    if suffix == "N":
        tex.set_editor_property("flip_green_channel", True)  # glTF normals are OpenGL (+Y)
    # Props spawn at runtime, so streamed mips would start blurry.
    tex.set_editor_property("never_stream", True)
    eal.save_loaded_asset(tex)
    textures[suffix] = tex

# --- mesh -----------------------------------------------------------------------------------
ui = unreal.FbxImportUI()
ui.set_editor_property("import_mesh", True)
ui.set_editor_property("import_as_skeletal", False)
ui.set_editor_property("import_materials", False)
ui.set_editor_property("import_textures", False)
ui.set_editor_property("import_animations", False)
ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
smd = ui.get_editor_property("static_mesh_import_data")
smd.set_editor_property("import_mesh_lo_ds", True)
smd.set_editor_property("combine_meshes", True)
smd.set_editor_property("auto_generate_collision", False)
smd.set_editor_property("generate_lightmap_u_vs", False)  # the FBX carries its own in channel 1
smd.set_editor_property("convert_scene_unit", True)
smd.set_editor_property("build_nanite", True)

task = unreal.AssetImportTask()
task.filename = f"{SRC}/SM_{NAME}.fbx"
task.destination_path = BASE
task.destination_name = f"SM_{NAME}"
task.automated = True
task.replace_existing = True
task.save = True
task.options = ui
asset_tools.import_asset_tasks([task])
mesh = eal.load_asset(f"{BASE}/SM_{NAME}")
if mesh is None:
    raise RuntimeError(f"import failed: {task.filename}")


# --- material -------------------------------------------------------------------------------
def scalar(mat, param, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", param)
    node.set_editor_property("default_value", value)
    return node


def multiply(mat, a, a_out, b, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    lib.connect_material_expressions(a, a_out, node, "A")
    lib.connect_material_expressions(b, "", node, "B")
    return node


FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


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


def build_master():
    mat = asset_tools.create_asset(MASTER, BASE, unreal.Material, unreal.MaterialFactoryNew())
    samplers = {}
    for i, (suffix, (_, _, param, sampler_type)) in enumerate(MAPS.items()):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -300 + 300 * i)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("texture", textures[suffix])
        node.set_editor_property("sampler_type", sampler_type)
        samplers[suffix] = node

    world = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, 650)
    grime_height = scalar(mat, "GroundGrimeHeight", 0.0, -900, 750)

    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -450)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    tinted = multiply(mat, samplers["D"], "RGB", color, -420, -350)

    prop_shade = custom(mat, "PropShade", "\n".join([
        "float2 q = float2(P.x + P.y * 1.31, P.z * 0.7) / MacroScale;",
        "float2 i = floor(q), f = frac(q);",
        "float2 u = f * f * (3.0 - 2.0 * f);",
        "#define H(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)",
        "float n1 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "q = q * 2.4 + float2(7.3, -3.1);",
        "i = floor(q); f = frac(q); u = f * f * (3.0 - 2.0 * f);",
        "float n2 = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "#undef H",
        "float macro = n1 * 0.65 + n2 * 0.35;",
        "float grime = (GrimeHeight > 0.001) ? lerp(GrimeMin, 1.0, smoothstep(0.0, max(1.0, GrimeHeight + (macro - 0.5) * 35.0), P.z)) : 1.0;",
        "float macroShade = lerp(1.0 - MacroStrength, 1.0 + MacroStrength * 0.75, macro);",
        "return grime * macroShade;",
    ]), [
        ("P", world, ""),
        ("GrimeHeight", grime_height, ""),
        ("GrimeMin", scalar(mat, "GroundGrimeMin", 0.52, -900, 850), ""),
        ("MacroScale", scalar(mat, "MacroScale", 500.0, -900, 950), ""),
        ("MacroStrength", scalar(mat, "MacroStrength", 0.0, -900, 1050), ""),
    ], FLOAT1, -500, 750)
    shaded = multiply(mat, tinted, "", prop_shade, -220, -350)
    lib.connect_material_property(shaded, "", unreal.MaterialProperty.MP_BASE_COLOR)

    prop_normal = custom(
        mat,
        "PropNormal",
        "return normalize(float3(N.x * Strength, N.y * Strength, max(N.z, 0.001)));",
        [("N", samplers["N"], "RGB"), ("Strength", scalar(mat, "NormalStrength", 1.0, -600, 50), "")],
        FLOAT3,
        -350,
        0,
    )
    lib.connect_material_property(prop_normal, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(multiply(mat, samplers["MR"], "B", scalar(mat, "MetallicScale", 1.0, -600, 250), -350, 250), "",
                                  unreal.MaterialProperty.MP_METALLIC)

    prop_rough = custom(
        mat,
        "PropRough",
        "\n".join([
            "float damp = (GrimeHeight > 0.001) ? lerp(DampScale, 1.0, smoothstep(0.0, GrimeHeight, P.z)) : 1.0;",
            "return saturate(R * Scale * damp);",
        ]),
        [
            ("R", samplers["MR"], "G"),
            ("Scale", scalar(mat, "RoughnessScale", 1.0, -600, 400), ""),
            ("P", world, ""),
            ("GrimeHeight", grime_height, ""),
            ("DampScale", scalar(mat, "GroundDampRoughScale", 0.78, -600, 500), ""),
        ],
        FLOAT1,
        -350,
        400,
    )
    lib.connect_material_property(prop_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Meshy has no emissive map: red, saturated texels (ember cracks, sigils, a glowing pit) glow instead.
    glow = custom(
        mat,
        "RedGlow",
        "float m = saturate((C.r - max(C.g, C.b)) * Sharpness - 0.1);\nreturn C * m * Strength;",
        [
            ("C", samplers["D"], "RGB"),
            ("Strength", scalar(mat, "EmissiveStrength", 0.0, -600, -650), ""),
            ("Sharpness", scalar(mat, "EmissiveSharpness", 4.0, -600, -550), ""),
        ],
        FLOAT3,
        -350,
        -650,
    )
    lib.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    try:
        mat.set_editor_property("used_with_nanite", True)
    except Exception:
        pass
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
if args.tint:
    rgb = [float(c) for c in args.tint.split(",")]
    lib.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1))
for param, val in [
    ("EmissiveStrength", args.emissive),
    ("RoughnessScale", args.roughness_scale),
    ("NormalStrength", args.normal_strength),
    ("GroundGrimeHeight", args.ground_grime_height),
    ("MacroStrength", args.macro_strength),
]:
    if val is not None:
        lib.set_material_instance_scalar_parameter_value(mi, param, val)
eal.save_loaded_asset(mi)

mesh.set_material(0, mi)
for entry in args.slot_material:
    slot_name, path = entry.split("=", 1)
    index = mesh.get_material_index(slot_name)
    if index < 0:
        raise RuntimeError(f"no material slot {slot_name} in SM_{NAME}")
    mesh.set_material(index, eal.load_asset(path))
box = mesh.get_bounding_box()
tools = unreal.GrimVaultEditorTools
body = mesh.get_editor_property("body_setup")
# Struct import text only sets the fields it names, so every shape array is written (empty ones too),
# or a shape from an earlier build survives.
elems = {k: "()" for k in ("SphereElems", "BoxElems", "SphylElems", "ConvexElems", "TaperedCapsuleElems", "LevelSetElems")}
if args.collision == "capsule":
    centre = (box.min + box.max) * 0.5
    size = box.max - box.min
    radius = args.collision_radius or max(size.x, size.y) * 0.5
    length = max(size.z - 2 * radius, 0.0)  # cylinder part between the hemispheres
    elems["SphylElems"] = (f"((Center=(X={centre.x:.2f},Y={centre.y:.2f},Z={centre.z:.2f}),"
                           f"Radius={radius:.2f},Length={length:.2f}))")
elif args.collision == "box":
    top = max(box.max.z, 100.0)
    centre = (box.min + box.max) * 0.5
    size = box.max - box.min
    elems["BoxElems"] = (f"((Center=(X={centre.x:.2f},Y={centre.y:.2f},Z={(box.min.z + top) / 2:.2f}),"
                         f"X={size.x:.2f},Y={size.y:.2f},Z={top - box.min.z:.2f}))")
agg = "(" + ",".join(f"{k}={v}" for k, v in elems.items()) + ")"
if not tools.set_property_text(body, "AggGeom", agg):
    raise RuntimeError("could not set the collision")
tools.notify_changed(body)
# A re-import into an existing asset keeps its old Nanite setting, so it is set here too.
nanite = mesh.get_editor_property("nanite_settings")
nanite.set_editor_property("enabled", True)
mesh.set_editor_property("nanite_settings", nanite)
tools.notify_changed(mesh)
eal.save_loaded_asset(mesh)
if not mesh.get_editor_property("nanite_settings").get_editor_property("enabled"):
    raise RuntimeError(f"Nanite is not enabled on SM_{NAME}")
tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
unreal.log_warning(f"PROP_BUILD_OK {BASE}/SM_{NAME} nanite=True lod_tris={tris} collision={tools.get_property_text(body, 'AggGeom')[:160]} min={box.min} max={box.max}")
