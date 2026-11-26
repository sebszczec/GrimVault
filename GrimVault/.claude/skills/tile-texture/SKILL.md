---
name: tile-texture
description: Create and install dungeon tile textures (floors and walls) and wall decals (blood symbols) for GrimVault. Covers writing an AI image prompt (Nano Banana / Gemini), turning generated colour + height images into PBR sets, importing them into Unreal with world-aligned materials, and hooking them into Content/Dungeon/Data/mapping.json. Use when the user asks for floor or wall art, a texture prompt, a new variant or theme, or says a tile looks wrong in game (missing, checkered, too small, flat, wrong lighting).
---

# Tile textures (floor, wall)

Dungeon tiles are placeholder meshes listed in `GrimVault/Content/Dungeon/Data/mapping.json`. A cell is
200×200 uu.
- **Floor:** `/Engine/BasicShapes/Cube` scaled to one cell.
- **Wall:** a "thin" wall, i.e. a 40×40 centre post plus 100 uu arms towards neighbouring walls,
  500 uu tall (mapping `thin.height`; the 2x hero is about 380 uu) (`DungeonLevelActor::AddThinWall`). With `"solid": true` in the `thin` block, areas the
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
  height map (`HeightRatio` 0.04, `MinSteps`/`MaxSteps`). Blend mode Masked: the opacity mask cuts the
  stairs-down shaft's rectangular hole (`/Game/Dungeon/MPC_Dungeon`, `PitHole`; see Prop models). The script creates the MPC if missing.
- **Wall:** a face texture on the sides (`FaceWorldSize` 400, world XZ or YZ by face direction,
  courses continuous across pieces) and a top texture on the caps (`TopWorldSize` 300). No parallax.
  `FaceTint` (0.95, 1.00, 1.12) and `TopTint` (0.06, 0.065, 0.09) keep faces pale and cool and tops
  near black (blue-black under the cold sky), so walls and enclosed solid areas read apart from the floor.

## 4. Hook into the level

In `GrimVault/Content/Dungeon/Data/mapping.json` set the tile's `"material"` to
`/Game/Dungeon/<Theme>/<Tile>/Materials/MI_<Theme>_<Tile>_<Variant>.MI_<Theme>_<Tile>_<Variant>`
and **remove `"color"`**, which would tint the texture. Keep the wall's `"thin"` block. In game,
press **R** to reload the level. Shaders compile for a while on first open.

To commit (only when the user asks), add the source images, the generated `T_*.png`, the new
`Content/Dungeon/...` assets and `mapping.json`. Images and `.uasset` files go to Git LFS
automatically.

One tile name maps to one material, so mixing variants per cell needs loader support
(`GrimVault/Plugins/DungeonLoader`), which doesn't exist yet.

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
and smoke are Niagara particle systems, built by script, so nothing needs setting by hand. FX assets
live in `/Game/Dungeon/FX`; build them with (same commandlet as above, GrimVault module built first):
```
... -script=.../scripts/ue_build_fire.py [--fire-sheet Dungeon/Art/FX/T_FirePuffs.png] [--smoke-sheet Dungeon/Art/FX/T_SmokePuffs.png] [--frames 4] [--scale 2]
```
- `NS_TorchFire` (additive puffs rising in a narrow cone, yellow → orange → red) and `NS_TorchSmoke`
  (a few grey translucent puffs drifting up and off the wall) are lightweight (stateless) emitters
  copied from Niagara's `FountainLightweight` template. Python cannot reach their settings, so the
  script writes them as text through `unreal.GrimVaultEditorTools`; every module it does not list is
  switched off. Tune spawn rate, lifetime, size, speed and the colour curve in `build_fire` / `build_smoke`
  and rerun. An existing system is updated in place, so a property removed from the script keeps its
  old value until the asset is deleted.
- Puff sheets: `Dungeon/Art/FX/T_FirePuffs.png` and `T_SmokePuffs.png`, a frames × frames grid of white
  shapes on pure black (brightness = density; the particle colours it). Each particle shows a random
  cell. Imported linear, `TC_GRAYSCALE`, Effects group, `never_stream`, and sampled as Linear Grayscale
  (plain Grayscale fails to compile and the sprites turn into grey checker squares). With no file the
  material uses a procedural noise puff. The current sheets are generated placeholders.
- `M_TorchGlow`: radial halo, `Color` × `GlowStrength` × `Brightness` (driven by the light flicker).
- `--scale` (default 2) multiplies every length of the systems (sizes, speeds, forces, bounds), not the lifetimes; keep it equal to `AGrimVaultTorch::Scale`, which scales the sconce and the glow.
- Light tuning is on the actor (`GlowSize` 110 × `Scale`, `Intensity` 90 cd at 330 + 60 uu up, `LightOut` 70). The light closer than
  ~70 uu to the wall face blows the wall out. Fire colours much above ~3 add up to a white blob.
- `.uasset` files are LFS "lockable", so git leaves them read-only; the script clears that flag on the
  FX folder before saving.
- To check the look without Play: open the editor with
  `-ExecCmds="py <script>"` (not `-ExecutePythonScript`, which quits at once), find torches with
  `GameplayStatics.get_all_actors_of_class` (the editor actor list skips the loader's transient actors),
  set the viewport with `UnrealEditorSubsystem.set_level_viewport_camera_info` (pitch -55, yaw 45,
  1600 uu back, like the game camera; pitch -12, 260 uu back for a close-up of the flame), wait ~80 s
  for shaders, then `AutomationLibrary.take_high_res_screenshot`. It captures on a later frame, so wait a few
  ticks before moving the camera for the next shot, or the image shows the next view. Particles run in the editor viewport.
  From Git Bash, prefix with `MSYS_NO_PATHCONV=1` so `/Game/Maps/Dungeon` is not rewritten.

## Sword lightning

`DA_Sword_01` crackles with lightning while it swings. `AGrimVaultCharacter::EquipWeapon` creates one `UNiagaraComponent` per
`AttackEffects` entry at the centre of the sword mesh's bounds (inside `Weapon`, so at the hero's 2x scale), and moves
`WeaponLight` there. `SetAttackEffects` starts them when the attack montage starts and stops them when it blends out; `Tick`
fades the light in (0.05 s) and out (0.2 s) and makes it jitter with sudden flashes (no shadows, 450 uu radius, channel 0).
```
... -script=.../scripts/ue_build_lightning.py [--sword 1] [--sheet Dungeon/Art/Weapons/FX/T_LightningArcs.png] [--frames 4] [--light 30] [--color 0.45,0.7,1.0]
```
- Builds `/Game/Characters/Weapons/FX`: `NS_SwordLightning` (70 arcs/s living 0.05–0.11 s, 30–65 uu, random rotation, in a box
  sized from `SM_Sword_NN`, each a random cell of the arc sheet), `NS_SwordSparks` (35/s tiny dots thrown from the blade centre, drag 6), `M_LightningArc`, `M_ElectricSpark`,
  and sets the sword's `AttackEffects` / `AttackLightIntensity` / `AttackLightColor`. Particle colour = `--color` x 5 (arcs) / x 8 (sparks).
- Lightweight emitters simulate in the component's space, so positions and speeds are in sword-mesh units (x2 on screen);
  sprite sizes are world units.
- Arc sheet: a frames x frames grid of white bolts on pure black, imported like the fire sheets. The current one is a
  Nano Banana JPEG (`T_LightningArcs.jfif`, 2048) turned into `T_LightningArcs.png` at 1024 (256 px cells are plenty for
  arcs this small on screen; ~1.3 MB in memory) with black under 10 crushed (JPEG noise). Its arcs show one random cell
  each with no blending into the next (`bSubImageBlend` off, ParticleSubUV `blend` off), so one texture read per pixel.
  The sheet is required. A procedural shader bolt (tens of ALU ops per pixel) was compared with it and dropped.
- `AttackEffects` are **soft** references. The hero loads the `DA_Sword_NN` in its constructor, and
  whatever they hard-reference is loaded at startup and stays rooted, so the script would crash (`Assertion failed:
  !IsRooted()`) when rebuilding those materials. If that happens anyway, delete `Content/Characters/Weapons/FX/*.uasset`
  (all generated) and rerun.
- Shared helpers for the FX scripts (materials, distribution text, `build_system`) live in `scripts/fx_niagara.py`.

## Sword frost

`DA_Sword_02` (equipped with key `2`) coats the blade in hoarfrost, freezing mist, and diamond-dust glints while swinging, with a cool icy point light (`AttackLightFlicker` 0.15 for a steady shimmer instead of electric jitter).
```
... -script=.../scripts/ue_build_frost.py [--sword 2] [--crystal-sheet Dungeon/Art/Weapons/FX/T_FrostCrystals.png] [--mist-sheet Dungeon/Art/Weapons/FX/T_SmokePuffs.png] [--frames 4] [--light 25] [--flicker 0.15] [--color 0.55,0.88,1.0]
```
- Builds `/Game/Characters/Weapons/FX`: `NS_SwordFrostMist` (35/s translucent freezing vapor puffs from `T_FrostMist`), `NS_SwordFrostCrystals` (55/s additive hoarfrost clusters from `T_FrostCrystals`, random cell with no blending), `NS_SwordFrostGlints` (40/s diamond-dust star flecks), `M_FrostMist`, `M_FrostCrystal`, `M_FrostGlint`, and updates `DA_Sword_02`.

## Sword fire

`DA_Sword_03` (equipped with key `3`) wraps the blade in curling flames, hot embers, and light soot smoke while swinging, with a warm flickering point light (`AttackLightFlicker` 0.55).
```
... -script=.../scripts/ue_build_fire_sword.py [--sword 3] [--flame-sheet Dungeon/Art/Weapons/FX/T_SwordFlames.png] [--smoke-sheet Dungeon/Art/FX/T_SmokePuffs.png] [--frames 4] [--light 35] [--flicker 0.55] [--color 1.0,0.42,0.12]
```
- Builds `/Game/Characters/Weapons/FX`: `NS_SwordFireSmoke` (25/s translucent smoke puffs from `T_SwordSmoke`), `NS_SwordFlames` (75/s additive flame tongues from `T_SwordFlames`, random cell with no blending), `NS_SwordEmbers` (45/s hot cinders), `M_SwordFireSmoke`, `M_SwordFlame`, `M_SwordEmber`, and updates `DA_Sword_03`.

## Wall decals (blood symbols)

Symbols painted on walls are deferred decals that the loader places, not part of the wall texture. Source:
`Dungeon/Art/<Theme>/<Name>/` (no spaces in the folder name: the commandlet splits `-script=` arguments on them),
holding one 2K Nano Banana sheet: a 3×3 grid of symbols in dried blood on **flat pure white** (the generator
cannot output alpha, so white becomes transparent), each symbol well inside its cell, plus a matching height map
(paper black, crust white). Cathedral's is `WallSymbols`.
```
python -I .claude/skills/tile-texture/scripts/make_decal.py --colour "<sheet>" --height "<height>" \
  --name T_<Theme>_<Name> --preview <scratchpad dir>
... -script=.../scripts/ue_build_decal.py --theme <Theme> --name <Name> [--frames 3] [--tint R,G,B] [--rebuild]
```
- `make_decal.py` writes `_D` (RGBA, alpha from how far the darkest channel is below white), `_N` and `_H`. Each
  frame's height is normalised on its own. `--thicken` (5 px) widens the strokes and the alpha is hard-edged: the game
  camera sees wall faces at a grazing angle (55° down, 45° to the wall), so a 200 uu symbol is only ~40–90 px on
  screen, and thin dry-brush strokes or semi-transparent haze turn into a stain. The import sharpens mips (`TMGS_SHARPEN4`). Check its `edge` numbers (a frame whose symbol touches its cell gets cut
  off) and the preview (decal over grey stone, normal map).
- `M_<Theme>_<Name>` is a translucent deferred decal: `Frame` (0 = top left, row by row), `Mirror`, `Opacity`,
  `Color`, `RoughnessThin`/`RoughnessThick` (lerped by height, so thick crust glints). Cathedral's instance has
  `Color` (1.2, 0.6, 0.6), which pulls the brownish paint towards Dried Blood `#5A0E0E`.
- Placement is the wall mapping entry's `"decals"` block (`DungeonLevelActor.h`): `chance` per eligible face (a
  full-length wall face in front of a walkable cell), `size`/`height` ranges (Cathedral: 170–200 uu, centre 230–270 on the 500 uu wall), `spacing` between decals, `clear`
  cells around torches and stairs, `seed`. Each decal is a `UDecalComponent` on the dungeon actor with its own
  dynamic instance (random frame, mirror, opacity, ±12° tilt), with `FadeScreenSize` 0 so the high camera does not fade it.
  Decal UVs run U along the decal's local Z and V along local Y, so the loader points X into the wall, Z to the
  viewer's right and Y down; flip that and the drips run up. `LogDungeonLoader` reports `Placed N "wall" decals`.

## Floor decal at the start (blood "RUN!!")

One big single-frame decal on the floor under `player_start`. Sources in `Dungeon/Art/Cathedral/FloorBlood/`: five Nano Banana
images on white, each with an `<n>h` height map (1 "RUN!!", 2 hand sheet, 3 pool, 4 3×3 splatters, 5 drag trail).
`compose_floor_blood.py` cuts and lays them out (the `LAYOUT` table: crop, centre, width, rotation in a 2048 canvas; the
image top faces away from the camera) into `floor_blood_composite.png` + `_h`, then:
```
python -I .claude/skills/tile-texture/scripts/compose_floor_blood.py --src Dungeon/Art/Cathedral/FloorBlood --out Dungeon/Art/Cathedral/FloorBlood
python -I .claude/skills/tile-texture/scripts/make_decal.py --colour Dungeon/Art/Cathedral/FloorBlood/floor_blood_composite.png \
  --height Dungeon/Art/Cathedral/FloorBlood/floor_blood_composite_h.png --name T_Cathedral_FloorBlood --frames 1 --thicken 2 --preview <scratchpad>
... -script=.../scripts/ue_build_decal.py --theme Cathedral --name FloorBlood --frames 1 --tint 0.75,0.45,0.45
```
- Mapping: `"player_start": { "decal": { "material": ".../MI_Cathedral_FloorBlood...", "size": [450, 450], "yaw": 45 } }`
  (yaw 45 = picture top away from the game camera, so the text reads upright). The loader projects it from a 20 uu thick box.
- The marker sits on the up stairs, so on Play (and R) `AGrimVaultGameModeBase::PlaceStartDecal` moves the decal: within
  `StartDecalSearch` (700 uu) of the spawn it picks the spot where most of 7×7 sample points are on walkable floor, outside
  stairs footprints, not behind the hero, and have a clear line trace (Visibility) towards the camera, i.e. no wall,
  stairs or door covers them; ties go to the spot whose `StartDecalAnchor` (picture 0.5, 0.75) is nearest the spawn. The
  log line `Start decal: N of 49 sample points visible` reports it. In the editor (no Play) the decal shows under the stairs.
- The hero's `Body` does not receive decals. Under torchlight the fresh red turns pink; the instance `Color` darkens it.

## Prop models (torch, stairs up and down)

Props are Meshy models: a reference image (text-to-image, approved by the user) → image-to-3d with smart
topology (`meshy-t2`, PBR 2K) → Blender (global `blender` skill) → `ue_build_prop.py`. Each lives in
`Dungeon/Art/<Theme>/<Prop>/`: the Meshy job in `meshy_output/` (reference image, raw GLB and its `meta.json`
task trail), then `SM_<Theme>_<Prop>.fbx` and `T_<Theme>_<Prop>_{D,N,MR}.png`. In Unreal they are
`/Game/Dungeon/<Theme>/<Prop>/SM_<Theme>_<Prop>` with `MI_<Theme>_<Prop>`.

FBX rules (the Blender step bakes these in; measure the GLB first, Meshy normalizes it to 1 m tall):
- Z up, metres, LOD group `SM_..._LOD0/1/2` (each half the previous), lightmap UVs in channel 1.
- `ue_build_prop.py` imports every prop as **Nanite**, so the LOD group is only a fallback. A non-Nanite prop
  switches LODs as the camera moves away, and its torch shadows (virtual shadow maps) jump with the changed outline.
  Nanite needs opaque materials; a translucent or masked prop would need its own path.
- `MR` is glTF metallic-roughness (G roughness, B metallic); the normal map is OpenGL, so the import flips green.
- No `UCX_` meshes: they are not matched inside a LOD-group FBX. Use `--collision capsule|box` instead.
- Meshy sometimes bakes the reference image's perspective into the mesh (a tilted slab, a parallelogram
  outline). Rotating cannot fix that; shear instead (z by x/y, then y by x), scale X and Y separately, and check
  from above against a bright background for gaps.
- Meshy meshes are hollow and open underneath, so find openings by casting rays from *above*.
- A prop wider than its cell sits on the neighbours' floor tiles. Where it must go *below* the floor (the pit's
  shaft), the floor master masks out a rectangle: `MPC_Dungeon.PitHole` = (x, y, half x, half y), written by
  `AGrimVaultPit` (`HoleCentre`/`HoleExtent` in the model's space). Size 0 means no hole.
- Blender's `prep_for_unreal.py --keep-z` keeps a model that reaches below the floor at its heights. It
  recalculates normals outwards, so an added open box would end up facing away from its inside; StairsDown's
  shaft is a closed cup (10 cm walls) for that reason.
- `--emissive N` makes saturated red texels glow (EmissiveStrength on the instance); Meshy has no emissive map.

| Prop | Pivot and facing | Size | Used by |
|---|---|---|---|
| `Torch` | flame base (basket centre); +X away from the wall; the plate's back 25 uu behind at scale 1 (`FlameOut` 70 = wall half-thickness 20 + 25 × `Scale` 2) | 67 uu tall, 3041/1519/759 tris, no collision | `AGrimVaultTorch::Bracket` at the flame anchor, scaled by `Scale` (2); `FireLift` (14 uu × `Scale`) raises the fire over the basket, since flame sprites spawn centred |
| `StairsUp` | base centre on the floor; straight flight climbing towards -X, bottom step towards +X (Meshy built it climbing +X, so the Blender step turns it 180°). The actor turns the mesh by `MeshYaw` (-90: bottom step a quarter turn counter-clockwise from the actor's X) | base 520×520 uu (2.6 cells), 387 uu tall, 8043/4020/2010 tris, `--collision box`; the pathfinder blocks every cell whose centre is under the bounds, and the start cell is the first one along the bottom step's direction whose centre is `FootClearance` (50 uu) past them | `AGrimVaultStairs` (mapping `"stairs_up": {"as": "floor", "actor": ...}`) |
| `StairsDown` | like `StairsUp` (base centre on the floor, entrance towards +X; Meshy built it with the entrance at -Y, so the Blender step turns it +90°), plus a shaft under the pit's opening: inside 178×224 uu centred at (-17, 2), 250 uu deep, material slot `Shaft` | StairsUp's box: 520×520 uu, 387 uu tall (X/Y/Z scaled separately from Meshy's 0.67×1×0.64); 8000/3999/1999 tris; `--collision box --emissive 0 --slot-material Shaft=/Game/Dungeon/Cathedral/Wall/Materials/MI_Cathedral_Wall_Plain.MI_Cathedral_Wall_Plain` (world-aligned brick) | `AGrimVaultPit`, a subclass of `AGrimVaultStairs` (mapping `"stairs_down": {"as": "floor", "actor": ...}`): same placement and blocking, plus the floor hole; no light in the pit (kept dark on purpose) |

Import (editor closed, same commandlet as above):
```
... -script=.../scripts/ue_build_prop.py --theme <Theme> --prop <Prop> [--collision capsule] [--collision-radius R] [--rebuild]
```
It prints `PROP_BUILD_OK ... nanite=True lod_tris=[...] collision=...` with the bounds in uu (it fails if Nanite did not turn on). For a Nanite mesh the first `lod_tris` entry is the
reduced fallback mesh (StairsUp 4823 instead of 8043), not what Nanite renders; the table below lists the FBX counts. It always rewrites the
collision (none unless `--collision`; every shape array is written, so an old shape cannot survive), through `unreal.GrimVaultEditorTools`, because
`EditorStaticMeshLibrary` collision calls do nothing in the commandlet. The master has `Color`,
`MetallicScale` and `RoughnessScale`; tune them on the instance (kept on re-import).

## Known problems

| Symptom | Cause / fix |
|---|---|
| Grey checker tile | Material lacks `used_with_instanced_static_meshes` (log: "missing usage flag InstancedStaticMeshes"). The build script sets it; any hand-made tile material needs it too. |
| Tiles blurry on first Play, sharp after zooming in or on later plays | Texture streaming: world-aligned UVs fool the streamer's mesh-UV estimate, and tiles spawn at runtime. The build script sets `never_stream` on every tile texture; textures added by hand need it too. |
| Floor looks like fine gravel | Texture squeezed into one 2 m tile. Use world-aligned UVs and raise `TextureWorldSize`. |
| Walls blend into the floor | Hue and value contrast. The source albedos are all grey, ~60 luminance. Cathedral uses three value steps: a dark, nearly neutral floor (`Color` (0.55, 0.50, 0.47)), pale cool faces (`FaceTint` (0.95, 1.00, 1.12)) and near-black tops (`TopTint` (0.06, 0.065, 0.09)). The warmth comes from the torch light, not the floor tint; a warm floor under amber light turns the same orange as the lit faces. Light tops make solid areas look like raised floor. Check with a Play screenshot and sample pixels: unlit floor ≈ RGB 14, tops ≈ 5, lit faces clearly above the floor next to them. |
| Shadows on a prop (stairs, torch) jump when the camera is far from it | The mesh is not Nanite and switches LODs. Re-run `ue_build_prop.py` for it (it turns Nanite on); check `nanite=True` in `PROP_BUILD_OK`. |
| Floor looks flat | Raise `HeightRatio` (0.06–0.1). It is relatively weaker when `TextureWorldSize` is large. |
| Gaps look like they float above the stones as the camera moves | Floor parallax direction doesn't match the cube's tangents. Flip V in the `WorldXY_UV` custom node (`float2(P.x, -P.y)`) and the normal's `-T.y`. |
| Lighting on bumps looks inverted on some wall sides | Check the sign conventions in the `WallNormalWS` custom node. |
| Stones on some wall pieces look shifted | The pieces are world-aligned, so they should be seamless. If not, the loader moved the boxes off the grid. |
| `MP_PIXEL_DEPTH_OFFSET` AttributeError | Not exposed to Python. Pixel depth offset can only be wired by hand in the material editor. |
| Where to look | `GrimVault/Saved/Logs/GrimVault.log`: grep `LogMaterial`, `LogShaderCompilers`, `LogDungeonLoader`. |
