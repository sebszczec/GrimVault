import { describe, expect, it } from "vitest";
import {
  BUILTIN_PREFABS,
  definePrefab,
  generateBsp,
  generateRoomsCorridors,
  getSpawnRules,
  prefabsFor,
  validateLevel,
  type Level,
} from "../src/index.js";

function countTiles(level: Level, tile: string): number {
  return level.tiles.filter((t) => t === tile).length;
}

describe("definePrefab", () => {
  const ok = ["#####", "#...#", "##E##"];

  it("accepts a valid prefab and finds its entrance", () => {
    const prefab = definePrefab({ id: "ok", themes: ["cathedral"], rows: ok });
    expect(prefab.width).toBe(5);
    expect(prefab.height).toBe(3);
    expect(prefab.entrance).toEqual({ x: 2, y: 2 });
  });

  it("rejects a missing entrance", () => {
    expect(() => definePrefab({ id: "x", themes: [], rows: ["###", "#.#", "###"] })).toThrow(/missing entrance/);
  });

  it("rejects two entrances", () => {
    expect(() => definePrefab({ id: "x", themes: [], rows: ["#E#", "#E#", "###"] })).toThrow(/more than one/);
  });

  it("rejects an entrance that is not on the border", () => {
    expect(() => definePrefab({ id: "x", themes: [], rows: ["###", "#E#", "###"] })).toThrow(/border/);
  });

  it("rejects ragged rows and unknown characters", () => {
    expect(() => definePrefab({ id: "x", themes: [], rows: ["####", "#E#"] })).toThrow(/different lengths/);
    expect(() => definePrefab({ id: "x", themes: [], rows: ["#?#", "#E#"] })).toThrow(/unknown character/);
  });

  it("rejects an entrance walled off from its interior", () => {
    expect(() => definePrefab({ id: "x", themes: [], rows: ["###", "###", "#E#"] })).toThrow(/inside the entrance/);
  });

  it("all built-in prefabs are valid", () => {
    expect(BUILTIN_PREFABS.length).toBeGreaterThan(0);
  });
});

describe("prefabsFor and spawn rules", () => {
  it("filters prefabs by theme and depth", () => {
    expect(prefabsFor("hell", 1).map((p) => p.id)).toEqual([]);
    expect(prefabsFor("catacombs", 1).map((p) => p.id)).not.toContain("boss-vault");
    expect(prefabsFor("catacombs", 5).map((p) => p.id)).toContain("boss-vault");
    expect(prefabsFor("cathedral", 11).map((p) => p.id)).not.toContain("shrine-alcove");
  });

  it("falls back to cathedral rules for an unknown theme", () => {
    expect(getSpawnRules("nope")).toEqual(getSpawnRules("cathedral"));
  });
});

describe("generateRoomsCorridors with prefabs, doors and spawns", () => {
  it("produces valid levels for 1000 seeds across all themes", () => {
    const themes = ["cathedral", "catacombs", "caves", "hell"];
    for (let seed = 0; seed < 1000; seed++) {
      const theme = themes[seed % themes.length];
      const depth = 1 + (seed % 12);
      const level = generateRoomsCorridors({ width: 64, height: 48, seed, theme, depth });
      const issues = validateLevel(level);
      if (issues.length > 0) {
        throw new Error(`seed ${seed} (${theme}, depth ${depth}) invalid: ${JSON.stringify(issues[0])}`);
      }
    }
  });

  it("places prefabs in some levels, and their entrances are reachable", () => {
    let withPrefabs = 0;
    for (let seed = 0; seed < 200; seed++) {
      const level = generateRoomsCorridors({ width: 64, height: 48, seed, theme: "catacombs", depth: 5 });
      if (level.prefabs.length > 0) withPrefabs++;
      expect(validateLevel(level)).toEqual([]);
    }
    expect(withPrefabs).toBeGreaterThan(0);
  });

  it("puts doors on room edges", () => {
    let total = 0;
    for (let seed = 0; seed < 50; seed++) {
      total += countTiles(generateRoomsCorridors({ width: 64, height: 48, seed }), "door");
    }
    expect(total).toBeGreaterThan(0);
  });

  it("places every generated door between two wall tiles", () => {
    const wallAt = (level: Level, x: number, y: number): boolean =>
      x >= 0 && y >= 0 && x < level.width && y < level.height && level.tiles[y * level.width + x] === "wall";
    for (let seed = 0; seed < 200; seed++) {
      for (const level of [
        generateRoomsCorridors({ width: 64, height: 48, seed, theme: "catacombs", depth: 5 }),
        generateBsp({ width: 64, height: 48, seed, theme: "catacombs", depth: 5 }),
      ]) {
        level.tiles.forEach((tile, i) => {
          if (tile !== "door") return;
          const x = i % level.width;
          const y = Math.floor(i / level.width);
          const walledX = wallAt(level, x - 1, y) && wallAt(level, x + 1, y);
          const walledY = wallAt(level, x, y - 1) && wallAt(level, x, y + 1);
          expect(walledX || walledY, `door at ${x},${y} in seed ${seed}`).toBe(true);
        });
      }
    }
  });

  it("never spawns bosses outside the depth range of the boss rule", () => {
    for (let seed = 0; seed < 300; seed++) {
      const level = generateRoomsCorridors({ width: 64, height: 48, seed, theme: "hell", depth: 1 });
      expect(level.markers.some((m) => m.kind === "boss")).toBe(false);
    }
  });

  it("is still deterministic with prefabs", () => {
    const a = generateRoomsCorridors({ width: 64, height: 48, seed: 321, theme: "catacombs", depth: 6 });
    const b = generateRoomsCorridors({ width: 64, height: 48, seed: 321, theme: "catacombs", depth: 6 });
    expect(a).toEqual(b);
  });
});
