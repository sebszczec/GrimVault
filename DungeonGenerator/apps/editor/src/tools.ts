import { TILE, WALKABLE, paintCell, setMarker, type Level, type MarkerKind, type TileId } from "@dungeon/core";

export type Tool =
  | { type: "tile"; tile: TileId }
  | { type: "marker"; marker: MarkerKind }
  | { type: "erase" }
  | { type: "pan" };

export const ERASE_TOOL: Tool = { type: "erase" };
export const PAN_TOOL: Tool = { type: "pan" };

export const TILE_TOOLS: readonly { tile: TileId; label: string }[] = [
  { tile: TILE.Floor, label: "Floor" },
  { tile: TILE.Wall, label: "Wall" },
  { tile: TILE.Torch, label: "Torch" },
  { tile: TILE.Door, label: "Door" },
  { tile: TILE.Water, label: "Water" },
  { tile: TILE.StairsUp, label: "Stairs up" },
  { tile: TILE.StairsDown, label: "Stairs down" },
];

export const MARKER_TOOLS: readonly { marker: MarkerKind; label: string }[] = [
  { marker: "player_start", label: "Player start" },
  { marker: "monster_pack", label: "Monster pack" },
  { marker: "chest", label: "Chest" },
  { marker: "shrine", label: "Shrine" },
  { marker: "barrel", label: "Barrel" },
  { marker: "boss", label: "Boss" },
];

/**
 * Applies a tool to one cell. Returns a new level, or null when nothing would change.
 * Never mutates the input, so the store can keep the previous level for undo.
 */
export function applyTool(level: Level, tool: Tool, x: number, y: number): Level | null {
  if (tool.type === "pan") return null;
  if (x < 0 || y < 0 || x >= level.width || y >= level.height) return null;

  // The editing rules live in core (shared with the MCP edit_cells tool); edit a copy.
  const next: Level = { ...level, tiles: level.tiles.slice(), markers: level.markers.slice() };

  if (tool.type === "marker") {
    if (!WALKABLE.has(level.tiles[y * level.width + x])) return null;
    if (level.markers.some((m) => m.x === x && m.y === y && m.kind === tool.marker)) return null;
    setMarker(next, x, y, tool.marker);
    return next;
  }

  const target = tool.type === "erase" ? TILE.Void : tool.tile;
  return paintCell(next, x, y, target) ? next : null;
}
