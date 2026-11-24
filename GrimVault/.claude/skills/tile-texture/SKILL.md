---
name: tile-texture
description: Create and install dungeon tile textures (floors and walls) for GrimVault. Covers writing an AI image prompt (Nano Banana / Gemini), turning generated colour + height images into PBR sets, importing them into Unreal with world-aligned materials, and hooking them into Dungeon/mapping.json. Use when the user asks for floor or wall art, a texture prompt, a new variant or theme, or says a tile looks wrong in game (missing, checkered, too small, flat, wrong lighting).
---

# Tile textures (floor, wall)

Dungeon tiles are placeholder meshes listed in `GrimVault/Dungeon/mapping.json`. A cell is
200×200 uu.
- **Floor:** `/Engine/BasicShapes/Cube` scaled to one cell.
- **Wall:** a "thin" wall, i.e. a 40×40 centre post plus 100 uu arms towards neighbouring walls,
  250 uu tall (`DungeonLevelActor::AddThinWall`). With `"solid": true` in the `thin` block, areas the
  walls close off get 100×100 full-height blocks of the same material (`AddEnclosedFill`), so wall
  tops also show this texture. These are boxes of different sizes, so
  materials map textures by **world position**, not mesh UVs.

Art style per theme lives in `GrimVault/Dungeon/art_<theme>.md` (palette, materials, mood).
The user prefers answers in chat; don't create extra .md files unless asked.

Names (keep them; the scripts depend on them):

| What | Where / name |
|---|---|
| Source images (user drops them here, any names) | `GrimVault/Dungeon/Art/<Theme>/<Tile>/` |
| Floor texture set | `T_<Theme>_<Tile>_<Variant>_<NN>_{D,N,R,AO,H}.png` (same folder) |
| Wall texture sets | `T_<Theme>_<Tile>_<Variant>_<NN>_{Face,Top}_{D,N,R,AO,H}.png` |
| Unreal textures | `/Game/Dungeon/<Theme>/<Tile>/Textures/` |
| Master material | `/Game/Dungeon/<Theme>/<Tile>/Materials/M_<Theme>_<Tile>` |
| Instance used by the level | `.../Materials/MI_<Theme>_<Tile>_<Variant>` |

Examples: `Cathedral`/`Floor`/`Plain`/`01`, and `Cathedral`/`Wall`/`Plain`/`01` with `Face` + `Top`.

## 1. Prompts for the image generator

Build them from the theme's `art_<theme>.md` (palette hexes, materials). Keep all of these:
- Orthographic view straight at the surface, flat even lighting, no shadows/highlights/vignette.
- One square 1:1 image, 2K if possible (Nano Banana Pro). Photoreal "Megascans scan" quality.
- "Tiles seamlessly: left edge continues on right, top on bottom."
- Negative: text, readable runes, logos, watermark, frame, props, bright colours, perspective.

Per tile:
- **Floor:** a top-down view of the floor surface.
- **Wall face:** a front elevation of masonry in horizontal courses, about 6 courses per image
  (blocks 40–60 cm tall). Even distribution, with no top-to-bottom gradient or single big feature.
  Exclude windows, arches, niches, statues, torches and banners (those are props). The user must
  check that mortar courses meet at the left/right edges, since a misaligned course shows as a
  step every repeat.
- **Wall top:** a top-down view of broken capstones and rubble, lighter and warmer than the floor
  (worn limestone), so the wall outline reads from the high camera.

For each image, ask the generator in the same chat for a **height map** of that exact
image: "grayscale height map, joints/gaps black, block faces white, no colour, same framing".
Variants (cracked, blood, corrupted…) are follow-up messages in the same chat.

## 2. Make the PBR sets

Run from `GrimVault/`, once per image pair (for walls: once with `_Face`, once with `_Top`):
```
python -I .claude/skills/tile-texture/scripts/make_pbr.py \
  --albedo "Dungeon/Art/<Theme>/<Tile>/<colour image>" \
  --height "Dungeon/Art/<Theme>/<Tile>/<height image>" \
  --name T_<Theme>_<Tile>_<Variant>_<NN>[_Face|_Top] --preview <scratchpad dir> [--wax-min-lum 150]
```
It reads the original images every time (re-runs don't stack) and writes D, H, N, R, AO next to
them. What it does:
- lifts the albedo black point to 18;
- builds a tiling normal map from the height map;
- makes roughness matte stone (0.75–0.9), with glossy dried blood (~0.35), wax (~0.45) and worn
  high stones (~0.65) so candlelight glints.

**Look at the preview** with Read. Left is a 2×2 tiling check. Right shows masks (red = blood,
green = wax, blue = worn) over roughness. Check the numbers:
- albedo mean luminance ~40–80 for dark stone;
- seams under ~2.5× the neighbour diff (a mortar line on the edge can push it higher; trust the
  2×2 check).

If the green mask covers pale stones or grit instead of small cream drips, raise
`--wax-min-lum` (Cathedral wall top uses 150). Sample real pixel colours before changing thresholds.

## 3. Import into Unreal

The editor must be **closed** (`tasklist | grep -i UnrealEditor`); ask the user to close it.
Use **Bash**, not PowerShell (PowerShell mangles the `-script=` argument):
```
"/c/Users/sebsz/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  "C:/Users/sebsz/source/repos/Grimvault/GrimVault/GrimVault.uproject" -run=pythonscript \
  "-script=C:/Users/sebsz/source/repos/Grimvault/GrimVault/.claude/skills/tile-texture/scripts/ue_build_tile.py --kind floor|wall --theme <Theme> --tile <Tile> --variant <Variant> [--index NN] [--rebuild]" \
  -unattended -nosplash -nop4 -stdout -FullStdOutLogOutput 2>&1 | grep -E "TILE_BUILD_OK|LogPython: Error|Success -"
```
- It re-imports the textures with correct sRGB and compression, and sets `never_stream`.
- It creates the master and the instance only if missing, and points the instance at the set.
  Existing instance tuning is kept.
- `--rebuild` recreates the master (resets master defaults only).
- `--tint R,G,B` sets the instance's `Color`; for walls, `--face-tint` / `--top-tint` set
  `FaceTint` / `TopTint`. If you leave one out, the instance keeps its current value.
- `.uasset` files are LFS `lockable`, and with no remote `git lfs lock` can't run, so they check
  out read-only and saves fail with "Cannot remove … as it is read only". First run
  `chmod u+w` on the assets you rebuild.
- Script output reaches stdout only via `log_warning` plus `-FullStdOutLogOutput`.
- The commandlet **does not compile shaders**: `get_statistics` returns 0 even for working
  materials. Custom-node HLSL errors only show when the user opens the editor, so ask them to
  check the material or look in `Saved/Logs/GrimVault.log` for `LogShaderCompilers`/`LogMaterial`.

Masters:
- Both build the pixel normal in **world space** (`tangent_space_normal` off), because cube
  tangents don't match world mapping. Both have `RoughnessScale` and a `Color` tint (white = no tint).
- **Floor:** world XY UVs (`TextureWorldSize` 600 = 3×3 tiles) plus parallax occlusion from the
  height map (`HeightRatio` 0.04, `MinSteps`/`MaxSteps`).
- **Wall:** a face texture on the sides (`FaceWorldSize` 400, world XZ or YZ by face direction,
  courses continuous across pieces) and a top texture on the caps (`TopWorldSize` 300). No parallax.
  `FaceTint` (0.90, 0.92, 1.00) and `TopTint` (0.35, 0.38, 0.48) keep faces mid and cool and tops
  dark and cold, so walls and enclosed solid areas recede against the warm floor.

## 4. Hook into the level

In `GrimVault/Dungeon/mapping.json` set the tile's `"material"` to
`/Game/Dungeon/<Theme>/<Tile>/Materials/MI_<Theme>_<Tile>_<Variant>.MI_<Theme>_<Tile>_<Variant>`
and **remove `"color"`**, which would tint the texture. Keep the wall's `"thin"` block. In game,
press **R** to reload the level. Shaders compile for a while on first open.

To commit (only when the user asks), add the source images, the generated `T_*.png`, the new
`Content/Dungeon/...` assets and `mapping.json`. Images and `.uasset` files go to Git LFS
automatically.

One tile name maps to one material, so mixing variants per cell needs loader support
(`DungeonGenerator/unreal/DungeonLoader`), which doesn't exist yet.

## Doors

The door is an actor (`Source/GrimVault/GrimVaultDoor`), not a tile mesh. Its art lives in
`Dungeon/Art/<Theme>/Door/`, built from three images: the closed double door (both leaves in one
image, cropped to the wood, with no frame), the lintel block, and a tiling edge-grain texture. Each image also has
a height map. Crop backgrounds or margins off first (keep the crops in the scratchpad), then run
`make_pbr.py` with the names `T_<Theme>_Door_Plain_01_{Leaf,Lintel,Edge}`. If a height map
doesn't match its image (different framing or plank count), leave out `--height` and use a lower
`--normal-strength` (3). Cathedral's leaf set was made that way. Import with:
```
... -script=.../scripts/ue_build_door.py --theme <Theme> [--rebuild]
```
This creates `M_<Theme>_Door` (mesh UVs; ±Y faces get the Front texture and the other faces get
the Side texture) plus `MI_<Theme>_Door_LeafLeft`/`_LeafRight` (UOffset 0 / 0.5 of the shared door
image) and `_Lintel` (wall Top texture on its top). In `mapping.json`, the `door` entry is a floor
slab with `"actor": "/Script/GrimVault.GrimVaultDoor"`.

## Torch fire

`torch` tiles are walls with an `AGrimVaultTorch` actor (`Source/GrimVault/GrimVaultTorch`). The flame
is camera-facing cards (no particles), so nothing needs setting by hand. FX assets live in
`/Game/Dungeon/FX`; build them with (same commandlet as above):
```
... -script=.../scripts/ue_build_fire.py [--flipbook Dungeon/Art/FX/T_TorchFlame_Flipbook.png] [--frames 4]
```
- Source sheet: `Dungeon/Art/FX/`, a frames × frames grid (default 4×4) on pure black, read left to
  right, top to bottom, each flame centred with its base near the bottom of its cell. Convert a JPEG to
  PNG with the black point lifted to ~6 first, or JPEG noise shows as a grey square under additive blending.
- `T_TorchFlame_Flipbook`: sRGB, Effects group, `never_stream`.
- `M_TorchFlame`: unlit, additive. Plays the sheet with `Time` × `FPS` (14), cross-fading frames,
  offset by the per-torch `Phase`; × `EmissiveBoost` × `Brightness` (driven by the light flicker), with a
  15 uu depth fade where it meets walls. `M_TorchGlow`: radial halo, `Color` × `GlowStrength` × `Brightness`.
  Both are rebuilt on every run; the actor sets the parameters per torch.
- Tuning is on the actor (`FlameSize` 90, `FlameBoost` 1.3, `GlowSize` 110, `Intensity` 40 cd, `LightOut` 70).
  `FlameBoost` above ~2 clips the flame to a white blob; the light closer than ~70 uu to the wall face
  blows the wall out.
- To check the look without Play: open the editor with
  `-ExecCmds="py <script>"` (not `-ExecutePythonScript`, which quits at once), find torches with
  `GameplayStatics.get_all_actors_of_class` (the editor actor list skips the loader's transient actors),
  set the viewport with `UnrealEditorSubsystem.set_level_viewport_camera_info` (pitch -55, yaw 45,
  1600 uu back, like the game camera), wait ~80 s for shaders, then `AutomationLibrary.take_high_res_screenshot`.
  From Git Bash, prefix with `MSYS_NO_PATHCONV=1` so `/Game/Maps/Dungeon` is not rewritten.

## Known problems

| Symptom | Cause / fix |
|---|---|
| Grey checker tile | Material lacks `used_with_instanced_static_meshes` (log: "missing usage flag InstancedStaticMeshes"). The build script sets it; any hand-made tile material needs it too. |
| Tiles blurry on first Play, sharp after zooming in or on later plays | Texture streaming: world-aligned UVs fool the streamer's mesh-UV estimate, and tiles spawn at runtime. The build script sets `never_stream` on every tile texture; textures added by hand need it too. |
| Floor looks like fine gravel | Texture squeezed into one 2 m tile. Use world-aligned UVs and raise `TextureWorldSize`. |
| Walls blend into the floor | Hue and value contrast. The source albedos are all grey, ~60 luminance. Cathedral uses a warm, lighter floor (`Color` (0.95, 0.78, 0.60)), cool mid faces (`FaceTint` (0.90, 0.92, 1.00)) and dark cold tops (`TopTint` (0.35, 0.38, 0.48)). Light tops make solid areas look like raised floor. |
| Floor looks flat | Raise `HeightRatio` (0.06–0.1). It is relatively weaker when `TextureWorldSize` is large. |
| Gaps look like they float above the stones as the camera moves | Floor parallax direction doesn't match the cube's tangents. Flip V in the `WorldXY_UV` custom node (`float2(P.x, -P.y)`) and the normal's `-T.y`. |
| Lighting on bumps looks inverted on some wall sides | Check the sign conventions in the `WallNormalWS` custom node. |
| Stones on some wall pieces look shifted | The pieces are world-aligned, so they should be seamless. If not, the loader moved the boxes off the grid. |
| `MP_PIXEL_DEPTH_OFFSET` AttributeError | Not exposed to Python. Pixel depth offset can only be wired by hand in the material editor. |
| Where to look | `GrimVault/Saved/Logs/GrimVault.log`: grep `LogMaterial`, `LogShaderCompilers`, `LogDungeonLoader`. |
