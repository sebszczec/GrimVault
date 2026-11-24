import { describe, expect, it } from "vitest";
import {
  ALGORITHMS,
  TILE,
  WALKABLE,
  createRng,
  generateLevel,
  getTile,
  getTorchRule,
  placeTorches,
  type Level,
  type Point,
} from "../src/index.js";

function torches(level: Level): Point[] {
  const cells: Point[] = [];
  level.tiles.forEach((t, i) => {
    if (t === TILE.Torch) cells.push({ x: i % level.width, y: Math.floor(i / level.width) });
  });
  return cells;
}

describe("placeTorches", () => {
  for (const algorithm of ALGORITHMS) {
    it(`${algorithm}: places sparse torches on straight walls facing one floor cell`, () => {
      for (let seed = 0; seed < 50; seed++) {
        const level = generateLevel(algorithm, { width: 60, height: 40, seed });
        const placed = torches(level);
        expect(placed.length, `seed ${seed}`).toBeGreaterThan(0);

        const walkable = level.tiles.filter((t) => WALKABLE.has(t)).length;
        const rule = getTorchRule(level.theme);
        expect(placed.length).toBeLessThanOrEqual(Math.max(1, Math.round(walkable / rule.cellsPerTorch)));

        for (const c of placed) {
          const sides = [
            { x: 1, y: 0 },
            { x: -1, y: 0 },
            { x: 0, y: 1 },
            { x: 0, y: -1 },
          ];
          const open = sides.filter((d) => getTile(level, c.x + d.x, c.y + d.y) === TILE.Floor);
          expect(open).toHaveLength(1);
          const d = open[0];
          expect(WALKABLE.has(getTile(level, c.x - d.x, c.y - d.y))).toBe(false);
          expect(getTile(level, c.x + d.y, c.y + d.x)).toBe(TILE.Wall);
          expect(getTile(level, c.x - d.y, c.y - d.x)).toBe(TILE.Wall);
          for (const o of placed) {
            if (o === c) continue;
            expect(Math.max(Math.abs(o.x - c.x), Math.abs(o.y - c.y))).toBeGreaterThanOrEqual(rule.minSpacing);
          }
        }
      }
    });
  }

  it("only turns walls into torches", () => {
    const level = generateLevel("rooms", { width: 60, height: 40, seed: 7 });
    const before = level.tiles.map((t) => (t === TILE.Torch ? TILE.Wall : t));
    const again = { ...level, tiles: before.slice() };
    placeTorches(again, createRng(123));
    again.tiles.forEach((t, i) => {
      if (t !== before[i]) {
        expect(before[i]).toBe(TILE.Wall);
        expect(t).toBe(TILE.Torch);
      }
    });
  });

  it("places nothing when there is no straight wall", () => {
    const level = generateLevel("rooms", { width: 60, height: 40, seed: 7 });
    level.tiles = level.tiles.map((t) => (t === TILE.Wall || t === TILE.Torch ? TILE.Void : t));
    placeTorches(level, createRng(1));
    expect(torches(level)).toHaveLength(0);
  });
});
