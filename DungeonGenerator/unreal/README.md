# Unreal integration

Two ways to build a level from a `.level.json` template. Both read the same
mapping file, so a tile name points to the same mesh in either path.

| | Use it for | Where |
|---|---|---|
| C++ `ADungeonLevelActor` | runtime, and placing a level in a map by hand | `DungeonLoader/` (UE plugin) |
| Python `dungeon_import` | bulk import into the editor map | `python/` |

## Mapping file

`mapping.example.json` maps each tile or marker name to an asset path. Names with
no entry are skipped. Replace the placeholder paths with your own meshes.

A value can also be an object, which lets you use generic meshes such as the engine's
basic shapes:

```json
"wall": { "mesh": "/Engine/BasicShapes/Cube.Cube", "scale": [2, 2, 3], "offset": [100, 100, 150], "material": "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial", "color": [0.3, 0.28, 0.25] }
```

| field | meaning |
|---|---|
| `mesh` | asset path (required) |
| `scale` | mesh scale, default `[1, 1, 1]` |
| `offset` | Unreal units added to the placement point (cell corner or centre), default `[0, 0, 0]` |
| `material` | asset path of a material that replaces the mesh's first material, optional |
| `color` | linear RGB set as the `Color` parameter of the material (as on `/Engine/BasicShapes/BasicShapeMaterial`). C++ loader only |
| `actor` | class path of an actor also spawned on each tile, e.g. `/Script/GrimVault.GrimVaultDoor`. It stands at the cell centre, turned so its X axis runs along the two blocked neighbours (yaw 0 when the cells left and right are not walkable, else 90). With `as`, its X axis points at the walkable neighbour instead (wall-mounted). Spawned actors are transient and replaced on every rebuild. C++ loader only, tiles only |
| `decals` | thin walls only: decals on straight wall faces next to walkable cells, `{material, frames?, chance?, size?, height?, spacing?, clear?, seed?}`. `material` is a deferred-decal material whose sheet is a grid of `frames` pictures, chosen through its `Frame`, `Mirror` and `Opacity` scalar parameters. `chance` (0.1) is per eligible face; `size` ([90, 140]) and `height` ([100, 150], decal centre above the floor) are uu ranges; decals keep `spacing` (4) cells apart and `clear` (2) cells from tiles with `as`. Placement is fixed for a level and `seed`. See `DungeonLevelActor.h`. C++ loader only |
| `decal` | markers only (`player_start` included): one deferred decal on the floor centred on the marker's cell, `{material, size?, yaw?}`. `material` is a single-frame decal material (e.g. from GrimVault's `ue_build_decal.py --frames 1`); `size` ([400, 400]) is the picture's width and height in uu; `yaw` (45) is the world direction the top of the picture faces (45 = away from GrimVault's camera, so writing reads upright). An entry with only `decal` needs no `mesh`. C++ loader only |
| `as` | another mapping name; replaces `mesh`. The tile is built exactly as that entry (thin wall arms join it to its neighbours) and only adds its own `actor`, e.g. `"torch": { "as": "wall", "actor": "/Script/GrimVault.GrimVaultTorch" }`. The target must not use `as` itself |

GrimVault's `Dungeon/mapping.json` is a working example.

Tile names: `floor`, `wall`, `door`, `stairs_up`, `stairs_down`, `water`, `torch`.
Marker names: `monster_pack`, `chest`, `shrine`, `barrel`, `boss`. `player_start` is
handled by the loader and needs no mesh (it may have a `decal`).

## C++ loader (`DungeonLoader/`)

1. Copy the `DungeonLoader` folder into your project's `Plugins/` folder and enable it.
2. Place an `ADungeonLevelActor` in the map.
3. Set `LevelPath` (for example `levels/crypt.level.json`), `MappingPath`, and `CellSize`.
4. Click **Rebuild** in the Details panel. At runtime call `Rebuild()` the same way.
   Rebuild first removes every instanced-mesh component the actor holds, including ones
   saved with the map, so rebuilding never duplicates meshes.
5. `GetPlayerStartLocation()` gives the spawn point in world space (the centre of the
   `player_start` cell) when `HasPlayerStart()` is true. It is computed during Rebuild, so
   rebuild after moving the actor.

Relative paths are taken from the project folder. Tiles are placed at their cell's corner
and markers at their cell's centre, the same as the Python importer. Names whose mesh fails
to load are logged and skipped.

## Python importer (`python/`)

In the editor's Python console (change the paths to where your checkout is):

```python
import sys
sys.path.append(r"C:/Users/sebsz/source/repos/DungeonGenerator/unreal/python")
import dungeon_import
dungeon_import.import_level(
    r"C:/Users/sebsz/source/repos/DungeonGenerator/unreal/examples/sample.level.json",
    r"C:/Users/sebsz/source/repos/DungeonGenerator/unreal/mapping.example.json",
)
```

It spawns one static mesh actor per tile and marker, plus a `PlayerStart`. This is
fine for previewing and for small maps; use the C++ loader for large levels.

Run the planning tests (no Unreal needed):

```
python -m unittest discover -s unreal/python -p "test_*.py"
```

## Status

- The planning logic and its tests are verified here.
- The C++ plugin and the `unreal` calls in `import_level` are **not compiled or run
  yet**: no Unreal Engine 5.8.4 build was available in this environment. Expect to fix
  small API differences when you first build the plugin.
