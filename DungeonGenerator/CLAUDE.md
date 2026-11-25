# Dungeon Generator — notes for AI sessions

Generates Diablo-1 style level **templates** for an Unreal Engine ARPG. A template
is semantic data only (tile and marker names). It contains no art; Unreal maps each
name to its own assets.

## Setup and commands

```
pnpm install
pnpm build          # required before the MCP server or CLI run
pnpm test           # vitest, all packages
pnpm editor         # GUI editor at http://localhost:5173
```

CLI: `node packages/cli/dist/cli.js gen --width 60 --height 40 --seed 42 [--algorithm rooms|bsp|cave] [--theme catacombs --depth 5 --out levels/x.level.json]`
(defaults: 80x56, seed 1, `rooms`, `cathedral`, depth 1; `--out` creates missing folders).

Desktop app (needs Rust and the MSVC build tools): `pnpm desktop` (dev), `pnpm desktop:build` (debug exe),
`pnpm desktop:release` (release exe), `pnpm --filter @dungeon/desktop bundle` (installer).
None of them are part of `pnpm build`, on purpose.

Shell: use PowerShell for `pnpm`/`npx`. In Git Bash the npm shims resolve to wrong paths
and fail with `Cannot find module`. If you must use Bash, call `node_modules/.bin/vitest` or `node_modules/.bin/tsc` directly.

## Layout

- `packages/core` — pure generator, validator, editing rules, JSON read/write. No DOM or Node APIs.
  Generators: `rooms` (rooms joined by corridors), `bsp` (binary-split rooms), `cave` (cellular automaton).
  They share `generators/common.ts`, which places prefabs, doors, walls, stairs and spawns.
  `widenPassages` makes every corridor and cave passage at least 3 cells wide (it never opens
  `blocked` cells: room and prefab outlines). Room entrances are 3-cell archways (2/3) or single doors.
  Rooms and prefabs keep 3 cells from each other and from the map border, so wide corridors fit
  past them; `findPath` never routes along the border.
- `packages/cli` — `dungeon gen | render | validate`.
- `packages/mcp` — MCP server (stdio). Tools listed below.
- `apps/editor` — React + Canvas GUI. Shares the core library.
- `apps/desktop` — Tauri 2 wrapper around the editor (`src-tauri/`).
- `unreal/` — Unreal integration for UE 5.8: C++ plugin `DungeonLoader/`, Python importer `python/`,
  shared `mapping.example.json`. A mapping value is an asset path, `{mesh, scale?, offset?, material?, color?, thin?, actor?}`, or
  `{as, actor?}` (built as another entry, e.g. a torch as a wall), or `{decal}` (a floor decal under a marker)
  (see `unreal/README.md`); keep `load_mapping` in Python and the parser in `DungeonLevelActor.cpp` in step.
  The plugin is built by the sibling `GrimVault` project, which loads it through `AdditionalPluginDirectories`;
  the `unreal` Python calls are not run here. The Python planning logic has unit tests
  (`python -m unittest discover -s unreal/python -p "test_*.py"`).
- `schemas/level.schema.json` — JSON Schema for level files (`describe_schema` returns it).
- `levels/` — suggested home for saved templates; it does not exist until the first save creates it.
  Paths given to tools are relative to the project root and cannot leave it.

## Level template format (schemaVersion 2)

| field | meaning |
|---|---|
| `tiles` | row-major grid, `width * height` entries, index = `y * width + x` |
| `markers` | `{kind, x, y}` gameplay spawns on top of the terrain |
| `rooms` | generator metadata for display only |
| `prefabs` | `{id, x, y, w, h}` set pieces already stamped into the grid |

Tiles: `void`, `floor`, `wall`, `door`, `stairs_up`, `stairs_down`, `water`, `torch`.
`torch` is a wall with a light on the face toward its one floor neighbour. Generators place a few
(`placeTorches`, last step of `finishLevel`; density per theme in `spawn.ts` `getTorchRule`).
Markers: `monster_pack`, `chest`, `shrine`, `barrel`, `boss`, `player_start`.
Themes: `cathedral`, `catacombs`, `caves`, `hell`.

## Rules the validator enforces

- The grid length matches `width * height`; tile and marker names are known.
- `stairs_down` exists.
- Every walkable tile (`floor`, `door`, `stairs_*`) is reachable from the player start.
- Markers stand on walkable tiles.

The validator does not check uniqueness. A hand-written level with two `stairs_down` still validates.

Editing rules (`paintCell`/`setMarker` in `packages/core/src/edit.ts`, used by both the GUI and the
MCP `edit_cells` tool): there is one `stairs_up` and one `stairs_down` (moving one clears the old
cell); there is one `player_start`; markers cannot be placed on walls, water or void; painting a
non-walkable tile removes the marker on it.

## MCP tools

| tool | use |
|---|---|
| `describe_schema` | read before writing a level by hand |
| `list_themes` | themes, built-in prefabs, spawn rules, valid names (`maxDepth` is left out when a prefab has no upper limit) |
| `generate_level` | seeded generation; `algorithm` picks rooms, bsp or cave; `path` saves the result |
| `load_level` | summary, issues, ASCII map of a saved file |
| `render_ascii` | ASCII only |
| `validate_level` | issues for a saved file |
| `edit_cells` | cell changes; all-or-nothing |
| `save_level` | write a hand-made level object; problems are reported, the file is still written |

ASCII legend: `#` wall, `.` floor, `+` door, `<` stairs up, `>` stairs down, `~` water,
`*` torch,
space void. Markers: `m` monster pack, `c` chest, `s` shrine, `b` barrel, `B` boss, `@` player start.

## Workflow for designing a level

1. `generate_level` with a seed, theme and depth; `path: "levels/<name>.level.json"`.
2. Read the ASCII and the issues. If there are issues, fix them with `edit_cells`.
3. Adjust content with `edit_cells` (add markers, open or close walls, move stairs).
4. `validate_level` must return `ok: true` before the level is used.
5. To write a level from scratch, call `describe_schema` first, then `save_level`, then validate.

## Working on the code

- ESM throughout. Relative imports use the `.js` extension, as in `packages/core/src`.
- Keep `packages/core` free of DOM and Node APIs; the editor imports it in the browser.
- Generation must stay deterministic for a given seed. Tests check this and check that 1,000 seeds validate.
- Placeholder colours in the editor are for design only and never reach the exported data.
- Lists of names (themes, tiles, markers, algorithms) come from core (`THEMES`, `TILE_IDS`,
  `MARKER_KINDS`, `ALGORITHMS`). Import them; do not copy them. `schemas/level.schema.json` is
  the one hand-kept copy, so update it when a name is added.
- Editing rules live only in `packages/core/src/edit.ts`; the editor's `applyTool` calls it on a copy.
- Editor file access goes through `apps/editor/src/files.ts`, which has three backends:
  - Tauri `plugin-dialog`/`plugin-fs`. These are registered in `src-tauri/src/lib.rs` and allowed in `capabilities/default.json`.
  - The File System Access API in Chromium browsers.
  - A download fallback for other browsers.

  The store's `file` is the Save target. Open and Save As set it; Generate clears it.
- `pnpm build` type-checks sources, not the `test/` folders; Vitest does not type-check either.
- The Unreal C++ plugin is compiled by the GrimVault editor build (see the `verify-project` skill)
  but has no automated tests. Keep its placement maths (cell corner for tiles, cell centre for
  markers) the same as `unreal/python/dungeon_import.py`, which is tested.
