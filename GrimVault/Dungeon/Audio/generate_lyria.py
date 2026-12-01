#!/usr/bin/env python3
"""Generate essential GrimVault audio assets via the Gemini Lyria 3 API."""

from __future__ import annotations

import argparse
import base64
import json
import os
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

BASE_URL = "https://generativelanguage.googleapis.com/v1beta/models"
DEFAULT_MODEL = "lyria-3-clip-preview"

AUDIO_DIR = Path(__file__).resolve().parent
RAW_DIR = AUDIO_DIR / "raw"

MIME_EXTENSIONS = {
    "audio/mpeg": ".mp3",
    "audio/mp3": ".mp3",
    "audio/wav": ".wav",
    "audio/x-wav": ".wav",
    "audio/wave": ".wav",
    "audio/ogg": ".ogg",
    "audio/flac": ".flac",
    "audio/aac": ".aac",
    "audio/mp4": ".m4a",
}

AUDIO_SPECS = [
    # 1. Hero (9)
    {
        "name": "SFX_Hero_Footstep_Stone",
        "mode": "multi_slice",
        "channels": 1,
        "target_duration": 0.30,
        "slices": 4,
        "prompt": (
            "Isolated foley sound effect of heavy medieval plate armor boots walking slowly "
            "on cold stone cathedral floor, distinct metallic clank and dull stone thud per step, "
            "subtle dark dungeon room reverb, clean gaps between steps, no music, no melody, "
            "no rhythm, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_SwordSwing",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 0.45,
        "prompt": (
            "Isolated sound effect of a heavy medieval steel greatsword slashing swiftly through "
            "the air, sharp metallic whoosh layered with a brief subtle electric spark crackle, "
            "dark fantasy ARPG combat foley, dry and punchy, no music, no melody, no drums, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_SwordHit",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 0.40,
        "prompt": (
            "Isolated dark fantasy combat impact sound effect, heavy steel sword cleaving solidly "
            "into dense volcanic rock and heavy armor, sharp metallic bite with deep sub-bass "
            "punch and brief sparks, crisp and dry, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_ElementalStrike",
        "mode": "one_shot",
        "channels": 2,
        "target_duration": 0.85,
        "prompt": (
            "Isolated dark fantasy spell sound effect of an expanding crescent shockwave of "
            "lightning unleashed from a sword, sharp explosive thunder crack followed by a surging "
            "arc of crackling high-voltage electricity sweeping forward, dramatic and punchy, "
            "no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_RollDodge",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 0.85,
        "prompt": (
            "Isolated foley sound effect of a heavily armored knight performing a quick combat "
            "dodge roll on stone floor, brief cloth whoosh, rattling iron plate armor, leather "
            "scrape and firm landing thud, dark gothic action RPG, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_PerfectDodge",
        "mode": "one_shot",
        "channels": 2,
        "target_duration": 0.45,
        "prompt": (
            "Isolated short sound effect of a dark gothic magical parry flash, crisp resonant "
            "steel ring combined with a brief low-end time-warp whoosh, subtle arcane empowerment "
            "cue, no music, no melody, no drums, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_Hurt",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 0.45,
        "prompt": (
            "Isolated dark fantasy combat sound effect of a heavy hit landing on medieval iron "
            "plate armor, metallic dent thud paired with a short muffled hollow undead warrior "
            "grunt, raw and dry, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_Death",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 1.60,
        "prompt": (
            "Isolated sound effect of an armored undead knight collapsing backwards onto a stone "
            "dungeon floor, heavy clattering iron plate armor crash followed by a fading hollow "
            "spectral exhale, dark gothic reverb, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Hero_LevelUp",
        "mode": "one_shot",
        "channels": 2,
        "target_duration": 2.50,
        "prompt": (
            "Short dark gothic fantasy level up stinger, 2 seconds, deep resonant cathedral bronze "
            "bell and low ominous brass chord swelling with a shimmering arcane chime, "
            "Diablo-inspired dark medieval atmosphere, no drums, no beat, no vocals"
        ),
    },
    # 2. Enemies - Fire Golem & Lava (5)
    {
        "name": "SFX_Golem_Footstep",
        "mode": "multi_slice",
        "channels": 1,
        "target_duration": 0.45,
        "slices": 4,
        "prompt": (
            "Isolated creature foley sound effect of a massive four-meter molten stone golem "
            "stomping heavily on a dungeon stone floor, deep sub-bass earth thud, grinding basalt "
            "rock crunch and faint sizzling embers per step, gaps between steps, no music, "
            "no melody, no rhythm, no vocals"
        ),
    },
    {
        "name": "SFX_Golem_Roar",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 1.00,
        "prompt": (
            "Isolated monster sound effect of a gigantic fire golem roaring in fury, deep "
            "gravelly volcanic guttural growl rising into a monstrous fiery scream with bubbling "
            "magma resonance in the throat, dark dungeon acoustics, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Golem_LavaVomit",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 1.60,
        "prompt": (
            "Isolated sound effect of a violent pressurized stream of molten lava spewing forth, "
            "roaring flamethrower-like fire rush layered with thick wet bubbling magma splatter "
            "and intense hissing steam, continuous 2 second burst, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Golem_LavaPool_Loop",
        "mode": "loop",
        "channels": 1,
        "target_duration": 8.0,
        "prompt": (
            "Seamless ambient foley sound effect of a molten lava puddle burning on cold wet "
            "stone floor, steady thick bubbling magma pops, crackling fire embers and continuous "
            "hot sizzling hiss, no music, no melody, no rhythm, no vocals"
        ),
    },
    {
        "name": "SFX_Golem_Death",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 1.80,
        "prompt": (
            "Isolated monster death sound effect of a giant volcanic rock golem shattering and "
            "collapsing onto stone, heavy crashing boulders, crumbling basalt debris, a dying "
            "guttural rumble and sizzling steam as molten fire extinguishes, no music, no melody, no vocals"
        ),
    },
    # 3. Environment & UI (8)
    {
        "name": "SFX_Env_Door_Open",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 0.55,
        "prompt": (
            "Isolated foley sound effect of heavy medieval double oak dungeon doors swinging open "
            "quickly, gritty rusty iron hinge creak and resonant wooden motion in a stone doorway, "
            "dark gothic reverb, short and clean, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Env_Door_Close",
        "mode": "one_shot",
        "channels": 1,
        "target_duration": 0.75,
        "prompt": (
            "Isolated foley sound effect of heavy medieval oak dungeon doors swinging shut with a "
            "low rusty hinge creak ending in a deep solid wooden thud echoing slightly in a stone "
            "hall, no music, no melody, no vocals"
        ),
    },
    {
        "name": "SFX_Env_Torch_Loop",
        "mode": "loop",
        "channels": 1,
        "target_duration": 8.0,
        "prompt": (
            "Seamless foley loop of a medieval wall fire torch burning steadily in a stone "
            "dungeon, warm crackling wood embers, soft fluttering flame gusts, intimate close "
            "recording, no music, no melody, no rhythm, no vocals"
        ),
    },
    {
        "name": "SFX_Env_Orb_Health",
        "mode": "one_shot",
        "channels": 2,
        "target_duration": 0.70,
        "prompt": (
            "Isolated dark fantasy pickup sound effect for absorbing a crimson life essence orb, "
            "warm organic liquid swirl rising into a deep soothing crystalline chime with subtle "
            "gothic resonance, short and clean, no drums, no rhythm, no vocals"
        ),
    },
    {
        "name": "SFX_Env_Orb_Mana",
        "mode": "one_shot",
        "channels": 2,
        "target_duration": 0.70,
        "prompt": (
            "Isolated dark fantasy pickup sound effect for absorbing a glowing blue arcane mana "
            "orb, shimmering glass-like crystalline chime with a brief airy electric sparkle, "
            "ethereal and crisp, short, no drums, no rhythm, no vocals"
        ),
    },
    {
        "name": "AMB_Pit_Loop",
        "mode": "loop",
        "channels": 1,
        "target_duration": 12.0,
        "prompt": (
            "Seamless dark gothic soundscape loop of a deep subterranean hellfire shaft in a "
            "stone cathedral, distant low volcanic rumble, hollow echoing draft rising from the "
            "abyss and faint floating fire embers, brooding and atmospheric, no melody, "
            "no instruments, no vocals"
        ),
    },
    {
        "name": "SFX_UI_Equip",
        "mode": "one_shot",
        "channels": 2,
        "target_duration": 0.35,
        "prompt": (
            "Isolated medieval RPG UI foley sound effect of equipping iron armor gear, crisp "
            "metallic buckle clink paired with a firm heavy leather strap snap, dry studio "
            "recording, very short, no music, no melody, no vocals"
        ),
    },
    {
        "name": "AMB_Dungeon_Loop",
        "mode": "loop",
        "channels": 2,
        "target_duration": 16.0,
        "prompt": (
            "Seamless dark gothic cathedral dungeon ambience, subtle subterranean cold wind "
            "drafts echoing through vast empty stone corridors, faint distant dripping water and "
            "deep quiet stone room tone, eerie Diablo-like atmosphere, extremely minimal, "
            "no music, no melody, no drums, no vocals"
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


def request_lyria_audio(api_key: str, model: str, prompt: str, max_retries: int = 3) -> tuple[bytes, str, list[str]]:
    url = f"{BASE_URL}/{model}:generateContent"
    payload = json.dumps(
        {
            "contents": [{"parts": [{"text": prompt}]}],
            "generationConfig": {"responseModalities": ["AUDIO", "TEXT"]},
        }
    ).encode("utf-8")

    last_err: Exception | None = None
    for attempt in range(1, max_retries + 1):
        req = urllib.request.Request(
            url,
            data=payload,
            method="POST",
            headers={
                "x-goog-api-key": api_key,
                "Content-Type": "application/json",
            },
        )
        try:
            with urllib.request.urlopen(req, timeout=120) as resp:
                data = json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as err:
            body = err.read().decode("utf-8", errors="replace")
            last_err = RuntimeError(f"HTTP {err.code}: {body}")
            if err.code in (429, 500, 502, 503, 504) and attempt < max_retries:
                backoff = 2 ** attempt
                print(f"  Retry {attempt}/{max_retries} after HTTP {err.code}, sleeping {backoff}s...", flush=True)
                time.sleep(backoff)
                continue
            raise last_err from err
        except (urllib.error.URLError, TimeoutError) as err:
            last_err = err
            if attempt < max_retries:
                backoff = 2 ** attempt
                print(f"  Retry {attempt}/{max_retries} after {err}, sleeping {backoff}s...", flush=True)
                time.sleep(backoff)
                continue
            raise

        candidates = data.get("candidates") or []
        if not candidates:
            raise RuntimeError(f"No candidates in response: {json.dumps(data)[:500]}")

        parts = candidates[0].get("content", {}).get("parts") or []
        texts: list[str] = []
        audio_bytes: bytes | None = None
        mime_type = ""

        for part in parts:
            if "text" in part and part["text"]:
                texts.append(part["text"])
            inline = part.get("inlineData")
            if inline and inline.get("data"):
                audio_bytes = base64.b64decode(inline["data"])
                mime_type = inline.get("mimeType", "audio/mpeg")

        if audio_bytes is None:
            raise RuntimeError(f"Response had no audio inlineData. Texts={texts}; Raw={json.dumps(data)[:500]}")

        return audio_bytes, mime_type, texts

    raise RuntimeError(f"Failed after {max_retries} attempts: {last_err}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate GrimVault raw audio clips via Gemini Lyria 3 API.")
    parser.add_argument("--only", nargs="+", help="Generate only the named audio entries.")
    parser.add_argument("--skip-existing", action="store_true", help="Skip entries that already exist in raw/.")
    parser.add_argument("--model", default=DEFAULT_MODEL, help=f"Model ID (default: {DEFAULT_MODEL}).")
    parser.add_argument("--delay", type=float, default=1.5, help="Seconds to pause between API requests.")
    args = parser.parse_args()

    api_key = os.environ.get("GEMINI_API_KEY", "").strip()
    if not api_key:
        print("ERROR: GEMINI_API_KEY environment variable is not set.", file=sys.stderr)
        return 1

    RAW_DIR.mkdir(parents=True, exist_ok=True)

    specs_by_name = {spec["name"]: spec for spec in AUDIO_SPECS}
    if args.only:
        unknown = [name for name in args.only if name not in specs_by_name]
        if unknown:
            print(f"ERROR: Unknown entry name(s): {', '.join(unknown)}", file=sys.stderr)
            return 1
        selected = [specs_by_name[name] for name in args.only]
    else:
        selected = AUDIO_SPECS

    failures = 0
    for idx, spec in enumerate(selected):
        name = spec["name"]
        existing = existing_raw_file(name)
        if args.skip_existing and existing is not None:
            print(f"[SKIP] {name} already exists at {existing.name}", flush=True)
            continue

        print(f"[{idx + 1}/{len(selected)}] Generating {name} via {args.model}...", flush=True)
        try:
            audio_bytes, mime_type, texts = request_lyria_audio(api_key, args.model, spec["prompt"])
        except Exception as exc:
            print(f"[FAIL] {name}: {exc}", file=sys.stderr, flush=True)
            failures += 1
            if failures >= 3:
                print("Aborting after 3 failures.", file=sys.stderr, flush=True)
                return 2
            continue

        ext = MIME_EXTENSIONS.get(mime_type.lower().split(";")[0].strip(), ".bin")
        out_path = RAW_DIR / f"{name}{ext}"
        out_path.write_bytes(audio_bytes)
        print(f"  Saved {out_path.name} ({len(audio_bytes)} bytes, mime={mime_type})", flush=True)
        for text in texts:
            print(f"  Text note: {text.strip()}", flush=True)

        if idx < len(selected) - 1 and args.delay > 0:
            time.sleep(args.delay)

    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
