"""Compose the player-start floor decal (blood "RUN!!" with a pool, handprints, splatters and a drag
trail) from the Nano Banana sheets in Dungeon/Art/<Theme>/FloorBlood into one colour image on white and
its height map, ready for make_decal.py --frames 1.

Sources (each with a matching <n>h height map, black = nothing): 1 = "RUN!!", 2 = hand sheet,
3 = pool, 4 = 3x3 splatter grid, 5 = drag trail. Layers multiply onto white (blood over blood
darkens); heights take the maximum. The image top faces away from the game camera.

usage: python -I compose_floor_blood.py --src Dungeon/Art/Cathedral/FloorBlood --out <dir> [--size 2048]
"""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image

parser = argparse.ArgumentParser()
parser.add_argument("--src", required=True, type=Path)
parser.add_argument("--out", required=True, type=Path)
parser.add_argument("--size", type=int, default=2048)
args = parser.parse_args()

# Source crops (full-resolution pixels, left, top, right, bottom). None = the whole image.
HANDS = {
    "full": (60, 30, 1000, 1030),
    "tips": (1085, 45, 1925, 760),
    "smear_a": (75, 1115, 1220, 1460),
    "smear_b": (60, 1530, 1155, 1960),
    "dragged": (1260, 750, 1970, 1890),
}
CELL = 2048 // 3
SPLAT = {f"s{j * 3 + i}": (i * CELL, j * CELL, (i + 1) * CELL, (j + 1) * CELL) for j in range(3) for i in range(3)}

# (source, crop, centre x, centre y, width, rotation in degrees counter-clockwise), in a 2048 canvas.
# Drawn in order: the trail and pool first, the letters last so they stay readable.
LAYOUT = [
    ("5", None, 430, 1670, 900, 205),            # drag trail, heavy end in the pool, fading to the lower left
    ("3", None, 1060, 1320, 760, 20),            # pool where the player stands
    ("4", SPLAT["s0"], 1560, 1500, 260, 0),
    ("4", SPLAT["s2"], 1640, 1180, 380, -30),
    ("4", SPLAT["s5"], 400, 1090, 300, 0),
    ("4", SPLAT["s6"], 1420, 1780, 380, 0),
    ("4", SPLAT["s8"], 1180, 1860, 360, 200),
    ("4", SPLAT["s1"], 300, 230, 280, 0),
    ("4", SPLAT["s3"], 1800, 250, 260, 40),
    ("2", HANDS["smear_a"], 1520, 1000, 520, -15),
    ("2", HANDS["full"], 1720, 1560, 300, -25),
    ("2", HANDS["tips"], 700, 1080, 290, 15),
    ("2", HANDS["dragged"], 190, 880, 280, 160),
    ("2", HANDS["smear_b"], 640, 1840, 440, 10),
    ("1", None, 1024, 560, 1720, 3),             # RUN!!
]


def load(name, crop):
    colour = Image.open(args.src / f"{name}.jfif").convert("RGB")
    height = Image.open(args.src / f"{name}h.jfif").convert("L")
    if height.size != colour.size:
        height = height.resize(colour.size, Image.LANCZOS)
    if crop:
        colour, height = colour.crop(crop), height.crop(crop)
    return colour, height


canvas = np.full((2048, 2048, 3), 255.0, dtype=np.float32)
relief = np.zeros((2048, 2048), dtype=np.float32)
for name, crop, cx, cy, width, angle in LAYOUT:
    colour, height = load(name, crop)
    h = round(colour.size[1] * width / colour.size[0])
    colour = colour.resize((width, h), Image.LANCZOS).rotate(angle, Image.BICUBIC, expand=True, fillcolor=(255, 255, 255))
    height = height.resize((width, h), Image.LANCZOS).rotate(angle, Image.BICUBIC, expand=True, fillcolor=0)
    # Paste window, clipped to the canvas.
    x0, y0 = cx - colour.size[0] // 2, cy - colour.size[1] // 2
    sx0, sy0 = max(0, -x0), max(0, -y0)
    x1, y1 = min(2048, x0 + colour.size[0]), min(2048, y0 + colour.size[1])
    c = np.asarray(colour, dtype=np.float32)[sy0:sy0 + y1 - max(0, y0), sx0:sx0 + x1 - max(0, x0)]
    hh = np.asarray(height, dtype=np.float32)[sy0:sy0 + y1 - max(0, y0), sx0:sx0 + x1 - max(0, x0)]
    window = (slice(max(0, y0), y1), slice(max(0, x0), x1))
    canvas[window] *= c / 255
    relief[window] = np.maximum(relief[window], hh)

args.out.mkdir(parents=True, exist_ok=True)
colour = Image.fromarray(canvas.astype(np.uint8))
height = Image.fromarray(relief.astype(np.uint8))
if args.size != 2048:
    colour, height = colour.resize((args.size,) * 2, Image.LANCZOS), height.resize((args.size,) * 2, Image.LANCZOS)
colour.save(args.out / "floor_blood_composite.png")
height.save(args.out / "floor_blood_composite_h.png")
border = np.concatenate([canvas[[0, -1]].reshape(-1, 3), canvas[:, [0, -1]].reshape(-1, 3)])
print(f"wrote {args.out / 'floor_blood_composite.png'} (+ _h), darkest border pixel {border.min():.0f} (255 = clean edge)")
