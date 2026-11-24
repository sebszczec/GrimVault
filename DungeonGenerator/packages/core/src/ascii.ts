import { TILE, getTile, type Level, type TileId } from "./model.js";

const GLYPH: Record<TileId, string> = {
  [TILE.Void]: " ",
  [TILE.Floor]: ".",
  [TILE.Wall]: "#",
  [TILE.Door]: "+",
  [TILE.StairsUp]: "<",
  [TILE.StairsDown]: ">",
  [TILE.Water]: "~",
  [TILE.Torch]: "*",
};

const MARKER_GLYPH: Record<string, string> = {
  monster_pack: "m",
  chest: "c",
  shrine: "s",
  barrel: "b",
  boss: "B",
  player_start: "@",
};

/** Text rendering for debugging, tests and AI feedback. */
export function renderAscii(level: Level): string {
  const grid: string[][] = [];
  for (let y = 0; y < level.height; y++) {
    const row: string[] = [];
    for (let x = 0; x < level.width; x++) {
      row.push(GLYPH[getTile(level, x, y)] ?? "?");
    }
    grid.push(row);
  }
  for (const marker of level.markers) {
    const glyph = MARKER_GLYPH[marker.kind];
    if (glyph && marker.y >= 0 && marker.y < level.height && marker.x >= 0 && marker.x < level.width) {
      grid[marker.y][marker.x] = glyph;
    }
  }
  return grid.map((row) => row.join("")).join("\n");
}
