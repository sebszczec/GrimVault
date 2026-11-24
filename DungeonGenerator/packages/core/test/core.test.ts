import { describe, expect, it } from "vitest";
import {
  TILE,
  createEmptyLevel,
  createRng,
  renderAscii,
  setTile,
  validateLevel,
} from "../src/index.js";

describe("rng", () => {
  it("is deterministic for the same seed", () => {
    const a = createRng(42);
    const b = createRng(42);
    const seqA = Array.from({ length: 20 }, () => a.int(0, 100));
    const seqB = Array.from({ length: 20 }, () => b.int(0, 100));
    expect(seqA).toEqual(seqB);
  });

  it("produces values in range", () => {
    const rng = createRng(7);
    for (let i = 0; i < 1000; i++) {
      const v = rng.int(3, 5);
      expect(v).toBeGreaterThanOrEqual(3);
      expect(v).toBeLessThanOrEqual(5);
    }
  });
});

describe("validateLevel", () => {
  function corridor() {
    const level = createEmptyLevel(5, 5);
    for (let x = 0; x < 5; x++) setTile(level, x, 1, TILE.Floor);
    setTile(level, 4, 1, TILE.StairsDown);
    level.markers.push({ kind: "player_start", x: 0, y: 1 });
    return level;
  }

  it("accepts a valid corridor", () => {
    expect(validateLevel(corridor())).toEqual([]);
  });

  it("reports missing stairs", () => {
    const level = corridor();
    setTile(level, 4, 1, TILE.Floor);
    expect(validateLevel(level).map((i) => i.code)).toContain("missing_stairs");
  });

  it("reports unreachable walkable tiles", () => {
    const level = corridor();
    setTile(level, 0, 4, TILE.Floor); // isolated: no walkable neighbours
    expect(validateLevel(level).map((i) => i.code)).toContain("unreachable_tile");
  });

  it("reports markers on blocked tiles", () => {
    const level = corridor();
    level.markers.push({ kind: "chest", x: 0, y: 0 });
    expect(validateLevel(level).map((i) => i.code)).toContain("marker_on_blocked_tile");
  });

  it("does not flood fill from a player start that stands on a wall", () => {
    const level = corridor();
    setTile(level, 0, 1, TILE.Wall);
    const codes = validateLevel(level).map((i) => i.code);
    expect(codes).toContain("marker_on_blocked_tile");
    expect(codes).toContain("unreachable_tile");
  });
});

describe("renderAscii", () => {
  it("renders tiles and markers", () => {
    const level = createEmptyLevel(3, 1);
    setTile(level, 0, 0, TILE.Floor);
    setTile(level, 1, 0, TILE.Wall);
    setTile(level, 2, 0, TILE.StairsDown);
    level.markers.push({ kind: "chest", x: 0, y: 0 });
    expect(renderAscii(level)).toBe("c#>");
  });

  it("shows unknown tile names as ?", () => {
    const level = createEmptyLevel(2, 1);
    (level.tiles as string[])[0] = "lava";
    expect(renderAscii(level)).toBe("? ");
  });
});
