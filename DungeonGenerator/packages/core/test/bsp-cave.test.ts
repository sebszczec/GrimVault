import { describe, expect, it } from "vitest";
import {
  ALGORITHMS,
  generateBsp,
  generateCave,
  generateLevel,
  renderAscii,
  serializeLevel,
  validateLevel,
  type Level,
} from "../src/index.js";

const THEMES = ["cathedral", "catacombs", "caves", "hell"];

function expectValid(level: Level, label: string): void {
  const issues = validateLevel(level);
  if (issues.length > 0) throw new Error(`${label} invalid: ${JSON.stringify(issues[0])}`);
}

describe("generateBsp", () => {
  it("is deterministic for the same seed", () => {
    const a = generateBsp({ width: 64, height: 48, seed: 77 });
    const b = generateBsp({ width: 64, height: 48, seed: 77 });
    expect(serializeLevel(a)).toBe(serializeLevel(b));
  });

  it("passes validation for 1000 seeds across themes and depths", () => {
    for (let seed = 0; seed < 1000; seed++) {
      const theme = THEMES[seed % THEMES.length];
      const level = generateBsp({ width: 64, height: 48, seed, theme, depth: 1 + (seed % 12) });
      expectValid(level, `bsp seed ${seed}`);
    }
  });

  it("creates several rooms joined by doors", () => {
    const level = generateBsp({ width: 64, height: 48, seed: 3 });
    expect(level.rooms.length).toBeGreaterThan(2);
    expect(level.tiles).toContain("door");
  });

  it("refuses maps too small for a room", () => {
    expect(() => generateBsp({ width: 6, height: 6, seed: 1 })).toThrow(/too small/);
  });
});

describe("generateCave", () => {
  it("is deterministic for the same seed", () => {
    const a = generateCave({ width: 64, height: 48, seed: 13 });
    const b = generateCave({ width: 64, height: 48, seed: 13 });
    expect(serializeLevel(a)).toBe(serializeLevel(b));
  });

  it("passes validation for 500 seeds across themes and depths", () => {
    for (let seed = 0; seed < 500; seed++) {
      const theme = THEMES[seed % THEMES.length];
      const level = generateCave({ width: 64, height: 48, seed, theme, depth: 1 + (seed % 12) });
      expectValid(level, `cave seed ${seed}`);
    }
  });

  it("has no rooms but still places stairs and spawns", () => {
    let spawns = 0;
    for (let seed = 0; seed < 50; seed++) {
      const level = generateCave({ width: 64, height: 48, seed, theme: "caves", depth: 2 });
      expect(level.rooms).toEqual([]);
      expect(level.tiles).toContain("stairs_down");
      spawns += level.markers.filter((m) => m.kind !== "player_start").length;
    }
    expect(spawns).toBeGreaterThan(0);
  });

  it("looks like a cave, not noise", () => {
    const art = renderAscii(generateCave({ width: 64, height: 40, seed: 8 }));
    expect(art).toMatch(/\.{4,}/);
    expect(art).toMatch(/#{4,}/);
  });

  it("refuses to make a cave when nothing open is large enough", () => {
    expect(() => generateCave({ width: 20, height: 20, seed: 1, fillRatio: 0, minOpenRatio: 0.5 })).toThrow(
      /no open region/,
    );
  });
});

describe("generateLevel dispatcher", () => {
  it("runs every algorithm and returns a valid level", () => {
    for (const algorithm of ALGORITHMS) {
      const level = generateLevel(algorithm, { width: 64, height: 48, seed: 99, theme: "catacombs", depth: 5 });
      expect(level.theme).toBe("catacombs");
      expectValid(level, algorithm);
    }
  });
});
