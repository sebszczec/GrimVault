---
name: build-game
description: Build and check the GrimVault Unreal (UE 5.8) game: compile the C++ (game module plus the DungeonLoader plugin), run headless editor Python scripts, and read the editor log. Use after changing anything in GrimVault/Source or DungeonGenerator/unreal/DungeonLoader, when the user asks to build, compile or check the game, or when something in Play looks wrong and the log is needed.
---

# Build and check GrimVault

The git repository root is `Grimvault/`, holding `GrimVault/` (this Unreal project) and
`DungeonGenerator/` (the level generator, which has its own `verify-project` skill). The game
loads the generator's `DungeonLoader` plugin through `AdditionalPluginDirectories`, so building
the game also compiles the plugin.

## Code map (`GrimVault/Source/GrimVault/`)

| File | What it owns |
|---|---|
| `GrimVaultCharacter` | Hero: the undead knight `SK_Knight` (drawn at 2× scale, `BodyScale`; capsule 84 × 192) with a sword in the `weapon_r` socket (1/2/3 switch, right mouse plays only the second attack; see the character skill, which also covers `GrimVaultHeroAnimInstance` and `GrimVaultWeaponData`); isometric camera on a spring arm (55° down, 45° yaw); input actions created in code (no input assets); the hero carries no light |
| `GrimVaultGameModeBase` | Spawns lighting (sun, sky light, unbound post-process with **manual exposure**, bias 0), the `ADungeonLevelActor` from `Dungeon/*.level.json` + `Dungeon/mapping.json`, and the player start. The startup map `/Game/Maps/Dungeon` already holds the dungeon actor and these lights (so the level shows in the editor; click **Rebuild** on the actor after editing the JSON); the game mode reuses them, rebuilds the dungeon on Play, and spawns them only in maps without them. `R` in game rebuilds the dungeon. |
| `GrimVaultHUD` | Canvas HUD (no widget assets), set as `HUDClass` by the game mode: FPS top-left (refreshed 4×/s; amber under 60, red under 30) and a 260 px minimap top-right (scaled from 1080p). The minimap shows only cells within `RevealRadius` (6) of where the hero has been, resets when `ADungeonLevelActor::GetBuildVersion()` changes (R), turns with the camera yaw (screen up = map up, drawn as one triangle list) and scales the level to fit, and marks torches (from the `GrimVaultTorch` actors, since the grid reports them as walls) and the hero (pulsing dot). There is no on-screen help text |
| `GrimVaultPlayerController` | Click / hold to move along a path; right click attacks towards the cursor (queued from mid-swing, repeated while held) |
| `GrimVaultDoor` | Double door spawned on every `door` tile through the mapping's `"actor"` field: wall-material jambs filling the 360 uu gap between the neighbouring wall posts around a 260 × 400 uu opening (sized for the 2× hero), a lintel over the 500 uu walls, and two leaves on hinges. A trigger (±220 uu along the passage) swings them away from the first pawn and closes them when no pawn is left. Pieces are engine cubes; materials come from `/Game/Dungeon/Cathedral/Door` (see the tile-texture skill). Door actors are transient; the dungeon actor rebuilds itself once when the map opens in the editor, so they show without clicking **Rebuild** |
| `GrimVaultTorch` | Fire on every `torch` tile (mapping `"as": "wall"` builds the wall; `"actor"` adds this). X axis points at the floor. `FlameAnchor` 70 uu out from the wall centre line, 330 uu up, everything at `Scale` 2 (sconce, glow, fire offsets; the Niagara systems are built at the same size), holding two Niagara particle systems (`Fire` playing `NS_TorchFire`, `Smoke` playing `NS_TorchSmoke` 55 × Scale higher), a soft `Glow` card (`M_TorchGlow`), the `Bracket` sconce mesh (`SM_Cathedral_Torch`, pivot at the flame base, so no offset), and a `Light` (2000 K, 90 cd, 750 uu radius, 70 uu in front of the flame and 60 above, shadows plus contact shadows) whose flicker in Tick also drives the glow's `Brightness`. `GrimVaultEditorTools` gives editor Python read/write access to protected properties as text (used to set up the Niagara systems). Assets: see the tile-texture skill, "Torch fire" |
| `GrimVaultStairs` | Spiral stairs on the `stairs_up` tile (mapping `"as": "floor"` lays the floor; `"actor"` adds this). The loader turns its X axis to the first walkable side; the bottom step faces it. Mesh `SM_Cathedral_StairsUp` with capsule collision. Because the grid reports the tile as `floor`, code finds the stairs through this actor: the game mode starts the player one cell along its X axis (the start marker is on the stairs), the pathfinder blocks its cell, and the HUD draws it green |
| `GrimVaultPit` | Stairs down on the `stairs_down` tile (mapping `"as": "floor"` plus `"actor"`). A subclass of `AGrimVaultStairs`, so it is placed, turned and blocked the same way, with `SM_Cathedral_StairsDown` (a pit between balustrades, its shaft 250 uu below the floor). The pit has no light of its own (kept dark on purpose). The floor tiles would cover the shaft, so it writes `PitHole` (a rectangle) to `MPC_Dungeon` and the floor material masks it out. The HUD draws it red |
| `DungeonPathfinder` | A* on the dungeon tile grid (cells under `AGrimVaultStairs` footprints, the pit included, blocked) (8 directions, no cutting past wall corners), so click-to-move needs no NavMesh |

`ApplyLighting` then sets every sun to 4 lux and every sky light to 1.5, both cold Crypt Blue (`AmbientColor` (0.42, 0.52, 0.85)) with no shadows, also the ones saved in the map, so torches give the warm light and the shadows. It also sets up the unbound post-process volume (spawning one if the map has none): manual exposure, saturation 0.85 and vignette 0.6.

Cathedral mood: warm amber pools in cold blue-black darkness. Unlit floor must stay a dim, visible grey (about RGB 14 in a shot), darker than lit wall faces and lighter than the near-black wall tops. Lighting is balanced around that dim blue sun with fixed exposure: torches are about 10 lux at 2 m. If you add or change lights,
compare their lux at the distance that matters (point light: candela / metres²) with the sun,
instead of guessing.

## Compile

The editor must be **closed**; with it open, Live Coding blocks the build. Check with
`tasklist | grep -i UnrealEditor` and ask the user to close it. Run from **Bash**:
```
"/c/Users/sebsz/Epic Games/UE_5.8/Engine/Build/BatchFiles/Build.bat" GrimVaultEditor Win64 Development \
  "-Project=C:/Users/sebsz/source/repos/Grimvault/GrimVault/GrimVault.uproject" -WaitMutex -NoHotReloadFromIDE 2>&1 | tail -15
```
Success ends with `Result: Succeeded`. On failure, quote the first `error C…` with file and line.
Compiling proves nothing about behaviour; say that the user needs to press Play to check it.

## Headless editor scripts

For asset work (imports, materials, checks), run Python inside the editor without opening it:
```
"/c/Users/sebsz/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  "C:/Users/sebsz/source/repos/Grimvault/GrimVault/GrimVault.uproject" -run=pythonscript \
  "-script=<absolute path to script.py> <args>" -unattended -nosplash -nop4 -stdout -FullStdOutLogOutput
```
- Use Bash. PowerShell mangles the `-script=` argument ("Brak argumentu na liście parametrów").
- Arguments after the script path arrive in `sys.argv[1:]`.
- Only `unreal.log_warning` lines reliably reach stdout; grep for a marker you print.
- The editor must be closed when the script saves assets.
- It does **not** compile shaders, so material HLSL errors only appear when the editor opens.
- Keep throwaway scripts in the session scratchpad, not in the repo.
- To see the game with its HUD: open the full editor with `-ExecCmds="py <script>"` (prefix `MSYS_NO_PATHCONV=1`
  in Bash). The script registers a slate tick callback: `LevelEditorSubsystem.editor_request_begin_play()`, wait
  ~60 s for shaders, run `shot showui` in the PIE world, then `quit_editor()`. The PNG lands in
  `Saved/Screenshots/WindowsEditor/` and shows the whole editor window.

## Logs

`GrimVault/Saved/Logs/GrimVault.log` is from the last editor session; older ones are
`GrimVault-backup-*.log`. Useful greps: `LogDungeonLoader` (level built, cell count),
`LogMaterial` (e.g. "missing usage flag InstancedStaticMeshes"), `LogShaderCompilers`.
Lines with `LogAutomationTest: Error: Condition failed` and `LogTemp: Error test` at startup
are engine self-tests, not project errors. The editor log is in Polish.

## Git

- Commit only when the user asks.
- `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/` and the generated `.sln`/`.slnx`
  are ignored.
- `.uasset`/`.umap` and images go through Git LFS automatically (`.gitattributes`); no extra
  steps are needed.
