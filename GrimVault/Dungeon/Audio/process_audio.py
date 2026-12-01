#!/usr/bin/env python3
"""Post-process raw ElevenLabs SFX into UE5-ready 48kHz 16-bit PCM WAV files."""

from __future__ import annotations

import argparse
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

from generate_sfx_elevenlabs import AUDIO_DIR, RAW_DIR, SFX_SPECS

WAV_DIR = AUDIO_DIR / "wav"
SAMPLE_RATE = 48000


def decode_to_float(src_path: Path, channels: int) -> np.ndarray:
    """Use ffmpeg to decode any audio file to float32 PCM at 48kHz."""
    cmd = [
        "ffmpeg",
        "-v",
        "error",
        "-i",
        str(src_path),
        "-ar",
        str(SAMPLE_RATE),
        "-ac",
        str(channels),
        "-f",
        "f32le",
        "pipe:1",
    ]
    proc = subprocess.run(cmd, capture_output=True, check=True)
    audio = np.frombuffer(proc.stdout, dtype=np.float32)
    if channels > 1:
        audio = audio.reshape(-1, channels)
    else:
        audio = audio.reshape(-1, 1)
    return audio.copy()


def write_wav_16bit(dst_path: Path, audio: np.ndarray) -> None:
    """Write float32 [-1, 1] array shaped (N, C) to 48kHz 16-bit PCM WAV."""
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    clipped = np.clip(audio, -1.0, 1.0)
    pcm = np.round(clipped * 32767.0).astype(np.int16)
    with wave.open(str(dst_path), "wb") as wf:
        wf.setnchannels(audio.shape[1])
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(pcm.tobytes())


def peak_normalize(audio: np.ndarray, target_dbfs: float) -> np.ndarray:
    peak = float(np.max(np.abs(audio)))
    if peak < 1e-6:
        return audio
    target_amp = 10.0 ** (target_dbfs / 20.0)
    return audio * (target_amp / peak)


def apply_fades(audio: np.ndarray, fade_in_ms: float, fade_out_ms: float) -> np.ndarray:
    out = audio.copy()
    n = out.shape[0]
    fi = min(n // 4, int(SAMPLE_RATE * fade_in_ms / 1000.0))
    fo = min(n // 2, int(SAMPLE_RATE * fade_out_ms / 1000.0))
    if fi > 0:
        ramp_in = np.linspace(0.0, 1.0, fi, dtype=np.float32)[:, None]
        out[:fi] *= ramp_in
    if fo > 0:
        t = np.linspace(0.0, np.pi * 0.5, fo, dtype=np.float32)[:, None]
        ramp_out = np.cos(t) ** 2
        out[-fo:] *= ramp_out
    return out


def trim_silence(audio: np.ndarray, threshold_db: float = -50.0, pre_pad_ms: float = 10.0, post_pad_ms: float = 40.0) -> np.ndarray:
    mono = np.max(np.abs(audio), axis=1)
    peak = float(np.max(mono))
    if peak < 1e-6:
        return audio
    thresh = peak * (10.0 ** (threshold_db / 20.0))
    active = np.where(mono >= thresh)[0]
    if active.size == 0:
        return audio
    pre = int(SAMPLE_RATE * pre_pad_ms / 1000.0)
    post = int(SAMPLE_RATE * post_pad_ms / 1000.0)
    start = max(0, int(active[0]) - pre)
    end = min(audio.shape[0], int(active[-1]) + post)
    return audio[start:end]


def extract_slices(audio: np.ndarray, max_slices: int, min_gap_s: float = 0.30, max_slice_s: float = 0.55) -> list[np.ndarray]:
    """Find distinct transient bursts (e.g., individual footsteps) in a multi-hit clip."""
    mono = np.max(np.abs(audio), axis=1)
    peak = float(np.max(mono))
    if peak < 1e-6:
        return []

    win = int(SAMPLE_RATE * 0.020)
    kernel = np.ones(win, dtype=np.float32) / float(win)
    env = np.convolve(mono, kernel, mode="same")
    env_peak = float(np.max(env))
    if env_peak < 1e-6:
        return []

    high_thresh = env_peak * 0.22
    low_thresh = env_peak * 0.04
    min_gap = int(SAMPLE_RATE * min_gap_s)
    pre_pad = int(SAMPLE_RATE * 0.015)
    post_pad = int(SAMPLE_RATE * 0.060)
    max_len = int(SAMPLE_RATE * max_slice_s)

    slices: list[np.ndarray] = []
    i = 0
    n = len(env)
    while i < n and len(slices) < max_slices:
        if env[i] >= high_thresh:
            onset = i
            while onset > 0 and env[onset - 1] > low_thresh:
                onset -= 1
            start = max(0, onset - pre_pad)

            j = i + int(SAMPLE_RATE * 0.06)
            while j < n and (j - start) < max_len:
                if env[j] < low_thresh:
                    # Ensure it stays quiet briefly before ending slice
                    lookahead = min(n, j + int(SAMPLE_RATE * 0.08))
                    if float(np.max(env[j:lookahead])) < low_thresh:
                        break
                j += 1
            end = min(n, max(j + post_pad, start + int(SAMPLE_RATE * 0.12)), start + max_len)
            segment = trim_silence(audio[start:end], threshold_db=-45.0, pre_pad_ms=8.0, post_pad_ms=35.0)
            segment = apply_fades(segment, fade_in_ms=5.0, fade_out_ms=35.0)
            segment = peak_normalize(segment, -1.5)
            slices.append(segment)
            i = max(end, i + min_gap)
        else:
            i += 1
    return slices


def find_raw_file(name: str) -> Path | None:
    for ext in (".mp3", ".wav", ".ogg", ".flac", ".opus"):
        candidate = RAW_DIR / f"{name}{ext}"
        if candidate.exists() and candidate.stat().st_size > 0:
            return candidate
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description="Convert raw ElevenLabs SFX into UE5-ready 48kHz 16-bit PCM WAVs.")
    parser.add_argument("--only", nargs="+", help="Process only the specified SFX names.")
    args = parser.parse_args()

    WAV_DIR.mkdir(parents=True, exist_ok=True)
    specs_by_name = {spec["name"]: spec for spec in SFX_SPECS}

    if args.only:
        unknown = [n for n in args.only if n not in specs_by_name]
        if unknown:
            print(f"ERROR: Unknown SFX name(s): {', '.join(unknown)}", file=sys.stderr)
            return 1
        selected = [specs_by_name[n] for n in args.only]
    else:
        selected = SFX_SPECS

    processed = 0
    for spec in selected:
        name = spec["name"]
        raw_path = find_raw_file(name)
        if raw_path is None:
            print(f"[MISS] No raw file found for {name} in {RAW_DIR}", file=sys.stderr)
            continue

        channels = spec["channels"]
        mode = spec["mode"]
        audio = decode_to_float(raw_path, channels)

        if mode == "loop":
            audio = peak_normalize(audio, -3.0)
            out_path = WAV_DIR / f"{name}.wav"
            write_wav_16bit(out_path, audio)
            dur = audio.shape[0] / SAMPLE_RATE
            print(f"[LOOP] {out_path.name} ({channels}ch, {dur:.2f}s)")
            processed += 1
        elif mode == "multi_slice":
            cleaned = trim_silence(audio, threshold_db=-50.0, pre_pad_ms=10.0, post_pad_ms=50.0)
            cleaned = apply_fades(cleaned, fade_in_ms=5.0, fade_out_ms=40.0)
            cleaned = peak_normalize(cleaned, -1.5)
            full_path = WAV_DIR / f"{name}.wav"
            write_wav_16bit(full_path, cleaned)
            print(f"[FULL] {full_path.name} ({channels}ch, {cleaned.shape[0] / SAMPLE_RATE:.2f}s)")
            processed += 1

            slices = extract_slices(audio, max_slices=spec.get("slices", 4))
            for idx, seg in enumerate(slices, start=1):
                seg_path = WAV_DIR / f"{name}_{idx:02d}.wav"
                write_wav_16bit(seg_path, seg)
                print(f"  [SLICE] {seg_path.name} ({channels}ch, {seg.shape[0] / SAMPLE_RATE:.2f}s)")
                processed += 1
        else:
            cleaned = trim_silence(audio, threshold_db=-50.0, pre_pad_ms=10.0, post_pad_ms=50.0)
            cleaned = apply_fades(cleaned, fade_in_ms=5.0, fade_out_ms=45.0)
            cleaned = peak_normalize(cleaned, -1.5)
            out_path = WAV_DIR / f"{name}.wav"
            write_wav_16bit(out_path, cleaned)
            dur = cleaned.shape[0] / SAMPLE_RATE
            print(f"[SFX ] {out_path.name} ({channels}ch, {dur:.2f}s)")
            processed += 1

    print(f"Done. Wrote {processed} WAV file(s) to {WAV_DIR}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
