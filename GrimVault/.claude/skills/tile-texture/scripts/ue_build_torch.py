"""Import the torch model into Unreal and build its material.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_tile.py.
args: --theme Cathedral [--rebuild]

Sources come from GrimVault/Dungeon/Art/<Theme>/Torch/:
  SM_<Theme>_Torch.fbx  (LOD group, pivot at the flame base, +X away from the wall)
  T_<Theme>_Torch_{D,N,MR}.png  (MR is glTF metallic-roughness: G = roughness, B = metallic)
- Always (re)imports them into /Game/Dungeon/<Theme>/Torch.
- Creates the master M_<Theme>_Torch only if missing (or with --rebuild, which resets it).
- Points MI_<Theme>_Torch at the textures and assigns it to the mesh. Existing instance tuning is kept.
AGrimVaultTorch loads the mesh into its Bracket component, which hangs from the flame anchor.
"""
import argparse
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--theme", required=True)
parser.add_argument("--rebuild", action="store_true")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = f"{PROJECT}Dungeon/Art/{args.theme}/Torch"
BASE = f"/Game/Dungeon/{args.theme}/Torch"
NAME = f"{args.theme}_Torch"
MASTER = f"M_{NAME}"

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
    # Torches spawn at runtime, so streamed mips would start blurry.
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


def build_master():
    mat = asset_tools.create_asset(MASTER, BASE, unreal.Material, unreal.MaterialFactoryNew())
    samplers = {}
    for i, (suffix, (_, _, param, sampler_type)) in enumerate(MAPS.items()):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -300 + 300 * i)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("texture", textures[suffix])
        node.set_editor_property("sampler_type", sampler_type)
        samplers[suffix] = node

    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -450)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    lib.connect_material_property(multiply(mat, samplers["D"], "RGB", color, -350, -350), "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(samplers["N"], "RGB", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(multiply(mat, samplers["MR"], "B", scalar(mat, "MetallicScale", 1.0, -600, 250), -350, 250), "",
                                  unreal.MaterialProperty.MP_METALLIC)
    lib.connect_material_property(multiply(mat, samplers["MR"], "G", scalar(mat, "RoughnessScale", 1.0, -600, 400), -350, 400), "",
                                  unreal.MaterialProperty.MP_ROUGHNESS)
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
eal.save_loaded_asset(mi)

mesh.set_material(0, mi)
eal.save_loaded_asset(mesh)

box = mesh.get_bounding_box()
tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
unreal.log_warning(f"TORCH_BUILD_OK {BASE}/SM_{NAME} lod_tris={tris} min={box.min} max={box.max}")
