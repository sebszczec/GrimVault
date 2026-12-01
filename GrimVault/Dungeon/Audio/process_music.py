#!/usr/bin/env python3
"""Convert Beneath_the_Stone_Altar.mp3 into a seamless 48kHz 16-bit PCM WAV loop."""

from __future__ import annotations

import subprocess
import wave
from pathlib import Path

import numpy as np

AUDIO_DIR = Path(__file__).resolve().parent
SRC_MP3 = AUDIO_DIR / "Beneath_the_Stone_Altar.mp3"
DST_WAV = AUDIO_DIR / "wav" / "MUS_Cathedral_Loop.wav"

SAMPLE_RATE = 48000
CHANNELS = 2
TRIM_END_SEC = 177.5
XFADE_SEC = 3.5
TARGET_DBFS = -2.0


def main() -> int:
    if not SRC_MP3.exists():
        raise FileNotFoundError(f"Missing source music file: {SRC_MP3}")

    cmd = [
        "ffmpeg",
        "-v",
        "error",
        "-i",
        str(SRC_MP3),
        "-ar",
        str(SAMPLE_RATE),
        "-ac",
        str(CHANNELS),
        "-f",
        "f32le",
        "pipe:1",
    ]
    proc = subprocess.run(cmd, capture_output=True, check=True)
    audio = np.frombuffer(proc.stdout, dtype=np.float32).reshape(-1, CHANNELS).copy()

    trim_samples = min(audio.shape[0], int(round(TRIM_END_SEC * SAMPLE_RATE)))
    audio = audio[:trim_samples]

    xfade = int(round(XFADE_SEC * SAMPLE_RATE))
    if audio.shape[0] <= 2 * xfade:
        raise ValueError(f"Audio too short ({audio.shape[0]} samples) for {XFADE_SEC}s crossfade")

    head = audio[:xfade]
    body = audio[xfade:-xfade]
    tail = audio[-xfade:]

    t = np.linspace(0.0, np.pi * 0.5, xfade, dtype=np.float32)[:, None]
    blended_head = head * np.sin(t) + tail * np.cos(t)
    looped = np.concatenate([blended_head, body], axis=0)

    peak = float(np.max(np.abs(looped)))
    if peak > 1e-6:
        target_amp = 10.0 ** (TARGET_DBFS / 20.0)
        looped *= target_amp / peak

    DST_WAV.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.round(np.clip(looped, -1.0, 1.0) * 32767.0).astype(np.int16)
    with wave.open(str(DST_WAV), "wb") as wf:
        wf.setnchannels(CHANNELS)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(pcm.tobytes())

    dur = looped.shape[0] / SAMPLE_RATE
    print(f"Wrote {DST_WAV.name} ({CHANNELS}ch, {SAMPLE_RATE}Hz, {dur:.2f}s)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
