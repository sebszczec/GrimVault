import { TILE, WALKABLE, type Level, type Point } from "./model.js";

export const CARDINAL_DIRS = [
  [1, 0],
  [-1, 0],
  [0, 1],
  [0, -1],
] as const;

/**
 * Shortest 4-connected path through void or floor cells that are not blocked, never on the
 * map border (walls go there). `from` and `to` are always allowed, even if they are blocked or not yet carved.
 * Returns cell indices from start to goal, or null when no path exists.
 */
export function findPath(
  level: Level,
  blocked: Uint8Array,
  from: Point,
  to: Point,
): number[] | null {
  const { width, height, tiles } = level;
  const start = from.y * width + from.x;
  const goal = to.y * width + to.x;

  const prev = new Int32Array(width * height).fill(-2);
  prev[start] = -1;
  const queue: number[] = [start];

  for (let head = 0; head < queue.length && prev[goal] === -2; head++) {
    const idx = queue[head];
    const x = idx % width;
    const y = Math.floor(idx / width);
    for (const [dx, dy] of CARDINAL_DIRS) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
      const n = ny * width + nx;
      if (n !== goal && (nx === 0 || ny === 0 || nx === width - 1 || ny === height - 1)) continue;
      if (prev[n] !== -2) continue;
      if (n !== goal && (blocked[n] || (tiles[n] !== TILE.Void && tiles[n] !== TILE.Floor))) continue;
      prev[n] = idx;
      queue.push(n);
    }
  }

  if (prev[goal] === -2) return null;

  const path: number[] = [];
  for (let i = goal; i !== -1; i = prev[i]) path.push(i);
  return path.reverse();
}

/** Finds a path and turns every cell on it into floor. Returns false if none exists. */
export function carvePath(level: Level, blocked: Uint8Array, from: Point, to: Point): boolean {
  const path = findPath(level, blocked, from, to);
  if (!path) return false;
  for (const idx of path) level.tiles[idx] = TILE.Floor;
  return true;
}

/** Breadth-first walking distance over walkable tiles; unreachable cells are -1. */
export function walkingDistances(level: Level, from: Point): Int32Array {
  const { width, height, tiles } = level;
  const dist = new Int32Array(width * height).fill(-1);
  const start = from.y * width + from.x;
  dist[start] = 0;
  const queue: number[] = [start];

  for (let head = 0; head < queue.length; head++) {
    const idx = queue[head];
    const x = idx % width;
    const y = Math.floor(idx / width);
    for (const [dx, dy] of CARDINAL_DIRS) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
      const n = ny * width + nx;
      if (dist[n] !== -1 || !WALKABLE.has(tiles[n])) continue;
      dist[n] = dist[idx] + 1;
      queue.push(n);
    }
  }
  return dist;
}
