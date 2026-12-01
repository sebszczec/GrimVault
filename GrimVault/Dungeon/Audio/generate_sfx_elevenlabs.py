#!/usr/bin/env python3
"""Generate essential GrimVault sound effects via the ElevenLabs Sound Effects API (v3)."""

from __future__ import annotations

import argparse
import os
import sys
import time
from pathlib import Path

from dotenv import load_dotenv

AUDIO_DIR = Path(__file__).resolve().parent
REPO_ROOT = AUDIO_DIR.parent.parent.parent
RAW_DIR = AUDIO_DIR / "raw_elevenlabs"

# Load ELEVENLABS_API_KEY from repo root .env before importing/constructing ElevenLabs SDK.
load_dotenv(REPO_ROOT / ".env", override=True)

from elevenlabs import ElevenLabs

DEFAULT_MODEL = "eleven_text_to_sound_v3"
DEFAULT_OUTPUT_FORMAT = "mp3_44100_128"

SFX_SPECS = [
    # 1. Hero (9)
    {
        "name": "SFX_Hero_Footstep_Stone",
        "mode": "multi_slice",
        "channels": 1,
        "duration_seconds": 2.8,
        "target_duration": 0.35,
        "slices": 4,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Four slow distinct footsteps of heavy medieval plate armor boots stepping on cold "
            "stone cathedral floor, metallic clank and dull stone thud per step, clear pauses "
            "between steps, dark dungeon foley"
        ),
    },
    {
        "name": "SFX_Hero_SwordSwing",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 0.8,
        "target_duration": 0.55,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Single heavy medieval steel greatsword slashing swiftly through air, sharp metallic "
            "whoosh with a brief crisp electric spark crackle, dark fantasy combat foley"
        ),
    },
    {
        "name": "SFX_Hero_SwordHit",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 0.7,
        "target_duration": 0.45,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Single brutal melee impact of a heavy steel sword cleaving solidly into dense "
            "volcanic rock and heavy armor, sharp metallic bite with deep punchy low-end thud "
            "and brief sparks"
        ),
    },
    {
        "name": "SFX_Hero_ElementalStrike",
        "mode": "one_shot",
        "channels": 2,
        "duration_seconds": 1.3,
        "target_duration": 1.15,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Dark fantasy lightning spell shockwave unleashed from a sword slash, sharp explosive "
            "thunder crack followed by a surging arc of crackling high-voltage electricity "
            "sweeping outward"
        ),
    },
    {
        "name": "SFX_Hero_RollDodge",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 1.0,
        "target_duration": 0.90,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Heavily armored medieval knight performing one quick combat dodge roll on stone "
            "floor, swift cloth whoosh, rattling iron plate armor, leather scrape and firm "
            "landing thud"
        ),
    },
    {
        "name": "SFX_Hero_PerfectDodge",
        "mode": "one_shot",
        "channels": 2,
        "duration_seconds": 0.7,
        "target_duration": 0.60,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Short dark gothic arcane parry flash sound effect, crisp resonant steel ring "
            "combined with a brief low-end time-warp whoosh"
        ),
    },
    {
        "name": "SFX_Hero_Hurt",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 0.7,
        "target_duration": 0.55,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Heavy blunt blow slamming against medieval iron plate armor, metallic dent thud "
            "paired with a short muffled hollow undead warrior grunt"
        ),
    },
    {
        "name": "SFX_Hero_Death",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 1.8,
        "target_duration": 1.70,
        "prompt_influence": 0.55,
        "loop": False,
        "text": (
            "Armored undead knight collapsing backwards onto a stone dungeon floor, heavy "
            "clattering iron plate armor crash followed by a fading hollow spectral exhale"
        ),
    },
    {
        "name": "SFX_Hero_LevelUp",
        "mode": "one_shot",
        "channels": 2,
        "duration_seconds": 2.5,
        "target_duration": 2.40,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Dark gothic RPG level up sound effect, single deep resonant cathedral bronze bell "
            "strike swelling with an ethereal arcane power chime, dramatic dark medieval "
            "atmosphere, no music"
        ),
    },
    # 2. Enemies - Fire Golem & Lava (5)
    {
        "name": "SFX_Golem_Footstep",
        "mode": "multi_slice",
        "channels": 1,
        "duration_seconds": 3.2,
        "target_duration": 0.50,
        "slices": 4,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Four slow heavy stomping footsteps of a massive molten stone golem walking on stone "
            "floor, deep sub-bass earth thud, grinding basalt rock crunch and faint sizzling "
            "embers per step, clear pauses between steps"
        ),
    },
    {
        "name": "SFX_Golem_Roar",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 1.2,
        "target_duration": 1.15,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Gigantic fire golem roaring in fury, deep gravelly volcanic guttural growl rising "
            "into a monstrous fiery scream with bubbling magma resonance in the throat"
        ),
    },
    {
        "name": "SFX_Golem_LavaVomit",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 1.8,
        "target_duration": 1.70,
        "prompt_influence": 0.6,
        "loop": False,
        "text": (
            "Violent pressurized stream of molten lava spewing forth, roaring flamethrower-like "
            "fire rush layered with thick wet bubbling magma splatter and intense hissing steam"
        ),
    },
    {
        "name": "SFX_Golem_LavaPool_Loop",
        "mode": "loop",
        "channels": 1,
        "duration_seconds": 6.0,
        "target_duration": 6.0,
        "prompt_influence": 0.55,
        "loop": True,
        "text": (
            "Molten lava puddle burning steadily on cold wet stone floor, thick bubbling magma "
            "pops, crackling fire embers and continuous hot sizzling hiss, seamless ambient loop"
        ),
    },
    {
        "name": "SFX_Golem_Death",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 2.0,
        "target_duration": 1.90,
        "prompt_influence": 0.55,
        "loop": False,
        "text": (
            "Giant volcanic rock golem shattering and collapsing onto stone, heavy crashing "
            "boulders, crumbling basalt debris, dying guttural rumble and sizzling steam as "
            "molten fire extinguishes"
        ),
    },
    # 3. Environment & UI (8)
    {
        "name": "SFX_Env_Door_Open",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 0.7,
        "target_duration": 0.65,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Heavy medieval double oak dungeon doors swinging open swiftly, gritty rusty iron "
            "hinge creak and resonant wooden motion in a stone doorway"
        ),
    },
    {
        "name": "SFX_Env_Door_Close",
        "mode": "one_shot",
        "channels": 1,
        "duration_seconds": 0.9,
        "target_duration": 0.85,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Heavy medieval oak dungeon doors swinging shut with a low rusty hinge creak ending "
            "in a deep solid wooden thud echoing slightly in a stone hall"
        ),
    },
    {
        "name": "SFX_Env_Torch_Loop",
        "mode": "loop",
        "channels": 1,
        "duration_seconds": 6.0,
        "target_duration": 6.0,
        "prompt_influence": 0.55,
        "loop": True,
        "text": (
            "Medieval wall fire torch burning steadily in a stone dungeon, warm crackling wood "
            "embers and soft fluttering flame gusts, intimate close foley recording, seamless loop"
        ),
    },
    {
        "name": "SFX_Env_Orb_Health",
        "mode": "one_shot",
        "channels": 2,
        "duration_seconds": 0.8,
        "target_duration": 0.75,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Dark fantasy health orb pickup sound effect, warm organic crimson liquid swirl "
            "rising into a deep soothing crystalline healing chime"
        ),
    },
    {
        "name": "SFX_Env_Orb_Mana",
        "mode": "one_shot",
        "channels": 2,
        "duration_seconds": 0.8,
        "target_duration": 0.75,
        "prompt_influence": 0.65,
        "loop": False,
        "text": (
            "Dark fantasy mana orb pickup sound effect, shimmering glass-like arcane crystalline "
            "chime with a brief airy electric sparkle"
        ),
    },
    {
        "name": "AMB_Pit_Loop",
        "mode": "loop",
        "channels": 1,
        "duration_seconds": 8.0,
        "target_duration": 8.0,
        "prompt_influence": 0.55,
        "loop": True,
        "text": (
            "Deep subterranean hellfire pit shaft in a stone cathedral, distant low volcanic "
            "rumble, hollow echoing warm draft rising from the abyss and faint crackling embers, "
            "seamless ambient loop"
        ),
    },
    {
        "name": "SFX_UI_Equip",
        "mode": "one_shot",
        "channels": 2,
        "duration_seconds": 0.5,
        "target_duration": 0.45,
        "prompt_influence": 0.7,
        "loop": False,
        "text": (
            "Medieval RPG UI foley sound effect of equipping iron armor gear, crisp metallic "
            "buckle clink paired with a firm heavy leather strap snap, dry studio recording"
        ),
    },
    {
        "name": "AMB_Dungeon_Loop",
        "mode": "loop",
        "channels": 2,
        "duration_seconds": 10.0,
        "target_duration": 10.0,
        "prompt_influence": 0.55,
        "loop": True,
        "text": (
            "Dark gothic cathedral dungeon room tone ambience, subtle cold subterranean wind "
            "drafts echoing through vast empty stone corridors and faint distant dripping water, "
            "quiet eerie atmosphere, no music, seamless loop"
        ),
    },
]


def existing_raw_file(name: str) -> Path | None:
    if not RAW_DIR.exists():
        return None
    for path in sorted(RAW_DIR.glob(f"{name}.*")):
        if path.is_file() and path.stat().st_size > 0:
            return path
    return None


def ext_for_format(output_format: str) -> str:
    if output_format.startswith("mp3"):
        return ".mp3"
    if output_format.startswith("wav"):
        return ".wav"
    if output_format.startswith("opus"):
        return ".opus"
    return ".pcm"


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate GrimVault SFX via ElevenLabs Sound Effects API.")
    parser.add_argument("--only", nargs="+", help="Generate only the specified SFX names.")
    parser.add_argument("--skip-existing", action="store_true", help="Skip entries already saved in raw_elevenlabs/.")
    parser.add_argument("--model", default=DEFAULT_MODEL, help=f"Model ID (default: {DEFAULT_MODEL}).")
    parser.add_argument("--output-format", default=DEFAULT_OUTPUT_FORMAT, help=f"Output format (default: {DEFAULT_OUTPUT_FORMAT}).")
    parser.add_argument("--delay", type=float, default=0.5, help="Pause in seconds between requests.")
    args = parser.parse_args()

    # Load ELEVENLABS_API_KEY from repo root .env without printing or reading the file contents directly.
    load_dotenv(REPO_ROOT / ".env")
    client = ElevenLabs()

    RAW_DIR.mkdir(parents=True, exist_ok=True)
    specs_by_name = {spec["name"]: spec for spec in SFX_SPECS}

    if args.only:
        unknown = [name for name in args.only if name not in specs_by_name]
        if unknown:
            print(f"ERROR: Unknown SFX name(s): {', '.join(unknown)}", file=sys.stderr)
            return 1
        selected = [specs_by_name[name] for name in args.only]
    else:
        selected = SFX_SPECS

    ext = ext_for_format(args.output_format)
    failures = 0

    for idx, spec in enumerate(selected):
        name = spec["name"]
        existing = existing_raw_file(name)
        if args.skip_existing and existing is not None:
            print(f"[SKIP] {name} already exists ({existing.name})", flush=True)
            continue

        print(
            f"[{idx + 1}/{len(selected)}] Generating {name} "
            f"(dur={spec['duration_seconds']}s, loop={spec['loop']}, model={args.model})...",
            flush=True,
        )
        try:
            audio_stream = client.text_to_sound_effects.convert(
                text=spec["text"],
                model_id=args.model,
                duration_seconds=spec["duration_seconds"],
                prompt_influence=spec["prompt_influence"],
                loop=spec["loop"],
                output_format=args.output_format,
            )
            out_path = RAW_DIR / f"{name}{ext}"
            total_bytes = 0
            with out_path.open("wb") as fh:
                for chunk in audio_stream:
                    if chunk:
                        fh.write(chunk)
                        total_bytes += len(chunk)
            print(f"  Saved {out_path.name} ({total_bytes} bytes)", flush=True)
        except Exception as exc:
            print(f"[FAIL] {name}: {exc}", file=sys.stderr, flush=True)
            failures += 1
            if failures >= 3:
                print("Aborting after 3 failures.", file=sys.stderr, flush=True)
                return 2

        if idx < len(selected) - 1 and args.delay > 0:
            time.sleep(args.delay)

    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
