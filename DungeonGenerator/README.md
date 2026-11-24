# Dungeon Generator

Generates Diablo 1 style level templates for an Unreal Engine ARPG. You design levels
in a GUI editor, generate them from seeds, or have an AI assistant build them through
an MCP server. A template holds only semantic data (tile and marker names). Unreal
maps each name to its own meshes, so art can change without touching the levels.

## Contents

- [Requirements](#requirements)
- [Setup](#setup)
- [Commands](#commands)
- [Command-line tool](#command-line-tool)
- [Level editor](#level-editor)
- [Generators](#generators)
- [Desktop app](#desktop-app)
- [AI integration (MCP)](#ai-integration-mcp)
- [Level file format](#level-file-format)
- [Unreal Engine integration](#unreal-engine-integration)
- [Project layout](#project-layout)
- [Status and known limitations](#status-and-known-limitations)

## Requirements

| Needed for | What |
|---|---|
| Everything | Node.js 22 or newer, pnpm 9 |
| Desktop app | Rust (stable, MSVC toolchain), Visual Studio 2022 Build Tools with the C++ workload, WebView2 (included in Windows 11) |
| Unreal integration | Unreal Engine 5.8.4, Python 3 (for the importer tests) |

On Windows 11 the Rust toolchain is installed with `rustup-init`, and the C++ workload
comes from the Visual Studio Build Tools installer.

## Setup

```
pnpm install
pnpm build
pnpm test
```

Run `pnpm build` once before using the command-line tool or the MCP server, because
they load the compiled packages.

## Commands

Run these from the `DungeonGenerator/` folder.

| Command | What it does |
|---|---|
| `pnpm install` | Installs all workspace dependencies |
| `pnpm build` | Builds the core, CLI, MCP server and editor. The desktop app is not included |
| `pnpm test` | Runs all tests (Vitest) |
| `pnpm editor` | Starts the editor in the browser at http://localhost:5173 |
| `pnpm desktop` | Starts the desktop app in development mode (hot reload) |
| `pnpm desktop:build` | Builds the **debug** desktop exe (no installer). Faster to compile, larger, with debug info |
| `pnpm desktop:release` | Builds the **release** desktop exe (no installer). Optimised and smaller; slower to compile |
| `pnpm --filter @dungeon/desktop bundle` | Builds a release desktop app and its installer |

Where the exe is written:

| Build | Path |
|---|---|
| Debug | `apps\desktop\src-tauri\target\debug\dungeon-desktop.exe` |
| Release | `apps\desktop\src-tauri\target\release\dungeon-desktop.exe` |

Start it by double-clicking it, or from PowerShell:

```
& "C:\Users\sebsz\source\repos\DungeonGenerator\apps\desktop\src-tauri\target\release\dungeon-desktop.exe"
```

Rebuild the exe after changing the editor, since the editor's files are built into it.
Use the release build for everyday use and the debug build when you need debug
information.

## Command-line tool

```
node packages/cli/dist/cli.js gen --width 60 --height 40 --seed 42
node packages/cli/dist/cli.js gen --width 60 --height 40 --seed 42 --algorithm cave --theme caves --depth 3
node packages/cli/dist/cli.js gen --width 48 --height 32 --seed 7 --out levels/crypt.level.json
node packages/cli/dist/cli.js render levels/crypt.level.json
node packages/cli/dist/cli.js validate levels/crypt.level.json
```

- `gen` prints an ASCII map, or writes a `.level.json` file when `--out` is given (missing
  folders are created). Without options it makes an 80 x 56 `rooms` level from seed 1.
- `--algorithm` is `rooms` (default), `bsp` or `cave`.
- `--theme` is `cathedral` (default), `catacombs`, `caves` or `hell`; other names are rejected.
  `--depth` is 1 to 30.
- `render` prints a saved template as ASCII.
- `validate` checks a saved template. It exits with code 1 when there are problems.

## Level editor

Start it with `pnpm editor`, or open the desktop app. The editor has three panels:

- **Left: Generator and tools.** Width, height, seed, depth, layout (rooms, binary split
  or caves), theme. Buttons for Generate, Next seed and Random. Tiles, markers, erase and
  pan.
- **Centre: canvas.** Shows the level and the hovered cell.
- **Right: Level info.** Details, marker counts, and validation problems. Problem cells
  are outlined in red on the canvas.

### Controls

| Action | Control |
|---|---|
| Paint with the selected tool | Left-drag |
| Erase | Right-drag, or choose **Erase** |
| Pan the view | Middle-drag, hold Space and drag, or use the **arrow keys** (Shift = faster) |
| Zoom | Mouse wheel |
| Fit the whole level in view | **Fit** button (top right of the canvas) |
| Undo / redo | Ctrl+Z / Ctrl+Y (or Ctrl+Shift+Z) |
| Show room outlines | "Show room outlines" checkbox (only for generated levels) |
| Open a template | **Open** button |
| Save to the current file | **Save** button, or Ctrl+S |
| Save to a new file (choose folder and name) | **Save As** button, or Ctrl+Shift+S |

A whole drag is one undo step.

### Saving

- **Save** is enabled only when the level has a current file: one you opened with **Open**
  or saved with **Save As**. It writes back to that file. Ctrl+S runs Save As when there is
  no current file.
- **Generate**, **Next seed** and **Random** make a new level with no current file, so
  Save stays disabled until you use Save As. This keeps a generated level from replacing
  a file you opened earlier.
- The header shows the current file name, with a `•` when there are unsaved changes.
- Where it works: the desktop app uses native dialogs. Chrome and Edge use the
  browser's file picker and can write back. Firefox and Safari cannot write back:
  Save As downloads the file and Save stays disabled.

### Editing rules

- There is one up staircase and one down staircase. Placing a new one moves the old one.
- There is one player start. Placing a new one moves it.
- Markers can only be placed on walkable tiles (floor, door, stairs).
- Width, height, seed and depth are clamped to the panel's ranges when you press Generate.

The editor and the MCP `edit_cells` tool share these rules (`packages/core/src/edit.ts`).
The validator does not check that stairs and the player start are unique.

## Generators

All three generators are deterministic: the same seed and settings give the same level.
Each one builds the open ground and then runs the same finishing steps: prefabs, passage
widening, walls, stairs, spawns and torches.

Levels are built for fighting crowds: every corridor and cave passage is at least 3 cells
(6 m) wide, rooms are 7-14 cells per side, and room entrances are mostly 3-cell open
archways, with about one in three a single door as a chokepoint. Prefab entrances stay 1 cell wide.

| Layout | How it works |
|---|---|
| **Rooms and corridors** (`rooms`) | Random non-overlapping rooms, joined in sequence by corridors |
| **Binary split** (`bsp`) | Splits the map into regions, puts one room in each, joins them in tree order |
| **Caves** (`cave`) | Cellular automaton noise, keeping the largest connected open area |

Spawn rules depend on the theme (Diablo 1 names):

- **Cathedral:** monster packs, chests, barrels, shrines.
- **Catacombs:** monster packs, chests, barrels.
- **Caves:** monster packs, chests, barrels (more packs).
- **Hell:** monster packs, chests, shrines, and bosses from depth 8.

Built-in prefabs (hand-made set pieces) are placed through an entrance cell and connected
by a corridor: `shrine-alcove`, `barrel-cellar`, and `boss-vault` (depth 5 and up).

## Desktop app

The desktop app wraps the editor in Tauri 2 (`apps/desktop`). It uses the same editor
code, so every feature above works in it. The window has a 1400 x 900 default size.

To build it:

- `pnpm desktop:build` for a debug exe.
- `pnpm desktop:release` for a release exe.
- `pnpm --filter @dungeon/desktop bundle` for a release installer.

The first build compiles Rust and takes several minutes. Later builds are much faster.

## AI integration (MCP)

The MCP server in `packages/mcp` lets an AI assistant generate, check and edit levels.
The repository includes `.mcp.json`, so Claude Code picks it up automatically. Build
the project first (`pnpm build`), then approve the server when Claude Code asks.

Tools:

| Tool | Purpose |
|---|---|
| `describe_schema` | Returns the JSON Schema for level files |
| `list_themes` | Lists themes, prefabs, spawn rules and valid tile and marker names |
| `generate_level` | Generates a level from a seed; `path` saves it |
| `load_level` | Summary, validation issues and ASCII map of a saved file |
| `render_ascii` | ASCII map of a saved file |
| `validate_level` | Validation issues for a saved file |
| `edit_cells` | Changes individual cells; all-or-nothing |
| `save_level` | Saves a level written by hand; problems are reported but the file is still written |

Paths are relative to the project folder, and the server refuses paths outside it.
`CLAUDE.md` describes the workflow for AI sessions in detail.

## Level file format

Level files are JSON with `schemaVersion: 2`. Full definition in
`schemas/level.schema.json`.

| Field | Meaning |
|---|---|
| `tiles` | Row-major grid, `width * height` entries; index = `y * width + x` |
| `markers` | Spawns on top of the terrain: `{kind, x, y}` |
| `rooms` | Room rectangles; display only |
| `prefabs` | Prefabs placed in the level |

- **Tiles:** `void`, `floor`, `wall`, `door`, `stairs_up`, `stairs_down`, `water`, `torch`. A torch is a wall with a light; generators place a few on straight walls.
- **Markers:** `monster_pack`, `chest`, `shrine`, `barrel`, `boss`, `player_start`.
- **Validator rules:** names must be known, there must be a down staircase, every walkable
  tile must be reachable from the player start, and markers must stand on walkable tiles.

## Unreal Engine integration

The integration targets Unreal Engine 5.8.4. Details are in `unreal/README.md`.

- **C++ loader** (`unreal/DungeonLoader/`): a plugin with `ADungeonLevelActor`. It reads a
  level file and a mapping file, then builds the level with instanced meshes. Works in
  the editor and at runtime.
- **Python importer** (`unreal/python/dungeon_import.py`): spawns the level into the
  open editor map, one actor per tile.
- **Mapping file** (`unreal/mapping.example.json`): maps each tile or marker name to an
  asset path. Both loaders use the same file. Replace the example paths with your meshes.
- **Sample level:** `unreal/examples/sample.level.json`.

The Python planning logic has unit tests:

```
python -m unittest discover -s unreal/python -p "test_*.py"
```

## Project layout

```
packages/core     generators, validator, editing rules, file read/write (no DOM or Node APIs)
packages/cli      command-line tool
packages/mcp      MCP server for AI assistants
apps/editor       React editor (browser and desktop)
apps/desktop      Tauri 2 desktop shell (src-tauri/)
schemas/          JSON Schema for level files
unreal/           C++ plugin, Python importer, mapping, sample level
levels/           suggested folder for saved templates (created on first save)
CLAUDE.md         notes for AI sessions
```

## Status and known limitations

- **Verified:** the core generators, validator and file format, the editor's editing rules,
  and the MCP tool handlers (Vitest), the Python import planning (unittest), the
  command-line tool, the editor build, and that the desktop app compiles and opens its window.
- **Not verified:**
  - The Unreal C++ plugin and the Python `import_level` function have not been compiled
    or run in Unreal Engine 5.8.4. Expect small API fixes on first build. (A bug that
    put every C++ marker near the origin has been fixed by reading the code; it has not
    been tested in the engine.)
  - Open, Save and Save As through the native dialogs (desktop app) and the browser's
    file picker (Chrome and Edge) build and compile, but need a manual check, because the
    dialogs cannot be driven by the automated tests.
  - Mouse and keyboard behaviour in the editor has been built but not tested by hand.
- **Not yet built:**
  - Prefab authoring in the editor. Prefabs can only be defined in code
    (`packages/core/src/prefabs.ts`).
  - Quest rooms that are required at specific depths.
- **Design notes:**
  - The Unreal mapping is a JSON file rather than an Unreal DataTable, so both loaders
    read the same file.
  - Cave levels are fairly open (roughly 55 to 65 percent of the map).
