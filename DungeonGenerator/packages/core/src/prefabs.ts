import { TILE, type MarkerKind, type Point, type TileId } from "./model.js";

/**
 * Hand-authored set pieces. Each row character is one cell:
 *   #  wall          .  floor          +  door          ~  water
 *   (space)  untouched, stays void
 *   E  entrance: floor on the border, where corridors connect to the prefab
 *   m  monster pack   c  chest   s  shrine   b  barrel   B  boss
 * Marker characters are floor cells with a marker on top.
 */
interface Cell {
  tile: TileId;
  marker?: MarkerKind;
}

const CELLS = new Map<string, Cell>([
  ["#", { tile: TILE.Wall }],
  [".", { tile: TILE.Floor }],
  ["+", { tile: TILE.Door }],
  ["~", { tile: TILE.Water }],
  [" ", { tile: TILE.Void }],
  ["E", { tile: TILE.Floor }],
  ["m", { tile: TILE.Floor, marker: "monster_pack" }],
  ["c", { tile: TILE.Floor, marker: "chest" }],
  ["s", { tile: TILE.Floor, marker: "shrine" }],
  ["b", { tile: TILE.Floor, marker: "barrel" }],
  ["B", { tile: TILE.Floor, marker: "boss" }],
]);

export interface PrefabDefinition {
  id: string;
  themes: string[];
  minDepth?: number;
  maxDepth?: number;
  rows: string[];
}

export interface Prefab {
  id: string;
  themes: readonly string[];
  minDepth: number;
  maxDepth: number;
  width: number;
  height: number;
  rows: readonly string[];
  entrance: Point;
}

/** Validates a prefab definition and returns it in its checked form. Throws on invalid input. */
export function definePrefab(def: PrefabDefinition): Prefab {
  const fail = (message: string): never => {
    throw new Error(`prefab ${def.id}: ${message}`);
  };

  if (def.rows.length === 0) fail("no rows");
  const width = def.rows[0].length;
  const height = def.rows.length;
  if (def.rows.some((row) => row.length !== width)) fail("rows have different lengths");

  let entrance: Point | undefined;
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const ch = def.rows[y][x];
      if (!CELLS.has(ch)) fail(`unknown character "${ch}" at (${x}, ${y})`);
      if (ch === "E") {
        if (entrance) fail("more than one entrance E");
        entrance = { x, y };
      }
    }
  }
  if (!entrance) throw new Error(`prefab ${def.id}: missing entrance "E"`);

  const { x, y } = entrance;
  const onBorder = x === 0 || x === width - 1 || y === 0 || y === height - 1;
  const isCorner = (x === 0 || x === width - 1) && (y === 0 || y === height - 1);
  if (!onBorder || isCorner) fail("entrance E must be on the border, not in a corner");

  // The cell just inside the entrance must be open, or the interior is cut off.
  const inX = x === 0 ? 1 : x === width - 1 ? x - 1 : x;
  const inY = y === 0 ? 1 : y === height - 1 ? y - 1 : y;
  if (def.rows[inY][inX] === "#" || def.rows[inY][inX] === " ") {
    fail("cell inside the entrance must be floor, door or marker");
  }

  return {
    id: def.id,
    themes: def.themes,
    minDepth: def.minDepth ?? 1,
    maxDepth: def.maxDepth ?? Number.POSITIVE_INFINITY,
    width,
    height,
    rows: def.rows,
    entrance,
  };
}

export interface PrefabCell {
  /** Offset from the prefab's top-left corner. */
  x: number;
  y: number;
  tile: TileId;
  marker?: MarkerKind;
}

/** Every non-void cell of a prefab, with its tile and optional marker. */
export function prefabCells(prefab: Prefab): PrefabCell[] {
  const cells: PrefabCell[] = [];
  for (let y = 0; y < prefab.height; y++) {
    for (let x = 0; x < prefab.width; x++) {
      const cell = CELLS.get(prefab.rows[y][x]);
      if (!cell || cell.tile === TILE.Void) continue;
      cells.push({ x, y, tile: cell.tile, marker: cell.marker });
    }
  }
  return cells;
}

export const BUILTIN_PREFABS: readonly Prefab[] = [
  definePrefab({
    id: "shrine-alcove",
    themes: ["cathedral", "catacombs"],
    maxDepth: 10,
    rows: ["#######", "#.....#", "#..s..#", "#.....#", "###E###"],
  }),
  definePrefab({
    id: "barrel-cellar",
    themes: ["cathedral", "catacombs", "caves"],
    maxDepth: 6,
    rows: ["######", "#b..b#", "#..c.#", "#....#", "##E###"],
  }),
  definePrefab({
    id: "boss-vault",
    themes: ["catacombs", "hell"],
    minDepth: 5,
    rows: [
      "#########",
      "#.......#",
      "#.B.....#",
      "#.......#",
      "#.......#",
      "#.......#",
      "####E####",
    ],
  }),
];

/** Built-in prefabs allowed for a theme at a given depth. */
export function prefabsFor(theme: string, depth: number): Prefab[] {
  return BUILTIN_PREFABS.filter(
    (p) => p.themes.includes(theme) && depth >= p.minDepth && depth <= p.maxDepth,
  );
}
