import { TILE, WALKABLE, type Level, type MarkerKind, type TileId } from "./model.js";

/**
 * Edits that follow the same rules as the editor GUI: stairs are unique,
 * and markers can only sit on walkable tiles. Both functions mutate `level`
 * in place and return whether anything changed.
 */

export function paintCell(level: Level, x: number, y: number, tile: TileId): boolean {
  if (!inBounds(level, x, y)) throw new RangeError(`paintCell out of bounds: (${x}, ${y})`);
  const idx = y * level.width + x;
  const removesMarkers = !WALKABLE.has(tile);
  if (level.tiles[idx] === tile && !(removesMarkers && hasMarkerAt(level, x, y))) return false;

  if (tile === TILE.StairsUp || tile === TILE.StairsDown) {
    const previous = level.tiles.indexOf(tile);
    if (previous !== -1 && previous !== idx) level.tiles[previous] = TILE.Floor;
  }
  level.tiles[idx] = tile;
  if (removesMarkers) removeMarkerAt(level, x, y);
  return true;
}

/** Sets or clears the marker at a cell. Only one player start is allowed. */
export function setMarker(level: Level, x: number, y: number, kind: MarkerKind | null): boolean {
  if (!inBounds(level, x, y)) throw new RangeError(`setMarker out of bounds: (${x}, ${y})`);
  if (kind === null) return removeMarkerAt(level, x, y);

  if (!WALKABLE.has(level.tiles[y * level.width + x])) {
    throw new Error(`cannot place ${kind} on a non-walkable tile at (${x}, ${y})`);
  }
  removeMarkerAt(level, x, y);
  if (kind === "player_start") {
    level.markers = level.markers.filter((m) => m.kind !== "player_start");
  }
  level.markers.push({ kind, x, y });
  return true;
}

function inBounds(level: Level, x: number, y: number): boolean {
  return x >= 0 && y >= 0 && x < level.width && y < level.height;
}

function hasMarkerAt(level: Level, x: number, y: number): boolean {
  return level.markers.some((m) => m.x === x && m.y === y);
}

function removeMarkerAt(level: Level, x: number, y: number): boolean {
  const before = level.markers.length;
  level.markers = level.markers.filter((m) => !(m.x === x && m.y === y));
  return level.markers.length !== before;
}
