import { describe, expect, it } from "vitest";
import { ALGORITHMS, TILE, WALKABLE, generateLevel, getTile, type Level, type Rect } from "../src/index.js";

/** Length of the walkable run through (x, y) along (dx, dy). */
function run(level: Level, x: number, y: number, dx: number, dy: number): number {
  let n = 1;
  for (let k = 1; WALKABLE.has(getTile(level, x + dx * k, y + dy * k)); k++) n++;
  for (let k = 1; WALKABLE.has(getTile(level, x - dx * k, y - dy * k)); k++) n++;
  return n;
}

/**
 * Single doors and 1-cell prefab entrances are chokepoints on purpose; skip the cells next to them.
 * A passage squeezed between a prefab and the map border cannot widen either, so skip 2 cells around prefabs.
 */
function exempt(level: Level, x: number, y: number): boolean {
  for (let dy = -1; dy <= 1; dy++) {
    for (let dx = -1; dx <= 1; dx++) {
      if (getTile(level, x + dx, y + dy) === TILE.Door) return true;
    }
  }
  const nearRect = (r: Rect) => x >= r.x - 2 && x <= r.x + r.w + 1 && y >= r.y - 2 && y <= r.y + r.h + 1;
  return level.prefabs.some(nearRect);
}

describe("passage width", () => {
  for (const algorithm of ALGORITHMS) {
    it(`${algorithm}: every passage is at least 3 cells wide`, () => {
      for (let seed = 0; seed < 100; seed++) {
        const level = generateLevel(algorithm, { width: 80, height: 56, seed, depth: 1 + (seed % 10) });
        for (let y = 0; y < level.height; y++) {
          for (let x = 0; x < level.width; x++) {
            if (!WALKABLE.has(getTile(level, x, y)) || exempt(level, x, y)) continue;
            const narrowest = Math.min(run(level, x, y, 1, 0), run(level, x, y, 0, 1));
            expect(narrowest, `${algorithm} seed ${seed} at ${x},${y}`).toBeGreaterThanOrEqual(3);
          }
        }
      }
    });
  }

  it("cuts both archways and single doors into room walls", () => {
    let archways = 0;
    let doors = 0;
    for (let seed = 0; seed < 50; seed++) {
      const level = generateLevel("rooms", { width: 80, height: 56, seed });
      doors += level.tiles.filter((t) => t === TILE.Door).length;
      for (const room of level.rooms) {
        // Three floor cells in a row on the top or bottom outline are an archway.
        for (const y of [room.y, room.y + room.h - 1]) {
          for (let x = room.x + 1; x + 2 < room.x + room.w - 1; x++) {
            if ([0, 1, 2].every((k) => getTile(level, x + k, y) === TILE.Floor)) archways++;
          }
        }
      }
    }
    expect(archways).toBeGreaterThan(0);
    expect(doors).toBeGreaterThan(0);
  });
});
