import {
  MARKER_KINDS,
  TILE,
  TILE_IDS,
  WALKABLE,
  getTile,
  type Level,
  type TileId,
} from "./model.js";

export interface ValidationIssue {
  code:
    | "unreachable_tile"
    | "missing_stairs"
    | "marker_on_blocked_tile"
    | "bad_grid_size"
    | "unknown_tile"
    | "unknown_marker";
  message: string;
  x?: number;
  y?: number;
}

/**
 * Checks structural rules that every generated or hand-edited level must satisfy:
 * grid size, stairs present, all walkable tiles reachable from the player start,
 * and markers standing on walkable tiles.
 */
export function validateLevel(level: Level): ValidationIssue[] {
  const issues: ValidationIssue[] = [];

  if (level.tiles.length !== level.width * level.height) {
    issues.push({
      code: "bad_grid_size",
      message: `tiles.length ${level.tiles.length} != width*height ${level.width * level.height}`,
    });
    return issues;
  }

  for (let i = 0; i < level.tiles.length; i++) {
    if (!TILE_IDS.includes(level.tiles[i])) {
      issues.push({
        code: "unknown_tile",
        message: `unknown tile "${level.tiles[i]}" at (${i % level.width}, ${Math.floor(i / level.width)})`,
        x: i % level.width,
        y: Math.floor(i / level.width),
      });
    }
  }
  for (const marker of level.markers) {
    if (!(MARKER_KINDS as readonly string[]).includes(marker.kind)) {
      issues.push({
        code: "unknown_marker",
        message: `unknown marker "${marker.kind}" at (${marker.x}, ${marker.y})`,
        x: marker.x,
        y: marker.y,
      });
    }
  }

  const hasStairs = (tile: TileId) => level.tiles.includes(tile);
  if (!hasStairs(TILE.StairsDown)) {
    issues.push({ code: "missing_stairs", message: "level has no stairs_down" });
  }

  // Flood fill from the player start (or first walkable tile if none is placed).
  const start = level.markers.find((m) => m.kind === "player_start");
  const seedX = start?.x ?? level.tiles.findIndex((t) => WALKABLE.has(t)) % level.width;
  const seedY = start?.y ?? Math.floor(level.tiles.findIndex((t) => WALKABLE.has(t)) / level.width);

  const reached = new Uint8Array(level.width * level.height);
  const queue: number[] = [];
  // A start on a wall or water reaches nothing; its marker is reported below.
  if (WALKABLE.has(getTile(level, seedX, seedY))) {
    reached[seedY * level.width + seedX] = 1;
    queue.push(seedY * level.width + seedX);
  }

  while (queue.length > 0) {
    const idx = queue.pop()!;
    const x = idx % level.width;
    const y = Math.floor(idx / level.width);
    for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]] as const) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= level.width || ny >= level.height) continue;
      const nIdx = ny * level.width + nx;
      if (reached[nIdx] || !WALKABLE.has(level.tiles[nIdx])) continue;
      reached[nIdx] = 1;
      queue.push(nIdx);
    }
  }

  for (let i = 0; i < level.tiles.length; i++) {
    if (WALKABLE.has(level.tiles[i]) && !reached[i]) {
      issues.push({
        code: "unreachable_tile",
        message: `walkable tile at (${i % level.width}, ${Math.floor(i / level.width)}) is unreachable`,
        x: i % level.width,
        y: Math.floor(i / level.width),
      });
    }
  }

  for (const marker of level.markers) {
    if (!WALKABLE.has(getTile(level, marker.x, marker.y))) {
      issues.push({
        code: "marker_on_blocked_tile",
        message: `${marker.kind} at (${marker.x}, ${marker.y}) is not on a walkable tile`,
        x: marker.x,
        y: marker.y,
      });
    }
  }

  return issues;
}
