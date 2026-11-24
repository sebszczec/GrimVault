/**
 * Level template data model. Semantic only: no art, no engine references.
 * Unreal maps each tile/marker ID to real assets via its own DataTable.
 */

export const SCHEMA_VERSION = 2;

/** Terrain / structure tiles. IDs are stable; they are part of the file format. */
export const TILE = {
  Void: "void",
  Floor: "floor",
  Wall: "wall",
  Door: "door",
  StairsUp: "stairs_up",
  StairsDown: "stairs_down",
  Water: "water",
  /** A wall with a light source on the face toward its one floor neighbour. Not walkable. */
  Torch: "torch",
} as const;
export type TileId = (typeof TILE)[keyof typeof TILE];

/** Walkable tiles for connectivity checks. */
export const WALKABLE: ReadonlySet<TileId> = new Set<TileId>([
  TILE.Floor,
  TILE.Door,
  TILE.StairsUp,
  TILE.StairsDown,
]);

/** Gameplay markers placed on top of terrain. */
export const MARKER_KINDS = ["monster_pack", "chest", "shrine", "barrel", "boss", "player_start"] as const;
export type MarkerKind = (typeof MARKER_KINDS)[number];

export const TILE_IDS: readonly TileId[] = Object.values(TILE);

export interface Marker {
  kind: MarkerKind;
  x: number;
  y: number;
  /** Free-form tags, e.g. ["quest"] or ["depth:3"]. */
  tags?: string[];
}

export interface Point {
  x: number;
  y: number;
}

export interface Rect {
  x: number;
  y: number;
  w: number;
  h: number;
}

/** A prefab stamped into the level; the rect is its top-left corner and size. */
export interface PlacedPrefab extends Rect {
  id: string;
}

export interface Level {
  schemaVersion: typeof SCHEMA_VERSION;
  /** Human-readable name. */
  name: string;
  /** Theme ID, e.g. "cathedral", "catacombs", "caves", "hell". */
  theme: string;
  depth: number;
  seed: number;
  width: number;
  height: number;
  /** Row-major tile grid, length = width * height. */
  tiles: TileId[];
  rooms: Rect[];
  prefabs: PlacedPrefab[];
  markers: Marker[];
}

export function createEmptyLevel(
  width: number,
  height: number,
  options: { name?: string; theme?: string; depth?: number; seed?: number } = {},
): Level {
  return {
    schemaVersion: SCHEMA_VERSION,
    name: options.name ?? "Untitled",
    theme: options.theme ?? "cathedral",
    depth: options.depth ?? 1,
    seed: options.seed ?? 0,
    width,
    height,
    tiles: new Array<TileId>(width * height).fill(TILE.Void),
    rooms: [],
    prefabs: [],
    markers: [],
  };
}

export function tileIndex(level: Level, x: number, y: number): number {
  return y * level.width + x;
}

export function getTile(level: Level, x: number, y: number): TileId {
  if (x < 0 || y < 0 || x >= level.width || y >= level.height) return TILE.Void;
  return level.tiles[tileIndex(level, x, y)];
}

export function setTile(level: Level, x: number, y: number, tile: TileId): void {
  if (x < 0 || y < 0 || x >= level.width || y >= level.height) {
    throw new RangeError(`setTile out of bounds: (${x}, ${y})`);
  }
  level.tiles[tileIndex(level, x, y)] = tile;
}
