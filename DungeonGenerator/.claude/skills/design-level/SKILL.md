---
name: design-level
description: Generate, inspect, fix and save Diablo-style dungeon level templates (.level.json) using the dungeon MCP tools or the CLI. Use when the user asks to create, generate, modify, validate or render a dungeon level, cave, or level template.
---

# Design a dungeon level

Levels are semantic templates: tile and marker names only, no art. Work through the
dungeon MCP tools when they are available (`generate_level`, `load_level`,
`edit_cells`, `validate_level`, `render_ascii`, `save_level`, `list_themes`,
`describe_schema`). Otherwise use the CLI:
`node packages/cli/dist/cli.js gen|render|validate` (run `pnpm build` first; `gen` takes
`--width --height --seed --algorithm --theme --depth --out`).
The MCP server runs the compiled `dist/`. After code changes it needs `pnpm build` and a
restart of the server before the tools pick them up.

## Steps

1. **Pick the settings.** Ask only if they matter. `generate_level` requires `width`
   and `height` (16-256 each) and `seed` (0 or more); 64x48 is a good size if the user
   gives none (the CLI's default is 60x40). Optional settings: theme (`cathedral` (default), `catacombs`,
   `caves`, `hell`), depth (1-30, default 1), algorithm (`rooms` (default), `bsp`, `cave`).
   Call `list_themes` if the user asks what exists. Prefab `maxDepth` is left out when a
   prefab has no upper limit.
2. **Generate** with `generate_level`. Save into `levels/<name>.level.json` so the
   file is kept. Read the ASCII map and the `issues` list in the reply.
3. **Fix problems.** Each issue names a cell. Use `edit_cells` with
   `{x, y, tile}` or `{x, y, marker}`. Use `marker: null` to remove a marker.
   Batch related edits in one call; the call is all-or-nothing.
4. **Check** with `validate_level`. It must return `ok: true` before the level is
   reported as done.
5. **Report** the summary (size, rooms, prefabs, doors, markers) and the file path.
   Show the ASCII map only if the user wants to see it.

## Rules to respect

- Tile names: `void`, `floor`, `wall`, `door`, `stairs_up`, `stairs_down`, `water`, `torch`. (`torch` = wall with a light, ASCII `*`).
- Marker names: `monster_pack`, `chest`, `shrine`, `barrel`, `boss`, `player_start`.
- The validator checks: known names, a `stairs_down` exists, every walkable tile is
  reachable from the player start, and markers stand on walkable tiles (floor, door, stairs).
- `edit_cells` also keeps one `stairs_down`, one `stairs_up` and one `player_start`.
  Placing a new one moves the old one. Placing a marker on a wall, water or void
  fails, and painting such a tile removes the marker on it.
- The validator does not check uniqueness. In a level written with `save_level`, make
  sure there is exactly one of each yourself.
- Paths are relative to the project root; the tools refuse anything outside it.

## Writing a level by hand

Call `describe_schema` first, then `save_level` with a full level object
(`schemaVersion: 2`). Problems come back as `issues`; the file is still written, so
fix it with `edit_cells` and validate again.

## Ground rules

- Do not change generator code to make one level look right. Use `edit_cells`.
- Do not invent tile or marker names; `validate_level` reports unknown ones.
