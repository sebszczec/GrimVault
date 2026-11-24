"""Turn an AI-generated floor colour image (+ optional height map) into a PBR texture set.

Writes <name>_D/_H/_N/_R/_AO.png next to the sources and a preview sheet. Always reads the
original source images, so re-running never compounds earlier edits.

usage: python -I make_pbr.py --albedo SRC --name T_Cathedral_Floor_Plain_01 [--height SRC]
                             [--preview DIR] [--normal-strength 6] [--wax-min-lum 100]
"""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def blur(a, radius):
    img = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8), "L")
    return np.asarray(img.filter(ImageFilter.GaussianBlur(radius)), dtype=np.float32) / 255


def save_gray(a, path):
    Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8), "L").save(path)


parser = argparse.ArgumentParser()
parser.add_argument("--albedo", required=True, type=Path)
parser.add_argument("--height", type=Path)
parser.add_argument("--name", required=True)
parser.add_argument("--preview", type=Path)
parser.add_argument("--normal-strength", type=float, default=6.0)
# Raise (e.g. 150) when pale debris/grit is picked up as wax; check the preview's green mask.
parser.add_argument("--wax-min-lum", type=float, default=100.0)
args = parser.parse_args()
out = args.albedo.parent

albedo_img = Image.open(args.albedo).convert("RGB")
if args.height:
    height_img = Image.open(args.height).convert("L")
    if height_img.size != albedo_img.size:
        height_img = height_img.resize(albedo_img.size, Image.LANCZOS)
else:
    print("no height map given: using blurred albedo luminance (weaker depth, add a real one if possible)")
    height_img = albedo_img.convert("L").filter(ImageFilter.GaussianBlur(2))

rgb = np.asarray(albedo_img, dtype=np.float32)
h = np.asarray(height_img, dtype=np.float32) / 255
r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
lum = 0.299 * r + 0.587 * g + 0.114 * b
sat = rgb.max(-1) - rgb.min(-1)

# Albedo: lift only the darkest values (0 -> 18) so gaps still take bounce light; >64 untouched.
albedo = np.clip(rgb + 18 * np.clip(1 - rgb / 64, 0, 1) ** 2, 0, 255)

# Normal (DirectX/Unreal convention), tiling-aware via np.roll.
hs = np.asarray(height_img.filter(ImageFilter.GaussianBlur(1.2)), dtype=np.float32) / 255
dx = (np.roll(hs, -1, axis=1) - np.roll(hs, 1, axis=1)) * 0.5 * args.normal_strength
dy = (np.roll(hs, -1, axis=0) - np.roll(hs, 1, axis=0)) * 0.5 * args.normal_strength
n = np.stack([-dx, dy, np.ones_like(hs)], axis=-1)
n /= np.linalg.norm(n, axis=-1, keepdims=True)

# Ambient occlusion: below the local average height (mortar gaps, cracks).
local = np.asarray(height_img.filter(ImageFilter.GaussianBlur(12)), dtype=np.float32) / 255
ao = np.clip(1.0 - np.maximum(local - h, 0) * 3.0, 0.35, 1.0)

# Roughness: matte stone, glossier where candlelight should glint.
blood = blur(smoothstep(1.25, 1.6, r / (np.maximum(g, b) + 1)) * smoothstep(5, 12, r - np.maximum(g, b)), 1.5)
# Wax: small cream flecks clearly brighter than their surroundings (not pale stones or grey grit).
local_lum = blur(lum / 255, 16) * 255
wax = blur(smoothstep(args.wax_min_lum, args.wax_min_lum + 35, lum) * smoothstep(25, 50, lum - local_lum) * smoothstep(75, 45, sat)
           * smoothstep(4, 12, r - b), 1.5)
worn = blur(smoothstep(np.percentile(h, 85), np.percentile(h, 98), h), 4)
rough = np.clip(0.9 - 0.12 * h - 0.05 * lum / 255, 0.7, 0.95)
rough = rough * (1 - worn * 0.15)        # foot-polished tops ~0.65-0.7
rough = rough + (0.45 - rough) * wax     # wax ~0.45
rough = rough + (0.35 - rough) * blood   # dried blood ~0.35
rough = np.clip(rough, 0.3, 0.95)

Image.fromarray(albedo.astype(np.uint8), "RGB").save(out / f"{args.name}_D.png")
height_img.save(out / f"{args.name}_H.png")
Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8), "RGB").save(out / f"{args.name}_N.png")
save_gray(rough, out / f"{args.name}_R.png")
save_gray(ao, out / f"{args.name}_AO.png")

seam_x = np.abs(rgb[:, 0] - rgb[:, -1]).mean()
seam_y = np.abs(rgb[0] - rgb[-1]).mean()
inner = np.abs(np.diff(rgb, axis=1)).mean()
print(f"size {albedo_img.size[0]}x{albedo_img.size[1]}")
print(f"albedo mean lum {lum.mean():.0f} (dark stone wants ~40-80), min after lift {albedo.min():.0f}")
print(f"seams: neighbour diff {inner:.1f}, left/right {seam_x:.1f}, top/bottom {seam_y:.1f} (under ~2.5x neighbour is fine)")
for label, m in (("blood", blood), ("wax", wax), ("worn", worn)):
    print(f"gloss mask {label}: {100 * (m > 0.5).mean():.2f}%")
print(f"roughness min {rough.min():.2f} mean {rough.mean():.2f} max {rough.max():.2f}")

if args.preview:
    # Left: 2x2 tiling check. Right: masks (red blood, green wax, blue worn) over roughness.
    args.preview.mkdir(parents=True, exist_ok=True)
    small = albedo_img.resize((384, 384), Image.LANCZOS)
    sheet = Image.new("RGB", (1536, 768))
    for x in (0, 384):
        for y in (0, 384):
            sheet.paste(small, (x, y))
    masks = (np.stack([blood, wax, worn], -1) * 255).astype(np.uint8)
    sheet.paste(Image.fromarray(masks).resize((768, 384)), (768, 0))
    sheet.paste(Image.fromarray((rough * 255).astype(np.uint8)).resize((768, 384)).convert("RGB"), (768, 384))
    sheet.save(args.preview / f"{args.name}_preview.jpg", quality=85)
    print(f"preview: {args.preview / f'{args.name}_preview.jpg'}")
