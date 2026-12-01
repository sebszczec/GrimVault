"""Import all 27 GrimVault WAV files from GrimVault/Dungeon/Audio/wav/ into /Game/Audio/.

Run headless (editor closed) via:
  UnrealEditor-Cmd.exe GrimVault.uproject -run=pythonscript -script=.../ue_import_audio.py -unattended -nosplash -nop4 -stdout -FullStdOutLogOutput
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

import unreal

PROJECT_DIR = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
WAV_DIR = PROJECT_DIR / "Dungeon" / "Audio" / "wav"


def destination_for(stem: str) -> str:
    if stem.startswith("SFX_Hero_"):
        return "/Game/Audio/Hero"
    if stem.startswith("SFX_Golem_"):
        return "/Game/Audio/Enemies"
    if stem.startswith("SFX_Env_"):
        return "/Game/Audio/Environment"
    if stem.startswith("AMB_"):
        return "/Game/Audio/Ambience"
    if stem.startswith("SFX_UI_"):
        return "/Game/Audio/UI"
    if stem.startswith("MUS_"):
        return "/Game/Audio/Music"
    raise ValueError(f"Unrecognized audio asset prefix for {stem}")


def main() -> None:
    wav_files = sorted(WAV_DIR.glob("*.wav"))
    filters = {Path(arg).stem for arg in sys.argv[1:] if arg.strip()}
    if filters:
        wav_files = [path for path in wav_files if path.stem in filters]
    if not wav_files:
        unreal.log_error(f"AUDIO_IMPORT_ERROR: No matching WAV files found in {WAV_DIR}")
        return

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary

    tasks = []
    expected_assets: list[tuple[str, str]] = []
    for wav_path in wav_files:
        stem = wav_path.stem
        dest_folder = destination_for(stem)
        task = unreal.AssetImportTask()
        task.filename = str(wav_path)
        task.destination_path = dest_folder
        task.destination_name = stem
        task.replace_existing = True
        task.automated = True
        task.save = True
        tasks.append(task)
        expected_assets.append((stem, f"{dest_folder}/{stem}"))

    asset_tools.import_asset_tasks(tasks)

    verified = 0
    for stem, asset_path in expected_assets:
        sound = eal.load_asset(asset_path)
        if not sound or not isinstance(sound, unreal.SoundWave):
            unreal.log_error(f"AUDIO_IMPORT_ERROR: Failed to load SoundWave {asset_path}")
            continue

        if stem.endswith("_Loop"):
            sound.set_editor_property("looping", True)
            eal.save_asset(asset_path, only_if_is_dirty=False)
            reloaded = eal.load_asset(asset_path)
            if not reloaded or not reloaded.get_editor_property("looping"):
                unreal.log_error(f"AUDIO_IMPORT_ERROR: Looping flag not persisted on {asset_path}")
                continue
        else:
            eal.save_asset(asset_path, only_if_is_dirty=True)

        verified += 1

    unreal.log_warning(f"AUDIO_IMPORT_OK count={verified}")


if __name__ == "__main__":
    main()
