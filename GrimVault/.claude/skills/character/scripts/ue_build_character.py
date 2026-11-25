"""Import the hero (SK_Knight + animations) and the swords into Unreal and wire them up.

Run headless (editor closed) through the pythonscript commandlet; the GrimVault module must be built
(it uses unreal.GrimVaultWeaponData and unreal.GrimVaultEditorTools).

Sources (made with the Blender skill, see this skill's SKILL.md):
  Dungeon/Art/Knight/SK/SK_Knight.fbx              mesh + skeleton + clips Idle, Walk, Run, Attack_*
  Dungeon/Art/Knight/SK/T_Knight_{BaseColor,Normal,MetallicRoughness}.png
  Dungeon/Art/Weapons/Swords/SM_Sword_NN.fbx       pivot on the grip, blade +Z, guard along X
  Dungeon/Art/Weapons/Swords/T_Sword_NN_{BaseColor,Normal,MetallicRoughness}.png
Creates:
  /Game/Characters/Materials/M_Character           master: base colour x Color, glTF MR (G rough, B metal),
                                                   green texels glow (EmissiveStrength, 0 = off)
  /Game/Characters/Knight/SK_Knight (+ _Skeleton), MI_Knight, Textures/, SK_KnightArmature_<Clip>
  /Game/Characters/Weapons/Swords/SM_Sword_NN, MI_Sword_NN; /Game/Characters/Weapons/DA_Sword_NN
The "weapon_r" socket goes on RightHand at the grip that meshy_rig_fist_export.py reports
(--grip, --grip-axis, --hand-dir: Blender world metres, defaults are the current knight's).
"""
import argparse
import os
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--grip", default="-0.4611,-0.1321,1.0112")
parser.add_argument("--grip-axis", default="0.154,-0.8839,0.4417")
parser.add_argument("--hand-dir", default="-0.22,-0.4665,-0.8567")
parser.add_argument("--swords", type=int, default=3)
parser.add_argument("--glow", default="3=4.0", help="sword=EmissiveStrength,... (green runes glow)")
parser.add_argument("--rebuild", action="store_true", help="recreate the master material")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
KNIGHT_SRC = f"{PROJECT}Dungeon/Art/Knight/SK"
SWORD_SRC = f"{PROJECT}Dungeon/Art/Weapons/Swords"
ROOT = "/Game/Characters"
KNIGHT = f"{ROOT}/Knight"
SWORDS = f"{ROOT}/Weapons/Swords"
CLIPS = ["Idle", "Walk", "Run", "Attack_Overhead", "Attack_Slash", "Attack_Judgment"]

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.GrimVaultEditorTools

# .uasset files are LFS "lockable", so git checks them out read-only and saves would fail.
for folder in ("Characters",):
    path = f"{PROJECT}Content/{folder}"
    for base, _, files in os.walk(path):
        for name in files:
            os.chmod(os.path.join(base, name), 0o666)

# role in the file name -> (suffix, srgb, compression, parameter, sampler)
MAPS = {
    "BaseColor": ("D", True, unreal.TextureCompressionSettings.TC_DEFAULT, "BaseColorMap", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
    "Normal": ("N", False, unreal.TextureCompressionSettings.TC_NORMALMAP, "NormalMap", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
    "MetallicRoughness": ("MR", False, unreal.TextureCompressionSettings.TC_MASKS, "MetalRoughMap", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS),
}


def import_textures(src_prefix, name, dest):
    """T_<src>_<Role>.png -> <dest>/T_<name>_<D|N|MR>; returns {role: texture}."""
    tasks = []
    for role, (suffix, *_rest) in MAPS.items():
        task = unreal.AssetImportTask()
        task.filename = f"{src_prefix}_{role}.png"
        task.destination_path = dest
        task.destination_name = f"T_{name}_{suffix}"
        task.automated = True
        task.replace_existing = True
        tasks.append(task)
    asset_tools.import_asset_tasks(tasks)
    result = {}
    for role, (suffix, srgb, compression, _, _) in MAPS.items():
        tex = eal.load_asset(f"{dest}/T_{name}_{suffix}")
        if tex is None:
            raise RuntimeError(f"import failed: {src_prefix}_{role}.png")
        tex.set_editor_property("srgb", srgb)
        tex.set_editor_property("compression_settings", compression)
        if role == "Normal":
            tex.set_editor_property("flip_green_channel", True)  # glTF normals are OpenGL (+Y)
        tex.set_editor_property("never_stream", True)  # the hero spawns at runtime; no blurry first mips
        eal.save_loaded_asset(tex)
        result[role] = tex
    return result


# --- master material --------------------------------------------------------------------------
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


def build_master(textures):
    mat = asset_tools.create_asset("M_Character", f"{ROOT}/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_skeletal_mesh", True)
    samplers = {}
    for i, (role, (_, _, _, param, sampler_type)) in enumerate(MAPS.items()):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -300 + 300 * i)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("texture", textures[role])
        node.set_editor_property("sampler_type", sampler_type)
        samplers[role] = node
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -450)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    lib.connect_material_property(multiply(mat, samplers["BaseColor"], "RGB", color, -350, -350), "",
                                  unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(samplers["Normal"], "RGB", unreal.MaterialProperty.MP_NORMAL)
    mr = samplers["MetallicRoughness"]
    lib.connect_material_property(multiply(mat, mr, "B", scalar(mat, "MetallicScale", 1.0, -600, 250), -350, 250), "",
                                  unreal.MaterialProperty.MP_METALLIC)
    lib.connect_material_property(multiply(mat, mr, "G", scalar(mat, "RoughnessScale", 1.0, -600, 400), -350, 400), "",
                                  unreal.MaterialProperty.MP_ROUGHNESS)
    # Meshy has no emissive map: saturated green texels (cursed runes, a gem) glow instead.
    glow = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -350, -650)
    glow.set_editor_property("description", "GreenGlow")
    glow.set_editor_property("code", "float m = saturate((C.g - max(C.r, C.b)) * Sharpness - 0.1);\nreturn C * m * Strength;")
    glow.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    pins = []
    for name in ("C", "Strength", "Sharpness"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    glow.set_editor_property("inputs", pins)
    lib.connect_material_expressions(samplers["BaseColor"], "RGB", glow, "C")
    lib.connect_material_expressions(scalar(mat, "EmissiveStrength", 0.0, -600, -650), "", glow, "Strength")
    lib.connect_material_expressions(scalar(mat, "EmissiveSharpness", 6.0, -600, -550), "", glow, "Sharpness")
    lib.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def make_instance(name, path, master, textures, emissive=None):
    mi_path = f"{path}/{name}"
    mi = eal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else asset_tools.create_asset(
        name, path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, master)
    for role, (_, _, _, param, _) in MAPS.items():
        lib.set_material_instance_texture_parameter_value(mi, param, textures[role])
    if emissive is not None:
        lib.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", emissive)
    eal.save_loaded_asset(mi)
    return mi


knight_tex = import_textures(f"{KNIGHT_SRC}/T_Knight", "Knight", f"{KNIGHT}/Textures")
master_path = f"{ROOT}/Materials/M_Character"
if args.rebuild and eal.does_asset_exist(master_path):
    eal.delete_asset(master_path)
master = eal.load_asset(master_path) if eal.does_asset_exist(master_path) else build_master(knight_tex)
knight_mi = make_instance("MI_Knight", KNIGHT, master, knight_tex)

# --- knight ---------------------------------------------------------------------------------
ui = unreal.FbxImportUI()
ui.set_editor_property("import_mesh", True)
ui.set_editor_property("import_as_skeletal", True)
ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
ui.set_editor_property("import_materials", False)
ui.set_editor_property("import_textures", False)
ui.set_editor_property("import_animations", True)
ui.set_editor_property("create_physics_asset", False)
skd = ui.get_editor_property("skeletal_mesh_import_data")
skd.set_editor_property("convert_scene_unit", True)
skd.set_editor_property("import_morph_targets", False)
task = unreal.AssetImportTask()
task.filename = f"{KNIGHT_SRC}/SK_Knight.fbx"
task.destination_path = KNIGHT
task.destination_name = "SK_Knight"
task.automated = True
task.replace_existing = True
task.save = True
task.options = ui
asset_tools.import_asset_tasks([task])
mesh = eal.load_asset(f"{KNIGHT}/SK_Knight")
if mesh is None:
    raise RuntimeError(f"import failed: {task.filename}")

# Struct array elements come back as copies, so the slots are rebuilt and assigned as a new list.
materials = []
for slot in mesh.get_editor_property("materials"):
    slot.set_editor_property("material_interface", knight_mi)
    materials.append(slot)
mesh.set_editor_property("materials", materials)

# Interchange names each clip <mesh><armature>_<take> and a reimport overwrites them in place, so they keep
# that name: renaming would leave the next import nothing to overwrite, and the C++ classes reference them.
anims = {clip: eal.load_asset(f"{KNIGHT}/SK_KnightArmature_{clip}") for clip in CLIPS}
missing = [clip for clip, anim in anims.items() if not isinstance(anim, unreal.AnimSequence)]
if missing:
    raise RuntimeError(f"clips missing after import: {missing}")


# --- weapon socket --------------------------------------------------------------------------
def vec(text):
    return [float(v) for v in text.split(",")]


def to_ue(v, scale=1.0):
    """Blender world (right-handed, metres) -> UE mesh space (left-handed, cm): Y is mirrored."""
    return unreal.Vector(v[0] * scale, -v[1] * scale, v[2] * scale)


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


grip, axis, hand = vec(args.grip), vec(args.grip_axis), vec(args.hand_dir)
# The sword's +Z (blade) runs along the curled fingers' axis; its X (guard) across the knuckles.
x_axis = cross(hand, axis)
rotation = unreal.MathLibrary.make_rot_from_xz(to_ue(x_axis), to_ue(axis))
socket_cs = unreal.Transform(to_ue(grip, 100.0), rotation, unreal.Vector(1, 1, 1))
if not tools.set_mesh_socket(mesh, "weapon_r", "RightHand", socket_cs):
    raise RuntimeError("no RightHand bone")
hand_cs = tools.get_bone_component_transform(mesh, "RightHand")
head_cs = tools.get_bone_component_transform(mesh, "Head")
front_cs = tools.get_bone_component_transform(mesh, "headfront")
eal.save_loaded_asset(mesh)

# --- swords ---------------------------------------------------------------------------------
glow = {int(k): float(v) for k, v in (p.split("=") for p in args.glow.split(",") if p)}
attack_anims = [anims[c] for c in CLIPS if c.startswith("Attack_")]
weapon_report = []
for i in range(1, args.swords + 1):
    name = f"Sword_{i:02d}"
    tex = import_textures(f"{SWORD_SRC}/T_{name}", name, f"{SWORDS}/Textures")
    mi = make_instance(f"MI_{name}", SWORDS, master, tex, glow.get(i))

    sui = unreal.FbxImportUI()
    sui.set_editor_property("import_mesh", True)
    sui.set_editor_property("import_as_skeletal", False)
    sui.set_editor_property("import_materials", False)
    sui.set_editor_property("import_textures", False)
    sui.set_editor_property("import_animations", False)
    sui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    smd = sui.get_editor_property("static_mesh_import_data")
    smd.set_editor_property("combine_meshes", True)
    smd.set_editor_property("auto_generate_collision", False)
    smd.set_editor_property("generate_lightmap_u_vs", False)
    smd.set_editor_property("convert_scene_unit", True)
    st = unreal.AssetImportTask()
    st.filename = f"{SWORD_SRC}/SM_{name}.fbx"
    st.destination_path = SWORDS
    st.destination_name = f"SM_{name}"
    st.automated = True
    st.replace_existing = True
    st.save = True
    st.options = sui
    asset_tools.import_asset_tasks([st])
    sm = eal.load_asset(f"{SWORDS}/SM_{name}")
    if sm is None:
        raise RuntimeError(f"import failed: {st.filename}")
    sm.set_material(0, mi)
    eal.save_loaded_asset(sm)

    da_path = f"{ROOT}/Weapons/DA_{name}"
    if eal.does_asset_exist(da_path):
        da = eal.load_asset(da_path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.GrimVaultWeaponData)
        da = asset_tools.create_asset(f"DA_{name}", f"{ROOT}/Weapons", unreal.GrimVaultWeaponData, factory)
    da.set_editor_property("display_name", unreal.Text(name.replace("_", " ")))
    da.set_editor_property("mesh", sm)
    da.set_editor_property("attack_anims", attack_anims)
    eal.save_loaded_asset(da)
    box = sm.get_bounding_box()
    weapon_report.append(f"{name} min={box.min} max={box.max}")

unreal.log_warning(
    f"CHARACTER_BUILD_OK clips={sorted(anims)} socket_cs={socket_cs.translation} "
    f"hand_cs={hand_cs.translation} head={head_cs.translation} headfront={front_cs.translation} "
    f"bounds={mesh.get_bounds().box_extent} weapons={weapon_report}")
