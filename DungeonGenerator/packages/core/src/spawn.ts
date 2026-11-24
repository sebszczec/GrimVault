import type { MarkerKind } from "./model.js";

/** One chance to place a marker in each room (except the start and stairs rooms). */
export interface SpawnRule {
  kind: MarkerKind;
  chance: number;
  minDepth?: number;
  maxDepth?: number;
}

/** Diablo-1 themes: Cathedral, Catacombs, Caves, Hell. */
const SPAWN_RULES: Readonly<Record<string, readonly SpawnRule[]>> = {
  cathedral: [
    { kind: "monster_pack", chance: 0.7 },
    { kind: "chest", chance: 0.3 },
    { kind: "barrel", chance: 0.3 },
    { kind: "shrine", chance: 0.1 },
  ],
  catacombs: [
    { kind: "monster_pack", chance: 0.8 },
    { kind: "chest", chance: 0.25 },
    { kind: "barrel", chance: 0.3 },
  ],
  caves: [
    { kind: "monster_pack", chance: 0.9 },
    { kind: "chest", chance: 0.2 },
    { kind: "barrel", chance: 0.5 },
  ],
  hell: [
    { kind: "monster_pack", chance: 0.9 },
    { kind: "chest", chance: 0.3 },
    { kind: "shrine", chance: 0.15 },
    { kind: "boss", chance: 0.2, minDepth: 8 },
  ],
};

export const THEMES = Object.keys(SPAWN_RULES);

const FALLBACK_THEME = "cathedral";

/** Spawn rules for a theme; unknown themes fall back to Cathedral. */
export function getSpawnRules(theme: string): readonly SpawnRule[] {
  return SPAWN_RULES[theme] ?? SPAWN_RULES[FALLBACK_THEME];
}

/** How sparse wall torches are: about one per `cellsPerTorch` walkable cells, never closer than `minSpacing`. */
export interface TorchRule {
  cellsPerTorch: number;
  /** Minimum Chebyshev distance between two torches, in cells. */
  minSpacing: number;
}

/**
 * Torches are the main light (the sun is kept very faint), so each room gets one or two, with
 * dark stretches between their pools. Caves are darkest, Hell the least dark.
 */
const TORCH_RULES: Readonly<Record<string, TorchRule>> = {
  cathedral: { cellsPerTorch: 35, minSpacing: 5 },
  catacombs: { cellsPerTorch: 45, minSpacing: 5 },
  caves: { cellsPerTorch: 70, minSpacing: 6 },
  hell: { cellsPerTorch: 30, minSpacing: 4 },
};

/** Torch rule for a theme; unknown themes fall back to Cathedral. */
export function getTorchRule(theme: string): TorchRule {
  return TORCH_RULES[theme] ?? TORCH_RULES[FALLBACK_THEME];
}
