import { mkdir, readFile, writeFile } from "node:fs/promises";
import { dirname, isAbsolute, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import {
  ALGORITHMS,
  BUILTIN_PREFABS,
  MARKER_KINDS,
  TILE,
  TILE_IDS,
  THEMES,
  generateLevel,
  type Algorithm,
  getSpawnRules,
  parseLevel,
  paintCell,
  renderAscii,
  serializeLevel,
  setMarker,
  validateLevel,
  type Level,
  type MarkerKind,
  type TileId,
} from "@dungeon/core";

const SCHEMA_PATH = fileURLToPath(new URL("../../../schemas/level.schema.json", import.meta.url));

export interface GenerateArgs {
  width: number;
  height: number;
  seed: number;
  algorithm?: Algorithm;
  theme?: string;
  depth?: number;
  name?: string;
  path?: string;
}

export interface CellEdit {
  x: number;
  y: number;
  tile?: TileId;
  /** A marker kind to place, or null to clear the marker. */
  marker?: MarkerKind | null;
}

/** Tool implementations, separated from the MCP transport so they can be tested directly. */
export function createHandlers(workspace: string) {
  /** Resolves a path relative to the workspace and refuses anything outside it. */
  const resolvePath = (path: string): string => {
    const full = resolve(workspace, path);
    const rel = relative(workspace, full);
    if (isAbsolute(rel) || rel.split(/[\\/]/)[0] === "..") {
      throw new Error(`path is outside the workspace (${workspace}): ${path}`);
    }
    return full;
  };

  const writeLevel = async (path: string, level: Level): Promise<string> => {
    const full = resolvePath(path);
    await mkdir(dirname(full), { recursive: true });
    await writeFile(full, serializeLevel(level), "utf8");
    return full;
  };

  const readLevel = async (path: string): Promise<Level> => parseLevel(await readFile(resolvePath(path), "utf8"));

  return {
    async generateLevel(args: GenerateArgs) {
      const level = generateLevel(args.algorithm ?? "rooms", args);
      const savedTo = args.path ? await writeLevel(args.path, level) : undefined;
      return { ...describeLevel(level), savedTo };
    },

    async loadLevel(args: { path: string }) {
      return describeLevel(await readLevel(args.path));
    },

    async validateLevel(args: { path: string }) {
      const issues = validateLevel(await readLevel(args.path));
      return { ok: issues.length === 0, issues };
    },

    async renderAscii(args: { path: string }) {
      return renderAscii(await readLevel(args.path));
    },

    /** Saves a level written by hand (or by an AI). Problems are reported but the file is still written. */
    async saveLevel(args: { path: string; level: Record<string, unknown> }) {
      const level = parseLevel(JSON.stringify(args.level));
      const savedTo = await writeLevel(args.path, level);
      return { ...describeLevel(level), savedTo };
    },

    /** Applies cell edits in order. Nothing is written if any edit fails. */
    async editCells(args: { path: string; edits: CellEdit[] }) {
      const level = await readLevel(args.path);
      args.edits.forEach((edit, i) => {
        try {
          if (edit.tile !== undefined) paintCell(level, edit.x, edit.y, edit.tile);
          if (edit.marker !== undefined) setMarker(level, edit.x, edit.y, edit.marker);
        } catch (error) {
          const reason = error instanceof Error ? error.message : String(error);
          throw new Error(`edit ${i} failed, file not changed: ${reason}`);
        }
      });
      const savedTo = await writeLevel(args.path, level);
      return { ...describeLevel(level), savedTo };
    },

    listThemes() {
      return {
        themes: THEMES.map((id) => ({
          id,
          spawnRules: getSpawnRules(id),
          prefabs: BUILTIN_PREFABS.filter((p) => p.themes.includes(id)).map((p) => ({
            id: p.id,
            minDepth: p.minDepth,
            // Infinity would serialise as null; leave it out when there is no upper limit.
            ...(Number.isFinite(p.maxDepth) ? { maxDepth: p.maxDepth } : {}),
            width: p.width,
            height: p.height,
          })),
        })),
        tiles: TILE_IDS,
        markers: MARKER_KINDS,
        stairsUnique: [TILE.StairsUp, TILE.StairsDown],
      };
    },

    async describeSchema(): Promise<string> {
      return readFile(SCHEMA_PATH, "utf8");
    },
  };
}

/** Compact summary plus validation and ASCII, the common response shape for level tools. */
function describeLevel(level: Level) {
  const markers: Record<string, number> = {};
  for (const m of level.markers) markers[m.kind] = (markers[m.kind] ?? 0) + 1;
  return {
    summary: {
      name: level.name,
      theme: level.theme,
      depth: level.depth,
      seed: level.seed,
      width: level.width,
      height: level.height,
      rooms: level.rooms.length,
      prefabs: level.prefabs.map((p) => p.id),
      doors: level.tiles.filter((t) => t === TILE.Door).length,
      markers,
    },
    issues: validateLevel(level),
    ascii: renderAscii(level),
  };
}
