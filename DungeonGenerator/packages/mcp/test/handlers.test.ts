import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { generateRoomsCorridors, serializeLevel, TILE } from "@dungeon/core";
import { createHandlers } from "../src/handlers.js";

let workspace: string;
let h: ReturnType<typeof createHandlers>;

beforeAll(async () => {
  workspace = await mkdtemp(join(tmpdir(), "dungeon-mcp-"));
  h = createHandlers(workspace);
});

afterAll(async () => {
  await rm(workspace, { recursive: true, force: true });
});

describe("generate_level and load_level", () => {
  it("generates, saves and loads back the same summary", async () => {
    const generated = await h.generateLevel({ width: 60, height: 40, seed: 11, theme: "catacombs", depth: 4, path: "gen.level.json" });
    expect(generated.issues).toEqual([]);
    expect(generated.savedTo).toBe(join(workspace, "gen.level.json"));

    const loaded = await h.loadLevel({ path: "gen.level.json" });
    expect(loaded.summary).toEqual(generated.summary);
    expect(loaded.ascii).toBe(generated.ascii);
  });

  it("returns an ASCII map with the requested size", async () => {
    const result = await h.generateLevel({ width: 30, height: 20, seed: 3 });
    const rows = result.ascii.split("\n");
    expect(rows).toHaveLength(20);
    expect(rows.every((row) => row.length === 30)).toBe(true);
  });
});

describe("workspace boundary", () => {
  it("refuses paths that escape the workspace", async () => {
    await expect(h.loadLevel({ path: "../outside.level.json" })).rejects.toThrow(/outside the workspace/);
    await expect(h.generateLevel({ width: 30, height: 20, seed: 1, path: "..\\x.json" })).rejects.toThrow(
      /outside the workspace/,
    );
  });
});

describe("save_level", () => {
  it("saves a hand-written level and reports unknown tile names", async () => {
    const level = JSON.parse(serializeLevel(generateRoomsCorridors({ width: 40, height: 30, seed: 5 })));
    level.tiles[0] = "lava";
    const result = await h.saveLevel({ path: "hand.level.json", level });
    expect(result.issues.map((i) => i.code)).toContain("unknown_tile");
    expect(await readFile(join(workspace, "hand.level.json"), "utf8")).toContain("lava");
  });

  it("refuses data that is not a level at all", async () => {
    await expect(h.saveLevel({ path: "bad.level.json", level: { schemaVersion: 1 } })).rejects.toThrow(
      /schemaVersion/,
    );
  });
});

describe("edit_cells", () => {
  it("applies valid edits and saves them", async () => {
    await h.generateLevel({ width: 40, height: 30, seed: 9, path: "edit.level.json" });
    const result = await h.editCells({
      path: "edit.level.json",
      edits: [{ x: 1, y: 1, tile: TILE.Wall }],
    });
    expect(result.ascii.split("\n")[1][1]).toBe("#");
  });

  it("writes nothing when an edit fails", async () => {
    await h.generateLevel({ width: 40, height: 30, seed: 10, path: "atomic.level.json" });
    const before = await readFile(join(workspace, "atomic.level.json"), "utf8");

    // Walls cannot hold markers, so this edit must fail.
    await expect(
      h.editCells({
        path: "atomic.level.json",
        edits: [
          { x: 0, y: 0, tile: TILE.Floor },
          { x: 0, y: 0, marker: "chest" },
          { x: 0, y: 0, tile: TILE.Wall, marker: "chest" },
        ],
      }),
    ).rejects.toThrow(/edit 2 failed, file not changed/);

    expect(await readFile(join(workspace, "atomic.level.json"), "utf8")).toBe(before);
  });
});

describe("validate_level", () => {
  it("reports ok for a generated level", async () => {
    await h.generateLevel({ width: 50, height: 40, seed: 21, path: "ok.level.json" });
    expect(await h.validateLevel({ path: "ok.level.json" })).toEqual({ ok: true, issues: [] });
  });
});

describe("discovery tools", () => {
  it("lists themes with their prefabs and spawn rules", () => {
    const { themes, tiles, markers } = h.listThemes();
    const cathedral = themes.find((t) => t.id === "cathedral");
    expect(cathedral?.prefabs.map((p) => p.id)).toContain("shrine-alcove");
    expect(cathedral?.spawnRules.length).toBeGreaterThan(0);
    expect(tiles).toContain("stairs_down");
    expect(markers).toContain("boss");
  });

  it("leaves out maxDepth for prefabs with no upper depth, instead of sending null", () => {
    const hell = JSON.parse(JSON.stringify(h.listThemes())).themes.find((t: { id: string }) => t.id === "hell");
    const vault = hell.prefabs.find((p: { id: string }) => p.id === "boss-vault");
    expect(vault).toBeDefined();
    expect("maxDepth" in vault).toBe(false);
  });

  it("returns the level JSON schema", async () => {
    const schema = JSON.parse(await h.describeSchema());
    expect(schema.title).toBe("Dungeon level template");
    expect(schema.properties.schemaVersion.const).toBe(2);
  });
});
