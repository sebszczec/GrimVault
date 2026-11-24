import { describe, expect, it } from "vitest";
import {
  generateRoomsCorridors,
  parseLevel,
  renderAscii,
  serializeLevel,
  validateLevel,
} from "../src/index.js";

describe("generateRoomsCorridors", () => {
  it("is deterministic for the same seed", () => {
    const a = generateRoomsCorridors({ width: 60, height: 40, seed: 1234 });
    const b = generateRoomsCorridors({ width: 60, height: 40, seed: 1234 });
    expect(serializeLevel(a)).toBe(serializeLevel(b));
  });

  it("produces different layouts for different seeds", () => {
    const a = generateRoomsCorridors({ width: 60, height: 40, seed: 1 });
    const b = generateRoomsCorridors({ width: 60, height: 40, seed: 2 });
    expect(renderAscii(a)).not.toBe(renderAscii(b));
  });

  it("passes validation for 1000 seeds", () => {
    for (let seed = 0; seed < 1000; seed++) {
      const level = generateRoomsCorridors({ width: 64, height: 48, seed });
      const issues = validateLevel(level);
      if (issues.length > 0) {
        throw new Error(`seed ${seed} invalid: ${JSON.stringify(issues[0])}`);
      }
    }
  });

  it("places up and down stairs and a player start", () => {
    const level = generateRoomsCorridors({ width: 64, height: 48, seed: 99 });
    expect(level.tiles).toContain("stairs_up");
    expect(level.tiles).toContain("stairs_down");
    expect(level.markers.some((m) => m.kind === "player_start")).toBe(true);
  });

  it("round-trips through serialize and parse", () => {
    const level = generateRoomsCorridors({ width: 50, height: 35, seed: 7, theme: "catacombs", depth: 3 });
    const restored = parseLevel(serializeLevel(level));
    expect(restored).toEqual(level);
    expect(restored.theme).toBe("catacombs");
    expect(restored.depth).toBe(3);
  });

  it("throws when the grid is too small for any room", () => {
    expect(() => generateRoomsCorridors({ width: 4, height: 4, seed: 1 })).toThrow(/could not place/);
  });
});

describe("parseLevel", () => {
  it("rejects unknown schema versions", () => {
    expect(() => parseLevel(JSON.stringify({ schemaVersion: 99, width: 1, height: 1, tiles: [], rooms: [], markers: [] }))).toThrow(
      /unsupported schemaVersion/,
    );
  });
});
