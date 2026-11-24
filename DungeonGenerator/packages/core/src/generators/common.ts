import type { Rng } from "../rng.js";
import {
  TILE,
  WALKABLE,
  getTile,
  setTile,
  type Level,
  type Point,
  type Rect,
  type TileId,
} from "../model.js";
import { carvePath, findPath, walkingDistances } from "../pathing.js";
import { prefabCells, prefabsFor, type Prefab } from "../prefabs.js";
import { getSpawnRules, getTorchRule } from "../spawn.js";

/** Parameters shared by every generator. */
export interface CommonParams {
  width: number;
  height: number;
  seed: number;
  theme?: string;
  depth?: number;
  name?: string;
  /** How many random prefab placements to try. */
  prefabAttempts?: number;
  /** Upper limit on prefabs per level. */
  maxPrefabs?: number;
}

export const COMMON_DEFAULTS = {
  theme: "cathedral",
  depth: 1,
  prefabAttempts: 12,
  maxPrefabs: 3,
} as const;

export interface FinishOptions {
  /**
   * Open-ground zones. Each zone with walkable ground gets an anchor: the walkable
   * cell nearest its centre. Anchors hold the stairs and act as corridor and prefab
   * targets. Spawn rules run once per zone.
   */
  zones: Rect[];
  /** Cells that prefab routing must not cross (prefab interiors, room outlines). */
  blocked: Uint8Array;
  /** Where prefab corridors may end. Defaults to the zone anchors. */
  prefabTargets?: Point[];
  rng: Rng;
  prefabAttempts: number;
  maxPrefabs: number;
}

/**
 * Everything after the layout is carved: prefabs, walls, stairs and spawns.
 * Generators differ only in how they carve the open ground.
 */
export function finishLevel(level: Level, options: FinishOptions): void {
  const anchors = options.zones.flatMap((zone) => {
    const anchor = anchorFor(level, zone);
    return anchor ? [anchor] : [];
  });
  const targets = options.prefabTargets ?? anchors;
  placePrefabs(level, options.blocked, options.rng, targets, options.prefabAttempts, options.maxPrefabs);
  widenPassages(level, options.blocked);
  addWalls(level);
  placeStairs(level, anchors);
  placeSpawns(level, options.zones, options.rng);
  // Last, so the rest of the level is the same as without torches for a given seed.
  placeTorches(level, options.rng);
}

/** The walkable cell nearest the zone's centre, or null when the zone has no walkable ground. */
export function anchorFor(level: Level, zone: Rect): Point | null {
  const c = center(zone);
  let best: Point | null = null;
  let bestDistance = Infinity;
  for (let y = zone.y; y < zone.y + zone.h; y++) {
    for (let x = zone.x; x < zone.x + zone.w; x++) {
      if (!WALKABLE.has(getTile(level, x, y))) continue;
      const d = Math.abs(x - c.x) + Math.abs(y - c.y);
      if (d < bestDistance) {
        bestDistance = d;
        best = { x, y };
      }
    }
  }
  return best;
}

export function center(r: Rect): Point {
  return { x: r.x + Math.floor(r.w / 2), y: r.y + Math.floor(r.h / 2) };
}

export function inRect(r: Rect, x: number, y: number): boolean {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

export function overlapsWithMargin(a: Rect, b: Rect, margin: number): boolean {
  return (
    a.x < b.x + b.w + margin &&
    b.x < a.x + a.w + margin &&
    a.y < b.y + b.h + margin &&
    b.y < a.y + a.h + margin
  );
}

/** Carves a room's interior. The outline stays void, so its walls and doors can be placed on it. */
export function carveRoom(level: Level, r: Rect): void {
  for (let y = r.y + 1; y < r.y + r.h - 1; y++) {
    for (let x = r.x + 1; x < r.x + r.w - 1; x++) setTile(level, x, y, TILE.Floor);
  }
}

/**
 * Carves every room and joins consecutive rooms with a corridor. Each corridor starts
 * and ends at a door cut into the room side that faces the other room. Corridors and
 * later prefab routes never cross a room outline, so a room's only openings are its doors.
 */
export function joinRooms(level: Level, rng: Rng): { blocked: Uint8Array; doorways: Point[] } {
  const blocked = new Uint8Array(level.width * level.height);
  for (const room of level.rooms) {
    carveRoom(level, room);
    setRectBlocked(blocked, level.width, room, 1);
  }

  const doorways: Point[] = [];
  for (let i = 1; i < level.rooms.length; i++) {
    const a = level.rooms[i - 1];
    const b = level.rooms[i];
    const from = placeDoor(level, a, sideToward(a, b), rng);
    const to = placeDoor(level, b, sideToward(b, a), rng);
    if (!carvePath(level, blocked, from.outside, to.outside)) throw new Error("failed to connect rooms");
    doorways.push(from.outside, to.outside);
  }
  return { blocked, doorways };
}

/** Places prefabs in free space and routes a corridor from each entrance to a random target. */
export function placePrefabs(
  level: Level,
  blocked: Uint8Array,
  rng: Rng,
  targets: Point[],
  attempts: number,
  maxPrefabs: number,
): void {
  const eligible = prefabsFor(level.theme, level.depth);
  if (eligible.length === 0 || targets.length === 0) return;

  for (let attempt = 0; attempt < attempts && level.prefabs.length < maxPrefabs; attempt++) {
    const prefab = rng.pick(eligible);
    const maxX = level.width - prefab.width - 1;
    const maxY = level.height - prefab.height - 1;
    if (maxX < 1 || maxY < 1) continue;

    const rect: Rect = { x: rng.int(1, maxX), y: rng.int(1, maxY), w: prefab.width, h: prefab.height };
    if (!isFreeForPrefab(level, rect)) continue;

    const entrance: Point = { x: rect.x + prefab.entrance.x, y: rect.y + prefab.entrance.y };
    const target = rng.pick(targets);

    // Block the prefab interior while routing; the entrance stays open.
    setRectBlocked(blocked, level.width, rect, 1);
    blocked[entrance.y * level.width + entrance.x] = 0;
    const path = findPath(level, blocked, entrance, target);
    if (!path) {
      setRectBlocked(blocked, level.width, rect, 0);
      continue;
    }

    stampPrefab(level, prefab, rect);
    for (const idx of path) level.tiles[idx] = TILE.Floor;
    level.prefabs.push({ id: prefab.id, ...rect });
  }
}

/** Stairs: up at the first anchor, down at the anchor farthest from it by walking distance. */
export function placeStairs(level: Level, anchors: Point[]): void {
  if (anchors.length === 0) throw new Error("no open ground to place stairs");
  const start = anchors[0];
  setTile(level, start.x, start.y, TILE.StairsUp);
  level.markers.push({ kind: "player_start", x: start.x, y: start.y });

  const distances = walkingDistances(level, start);
  const candidates = anchors.length > 1 ? anchors.slice(1) : freeFloor(level);
  let best: Point | null = null;
  let bestDistance = 0;
  for (const c of candidates) {
    const d = distances[c.y * level.width + c.x];
    if (d > bestDistance) {
      bestDistance = d;
      best = c;
    }
  }
  if (!best) throw new Error("no reachable cell for down stairs");
  setTile(level, best.x, best.y, TILE.StairsDown);
}

/** Spawn markers per theme rules, in every zone except the start and stairs zones. */
export function placeSpawns(level: Level, zones: Rect[], rng: Rng): void {
  const rules = getSpawnRules(level.theme);
  const downIdx = level.tiles.indexOf(TILE.StairsDown);
  const down: Point = { x: downIdx % level.width, y: Math.floor(downIdx / level.width) };
  const start = findStartPoint(level);

  for (const zone of zones) {
    if (inRect(zone, down.x, down.y) || inRect(zone, start.x, start.y)) continue;
    for (const rule of rules) {
      if (level.depth < (rule.minDepth ?? 1) || level.depth > (rule.maxDepth ?? Infinity)) continue;
      if (!rng.chance(rule.chance)) continue;
      const cell = randomFreeFloor(level, zone, rng);
      if (cell) level.markers.push({ kind: rule.kind, x: cell.x, y: cell.y });
    }
  }
}

/**
 * Turns a few walls into torches, per the theme's torch rule. A torch sits in the middle of
 * a straight wall run (wall on both sides along the run) with floor on exactly one side, so
 * its light faces one room and never a corner, a wall end or a door. Candidates are tried in
 * random order and skipped when too close to a torch already placed.
 */
export function placeTorches(level: Level, rng: Rng): void {
  const rule = getTorchRule(level.theme);
  const candidates: Point[] = [];
  let walkable = 0;
  for (let y = 0; y < level.height; y++) {
    for (let x = 0; x < level.width; x++) {
      const tile = getTile(level, x, y);
      if (WALKABLE.has(tile)) walkable++;
      if (tile === TILE.Wall && isTorchSpot(level, x, y)) candidates.push({ x, y });
    }
  }
  const budget = candidates.length === 0 ? 0 : Math.max(1, Math.round(walkable / rule.cellsPerTorch));

  const placed: Point[] = [];
  for (let i = 0; i < candidates.length && placed.length < budget; i++) {
    // Partial Fisher-Yates: candidates[i] becomes a random pick from the ones not tried yet.
    const j = rng.int(i, candidates.length - 1);
    [candidates[i], candidates[j]] = [candidates[j], candidates[i]];
    const c = candidates[i];
    if (placed.some((p) => Math.max(Math.abs(p.x - c.x), Math.abs(p.y - c.y)) < rule.minSpacing)) continue;
    setTile(level, c.x, c.y, TILE.Torch);
    placed.push(c);
  }
}

/** A wall cell with floor on exactly one orthogonal side, nothing walkable opposite, and wall along the run. */
function isTorchSpot(level: Level, x: number, y: number): boolean {
  const sides: Point[] = [
    { x: 1, y: 0 },
    { x: -1, y: 0 },
    { x: 0, y: 1 },
    { x: 0, y: -1 },
  ];
  const open = sides.filter((d) => getTile(level, x + d.x, y + d.y) === TILE.Floor);
  if (open.length !== 1) return false;
  const d = open[0];
  if (WALKABLE.has(getTile(level, x - d.x, y - d.y))) return false;
  // Along the run: the two cells perpendicular to the open side.
  return getTile(level, x + d.y, y + d.x) === TILE.Wall && getTile(level, x - d.y, y - d.x) === TILE.Wall;
}

type Side = "left" | "right" | "top" | "bottom";

/**
 * The side of `from` that faces `to`: left or right when their x ranges are apart,
 * otherwise top or bottom. Rooms never overlap, so one of the two always holds.
 */
function sideToward(from: Rect, to: Rect): Side {
  const xApart = from.x + from.w <= to.x || to.x + to.w <= from.x;
  if (xApart) return to.x > from.x ? "right" : "left";
  return to.y > from.y ? "bottom" : "top";
}

/** Share of new room entrances that are 3-cell archways; the rest are single doors (chokepoints). */
const ARCHWAY_CHANCE = 2 / 3;

/**
 * Cuts an entrance into one side of a room, never at a corner: a 3-cell open archway or
 * a single door. A new entrance keeps two cells of wall from any other on that side, so
 * every door has wall on both sides. An entrance already on that side is reused, as two
 * corridors may share one.
 */
function placeDoor(level: Level, room: Rect, side: Side, rng: Rng): { door: Point; outside: Point } {
  const vertical = side === "left" || side === "right";
  const fixed =
    side === "left" ? room.x : side === "right" ? room.x + room.w - 1 : side === "top" ? room.y : room.y + room.h - 1;
  const step = side === "right" || side === "bottom" ? 1 : -1;
  const first = (vertical ? room.y : room.x) + 1;
  const last = (vertical ? room.y + room.h : room.x + room.w) - 2;
  const at = (p: number): Point => (vertical ? { x: fixed, y: p } : { x: p, y: fixed });
  // Outline cells are void until an entrance is cut, so anything else there is an entrance.
  const isOpening = (p: number): boolean => {
    const tile = getTile(level, at(p).x, at(p).y);
    return tile === TILE.Door || tile === TILE.Floor;
  };
  const clear = (p: number): boolean => {
    for (let q = p - 2; q <= p + 2; q++) if (isOpening(q)) return false;
    return true;
  };

  let archway = rng.chance(ARCHWAY_CHANCE);
  let usable: number[] = [];
  for (let p = first; p <= last; p++) if (isOpening(p)) usable.push(p);
  const reuse = usable.length > 0;
  if (!reuse) {
    if (archway) for (let p = first + 1; p <= last - 1; p++) if (clear(p)) usable.push(p);
    if (usable.length === 0) {
      // The side is too short (or too crowded) for an archway.
      archway = false;
      for (let p = first; p <= last; p++) if (clear(p)) usable.push(p);
    }
  }
  if (usable.length === 0) throw new Error("no room for a door on this side");

  const p = rng.pick(usable);
  const door = at(p);
  if (!reuse) {
    if (archway) {
      for (let q = p - 1; q <= p + 1; q++) setTile(level, at(q).x, at(q).y, TILE.Floor);
    } else {
      setTile(level, door.x, door.y, TILE.Door);
    }
  }
  const outside = vertical ? { x: fixed + step, y: p } : { x: p, y: fixed + step };
  return { door, outside };
}

/** Corridors and cave passages narrower than this many cells get widened. */
const MIN_PASSAGE = 3;
/** Safety cap on widening passes; real levels settle in two or three. */
const MAX_WIDEN_PASSES = 8;

/**
 * Makes every passage at least MIN_PASSAGE cells wide, so fights have room. A walkable cell
 * whose horizontal or vertical run of walkable cells is shorter than MIN_PASSAGE opens all
 * its void neighbours (8-neighbourhood), except blocked cells (room and prefab outlines,
 * which keep their walls and entrances) and the map border (which walls still need).
 * A 1-cell corridor becomes 3 wide, with bends filled in. Room interiors are wider, so they are left as they are.
 * Repeated until nothing changes, so a corridor along a room outline (which cannot open on
 * that side) grows away from it instead of staying 2 wide.
 */
export function widenPassages(level: Level, blocked: Uint8Array): void {
  for (let pass = 0; pass < MAX_WIDEN_PASSES && widenOnce(level, blocked); pass++);
}

/** One widening pass; true when it opened any cell. */
function widenOnce(level: Level, blocked: Uint8Array): boolean {
  const { width, height } = level;
  const snapshot = level.tiles.slice();
  let changed = false;
  const open = (x: number, y: number): boolean =>
    x >= 0 && y >= 0 && x < width && y < height && WALKABLE.has(snapshot[y * width + x]);
  const run = (x: number, y: number, dx: number, dy: number): number => {
    let n = 1;
    for (let k = 1; open(x + dx * k, y + dy * k) && n < MIN_PASSAGE; k++) n++;
    for (let k = 1; open(x - dx * k, y - dy * k) && n < MIN_PASSAGE; k++) n++;
    return n;
  };

  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      if (snapshot[y * width + x] !== TILE.Floor) continue;
      if (run(x, y, 1, 0) >= MIN_PASSAGE && run(x, y, 0, 1) >= MIN_PASSAGE) continue;
      for (let ny = y - 1; ny <= y + 1; ny++) {
        for (let nx = x - 1; nx <= x + 1; nx++) {
          if (nx < 1 || ny < 1 || nx >= width - 1 || ny >= height - 1) continue;
          const n = ny * width + nx;
          if (!blocked[n] && level.tiles[n] === TILE.Void) {
            level.tiles[n] = TILE.Floor;
            changed = true;
          }
        }
      }
    }
  }
  return changed;
}

/** Any void tile touching walkable ground (8-neighbourhood) becomes a wall. */
export function addWalls(level: Level): void {
  const snapshot = level.tiles.slice();
  for (let y = 0; y < level.height; y++) {
    for (let x = 0; x < level.width; x++) {
      if (snapshot[y * level.width + x] !== TILE.Void) continue;
      if (touchesWalkable(level, snapshot, x, y)) setTile(level, x, y, TILE.Wall);
    }
  }
}

function isFreeForPrefab(level: Level, rect: Rect): boolean {
  for (let y = rect.y; y < rect.y + rect.h; y++) {
    for (let x = rect.x; x < rect.x + rect.w; x++) {
      if (getTile(level, x, y) !== TILE.Void) return false;
    }
  }
  // 3 tiles of room around it, so a 3-wide corridor fits past (see widenPassages).
  if (level.rooms.some((r) => overlapsWithMargin(r, rect, 3))) return false;
  return !level.prefabs.some((p) => overlapsWithMargin(p, rect, 3));
}

function stampPrefab(level: Level, prefab: Prefab, rect: Rect): void {
  for (const cell of prefabCells(prefab)) {
    const x = rect.x + cell.x;
    const y = rect.y + cell.y;
    setTile(level, x, y, cell.tile);
    if (cell.marker) level.markers.push({ kind: cell.marker, x, y });
  }
}

function setRectBlocked(blocked: Uint8Array, width: number, rect: Rect, value: 0 | 1): void {
  for (let y = rect.y; y < rect.y + rect.h; y++) {
    for (let x = rect.x; x < rect.x + rect.w; x++) blocked[y * width + x] = value;
  }
}

function touchesWalkable(level: Level, tiles: readonly TileId[], x: number, y: number): boolean {
  for (let dy = -1; dy <= 1; dy++) {
    for (let dx = -1; dx <= 1; dx++) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= level.width || ny >= level.height) continue;
      if (WALKABLE.has(tiles[ny * level.width + nx])) return true;
    }
  }
  return false;
}

/** Floor cells without a marker, so stairs never replace a door or a prefab's contents. */
function freeFloor(level: Level): Point[] {
  const cells: Point[] = [];
  for (let y = 0; y < level.height; y++) {
    for (let x = 0; x < level.width; x++) {
      if (getTile(level, x, y) !== TILE.Floor) continue;
      if (level.markers.some((m) => m.x === x && m.y === y)) continue;
      cells.push({ x, y });
    }
  }
  return cells;
}

function findStartPoint(level: Level): Point {
  const idx = level.tiles.indexOf(TILE.StairsUp);
  return { x: idx % level.width, y: Math.floor(idx / level.width) };
}

function randomFreeFloor(level: Level, zone: Rect, rng: Rng): Point | null {
  for (let attempt = 0; attempt < 8; attempt++) {
    const x = rng.int(zone.x, zone.x + zone.w - 1);
    const y = rng.int(zone.y, zone.y + zone.h - 1);
    if (getTile(level, x, y) === TILE.Floor && !level.markers.some((m) => m.x === x && m.y === y)) {
      return { x, y };
    }
  }
  return null;
}
