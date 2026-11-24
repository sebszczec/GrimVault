import { describe, expect, it } from "vitest";
import { TILE, createEmptyLevel, setTile, type Level } from "@dungeon/core";
import { applyTool, ERASE_TOOL } from "../src/tools";

function room(): Level {
  const level = createEmptyLevel(5, 3);
  for (let x = 1; x < 4; x++) for (let y = 0; y < 3; y++) setTile(level, x, y, TILE.Floor);
  setTile(level, 0, 1, TILE.Wall);
  return level;
}

describe("applyTool", () => {
  it("paints a tile without mutating the input level", () => {
    const level = room();
    const next = applyTool(level, { type: "tile", tile: TILE.Water }, 2, 1);
    expect(next).not.toBeNull();
    expect(next!.tiles[1 * 5 + 2]).toBe(TILE.Water);
    expect(level.tiles[1 * 5 + 2]).toBe(TILE.Floor);
  });

  it("returns null when painting the same tile", () => {
    expect(applyTool(room(), { type: "tile", tile: TILE.Floor }, 2, 1)).toBeNull();
  });

  it("returns null outside the grid", () => {
    expect(applyTool(room(), { type: "tile", tile: TILE.Floor }, 9, 9)).toBeNull();
  });

  it("refuses markers on walls", () => {
    expect(applyTool(room(), { type: "marker", marker: "chest" }, 0, 1)).toBeNull();
  });

  it("places a marker on floor, replacing any marker already there", () => {
    const first = applyTool(room(), { type: "marker", marker: "chest" }, 2, 1)!;
    const second = applyTool(first, { type: "marker", marker: "barrel" }, 2, 1)!;
    expect(second.markers).toEqual([{ kind: "barrel", x: 2, y: 1 }]);
  });

  it("returns null when the same marker is already on the cell", () => {
    const withChest = applyTool(room(), { type: "marker", marker: "chest" }, 2, 1)!;
    expect(applyTool(withChest, { type: "marker", marker: "chest" }, 2, 1)).toBeNull();
  });

  it("does not mutate the input when placing a marker", () => {
    const level = room();
    applyTool(level, { type: "marker", marker: "chest" }, 2, 1);
    expect(level.markers).toEqual([]);
  });

  it("keeps only one player start", () => {
    const first = applyTool(room(), { type: "marker", marker: "player_start" }, 1, 0)!;
    const second = applyTool(first, { type: "marker", marker: "player_start" }, 3, 2)!;
    expect(second.markers.filter((m) => m.kind === "player_start")).toEqual([
      { kind: "player_start", x: 3, y: 2 },
    ]);
  });

  it("moves stairs down rather than duplicating them", () => {
    const withStairs = applyTool(room(), { type: "tile", tile: TILE.StairsDown }, 1, 0)!;
    const moved = applyTool(withStairs, { type: "tile", tile: TILE.StairsDown }, 3, 2)!;
    expect(moved.tiles.filter((t) => t === TILE.StairsDown)).toHaveLength(1);
    expect(moved.tiles[2 * 5 + 3]).toBe(TILE.StairsDown);
  });

  it("erasing removes the tile and any marker on it", () => {
    const withChest = applyTool(room(), { type: "marker", marker: "chest" }, 2, 1)!;
    const erased = applyTool(withChest, ERASE_TOOL, 2, 1)!;
    expect(erased.tiles[1 * 5 + 2]).toBe(TILE.Void);
    expect(erased.markers).toEqual([]);
  });
});
