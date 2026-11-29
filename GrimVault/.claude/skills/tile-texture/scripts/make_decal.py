"""Turn an AI-generated decal sheet (symbols on a white background, + optional height map) into
a decal texture set: <name>_D.png (RGBA, alpha cut from the white), <name>_N.png and <name>_H.png.

The sheet is a grid of frames (3x3 by default); each frame's height is normalised on its own, so a
frame the generator drew greyer in the height map still gets full relief. Always reads the original
sources, so re-running never compounds earlier edits.

usage: python -I make_decal.py --colour SRC --name T_Cathedral_WallSymbols [--height SRC]
                               [--frames 3] [--preview DIR] [--normal-strength 5]
"""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def box(a, r, axis):
    """Mean over a window of 2r+1 along axis (edges clamped), via a cumulative sum."""
    pad = [(0, 0)] * a.ndim
    pad[axis] = (r + 1, r)
    c = np.cumsum(np.pad(a, pad, mode="edge"), axis=axis, dtype=np.float64)
    n = a.shape[axis]
    return ((np.take(c, range(2 * r + 1, 2 * r + 1 + n), axis) - np.take(c, range(n), axis)) / (2 * r + 1)).astype(np.float32)


def blur(a, radius):
    """Near-Gaussian blur of a float array (any range, 2D or HxWxC): three box passes per axis."""
    a = np.asarray(a, dtype=np.float32)
    r = max(1, round(radius * 0.8))
    for _ in range(3):
        a = box(box(a, r, 0), r, 1)
    return a


def grow(a, r):
    """Max filter of radius r (roughly round: 3x3 squares alternating with plus shapes)."""
    for i in range(r):
        p = np.pad(a, 1, mode="edge")
        shifts = [(0, 1), (2, 1), (1, 0), (1, 2)] + ([(0, 0), (0, 2), (2, 0), (2, 2)] if i % 2 else [])
        for dy, dx in shifts:
            a = np.maximum(a, p[dy:dy + a.shape[0], dx:dx + a.shape[1]])
    return a


parser = argparse.ArgumentParser()
parser.add_argument("--colour", required=True, type=Path)
parser.add_argument("--height", type=Path)
parser.add_argument("--name", required=True)
parser.add_argument("--frames", type=int, default=3, help="frames per row and column of the sheet")
parser.add_argument("--preview", type=Path)
parser.add_argument("--normal-strength", type=float, default=5.0)
# The game camera sees a decal ~60 px tall, so hair-thin brush strokes blur into a stain. Thicken them (px).
parser.add_argument("--thicken", type=int, default=5)
parser.add_argument("--edge-lo", type=float, default=0.12)
parser.add_argument("--edge-hi", type=float, default=0.48)
args = parser.parse_args()
out = args.colour.parent

colour_img = Image.open(args.colour).convert("RGB")
size = colour_img.size[0]
rgb = np.asarray(colour_img, dtype=np.float32)

# Coverage: how far the darkest channel is below the white paper. Dark-red paint keeps its
# blue/green low, so this is close to the paint's real opacity; JPEG noise on the paper stays under 0.08.
cover = (255 - rgb.min(-1)) / 255
# Hard-edged: faint dry-brush haze would read as a stain from afar, so it is either paint or nothing.
alpha = smoothstep(args.edge_lo, args.edge_hi, blur(grow(cover, args.thicken), 1))

# Base colour: the painted colour where the paint is solid. Thin edges are paint mixed with the white
# paper, so they (and the empty paper, which mips blend in) take the colour of the nearest solid paint.
solid = smoothstep(0.5, 0.65, cover)
fill = blur(rgb * solid[..., None], 6) / np.maximum(blur(solid, 6), 1e-4)[..., None]
far = smoothstep(0.02, 0.0, blur(solid, 6))
mean_ink = (rgb * solid[..., None]).sum((0, 1)) / max(solid.sum(), 1)
fill = fill * (1 - far[..., None]) + mean_ink * far[..., None]
base = rgb * solid[..., None] + fill * (1 - solid[..., None])

if args.height:
    height_img = Image.open(args.height).convert("L")
    if height_img.size != colour_img.size:
        height_img = height_img.resize(colour_img.size, Image.LANCZOS)
    h = np.asarray(height_img, dtype=np.float32) / 255
else:
    print("no height map given: using the coverage (flat crust, no thick/thin difference)")
    h = cover.copy()
h = blur(grow(h * smoothstep(0.02, 0.3, cover), args.thicken), 1) * alpha  # nothing raised outside the paint
step = size / args.frames
for j in range(args.frames):
    for i in range(args.frames):
        ys, xs = slice(round(j * step), round((j + 1) * step)), slice(round(i * step), round((i + 1) * step))
        top = np.percentile(h[ys, xs][alpha[ys, xs] > 0.5], 90) if (alpha[ys, xs] > 0.5).any() else 1.0
        h[ys, xs] = np.clip(h[ys, xs] / max(top, 0.1), 0, 1)

# Normal (DirectX/Unreal convention, as make_pbr.py). Frames are separate, so no wrap-around.
hs = blur(h, 1.5)
gy, gx = np.gradient(hs)
n = np.stack([-gx * args.normal_strength, gy * args.normal_strength, np.ones_like(hs)], -1)
n /= np.linalg.norm(n, axis=-1, keepdims=True)

Image.fromarray(np.dstack([np.clip(base, 0, 255), alpha * 255]).astype(np.uint8), "RGBA").save(out / f"{args.name}_D.png")
Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8), "RGB").save(out / f"{args.name}_N.png")
Image.fromarray((h * 255).astype(np.uint8), "L").save(out / f"{args.name}_H.png")

print(f"size {size}x{size}, {args.frames}x{args.frames} frames")
print(f"coverage: {100 * (alpha > 0.5).mean():.1f}% of the sheet, mean paint colour {np.round(mean_ink).astype(int).tolist()}")
for j in range(args.frames):
    row = []
    for i in range(args.frames):
        ys, xs = slice(round(j * step), round((j + 1) * step)), slice(round(i * step), round((i + 1) * step))
        edge = np.concatenate([alpha[ys, xs][[0, -1]].ravel(), alpha[ys, xs][:, [0, -1]].ravel()])
        row.append(f"{100 * (alpha[ys, xs] > 0.5).mean():4.1f}% edge {edge.max():.2f}")
    print("frames:", " | ".join(row))
print("(edge = highest alpha on a frame's border; above ~0.1 the symbol touches its cell and gets cut off)")

if args.preview:
    # Left: the decal over mid-grey stone colour. Right: the normal map.
    args.preview.mkdir(parents=True, exist_ok=True)
    stone = np.full_like(base, 70.0)
    over = base * alpha[..., None] + stone * (1 - alpha[..., None])
    sheet = Image.new("RGB", (1536, 768))
    sheet.paste(Image.fromarray(over.astype(np.uint8)).resize((768, 768), Image.LANCZOS), (0, 0))
    sheet.paste(Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8)).resize((768, 768), Image.LANCZOS), (768, 0))
    sheet.save(args.preview / f"{args.name}_preview.jpg", quality=85)
    print(f"preview: {args.preview / f'{args.name}_preview.jpg'}")
