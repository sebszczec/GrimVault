"""Import extra Meshy animation FBXs ("without_skin" clips) of the Warlord as AnimSequences on SK_Warlord_Skeleton.

Run with the editor closed (see the build-game skill, "Headless editor scripts"):
  -script="<abs>/ue_import_warlord_clips.py <FbxSuffix>=<AssetName> ..."
e.g. Cautious_Crouch_Walk_Left=A_Warlord_Strafe_Left Cautious_Crouch_Walk_Right_inplace=A_Warlord_Strafe_Right

FbxSuffix is the file name after "..._animated_ue5_mannequin_without_skin_" in Dungeon/Art/Player/<Meshy folder>/.
Prints STRAFE_IMPORT_OK / STRAFE_IMPORT_FAIL per clip. A re-run replaces the asset in place.
"""
import glob
import sys

import unreal

SRC_DIR = "C:/Users/sebsz/source/repos/Grimvault/GrimVault/Dungeon/Art/Player"
DEST = "/Game/Characters/Warlord"

pairs = [a.split("=", 1) for a in sys.argv[1:]]
if not pairs:
    raise RuntimeError("usage: <FbxSuffix>=<AssetName> ...")

skeleton = unreal.load_asset(f"{DEST}/SK_Warlord_Skeleton")
if not skeleton:
    raise RuntimeError("SK_Warlord_Skeleton missing")

tasks = []
for suffix, name in pairs:
    matches = glob.glob(f"{SRC_DIR}/*/*_without_skin_{suffix}.fbx")
    if len(matches) != 1:
        raise RuntimeError(f"expected one FBX for {suffix}, found {matches}")
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property("skeleton", skeleton)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", matches[0].replace("\\", "/"))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for _, name in pairs:
    anim = unreal.load_asset(f"{DEST}/{name}")
    if isinstance(anim, unreal.AnimSequence):
        unreal.log_warning(f"STRAFE_IMPORT_OK {name} len={anim.get_play_length():.3f}")
    else:
        unreal.log_warning(f"STRAFE_IMPORT_FAIL {name}")
