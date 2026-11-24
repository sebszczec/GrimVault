import { TILE, type MarkerKind, type TileId } from "@dungeon/core";

/** Placeholder colours for design only. Real art lives in Unreal; these never reach exported data. */
export const TILE_COLORS: Record<TileId, string> = {
  [TILE.Void]: "#050507",
  [TILE.Floor]: "#3b3a46",
  [TILE.Wall]: "#8b8f9c",
  [TILE.Door]: "#a86b3c",
  [TILE.StairsUp]: "#4ade80",
  [TILE.StairsDown]: "#f87171",
  [TILE.Water]: "#2563eb",
  [TILE.Torch]: "#e89a3c",
};

export const MARKER_STYLE: Record<MarkerKind, { color: string; label: string }> = {
  monster_pack: { color: "#fb923c", label: "M" },
  chest: { color: "#facc15", label: "C" },
  shrine: { color: "#c084fc", label: "S" },
  barrel: { color: "#a3a3a3", label: "b" },
  boss: { color: "#ef4444", label: "X" },
  player_start: { color: "#f4f4f5", label: "@" },
};

export const BACKGROUND_COLOR = "#09090b";

/** Tiles with a name the editor does not know (from a hand-edited file); the validator reports them. */
export const UNKNOWN_TILE_COLOR = "#d946ef";
