import { createRng, type Rng } from "../rng.js";
import { TILE, createEmptyLevel, type Level, type Rect } from "../model.js";
import { COMMON_DEFAULTS, finishLevel, type CommonParams } from "./common.js";

export interface CaveParams extends CommonParams {
  /** Chance that a starting cell is open. Around 0.45 gives organic caves. */
  fillRatio?: number;
  /** Smoothing passes of the cellular automaton. */
  smoothSteps?: number;
  /** Smallest acceptable open area, as a share of the whole map. */
  minOpenRatio?: number;
  /** Side of the square zones that spawn rules run in (caves have no rooms). */
  zoneSize?: number;
}

const DEFAULTS = {
  fillRatio: 0.45,
  smoothSteps: 5,
  minOpenRatio: 0.2,
  zoneSize: 12,
  attempts: 20,
} as const;

/**
 * Cave layout: a cellular automaton smooths random noise into organic open ground.
 * Only the largest connected region is kept, so every open tile is reachable.
 */
export function generateCave(params: CaveParams): Level {
  const { width, height, seed } = params;
  const theme = params.theme ?? COMMON_DEFAULTS.theme;
  const depth = params.depth ?? COMMON_DEFAULTS.depth;
  const fillRatio = params.fillRatio ?? DEFAULTS.fillRatio;
  const steps = params.smoothSteps ?? DEFAULTS.smoothSteps;
  const minOpen = Math.floor(width * height * (params.minOpenRatio ?? DEFAULTS.minOpenRatio));
  const zoneSize = params.zoneSize ?? DEFAULTS.zoneSize;

  const rng = createRng(seed);
  const level = createEmptyLevel(width, height, { name: params.name, theme, depth, seed });

  let open: Uint8Array | null = null;
  for (let attempt = 0; attempt < DEFAULTS.attempts && !open; attempt++) {
    const region = largestRegion(smooth(rng, width, height, fillRatio, steps), width, height);
    if (countOnes(region) >= minOpen) open = region;
  }
  if (!open) throw new Error(`cave: no open region of at least ${minOpen} tiles in ${width}x${height}`);

  for (let i = 0; i < open.length; i++) {
    level.tiles[i] = open[i] ? TILE.Floor : TILE.Void;
  }

  finishLevel(level, {
    zones: zoneGrid(width, height, zoneSize),
    blocked: new Uint8Array(width * height),
    rng,
    prefabAttempts: params.prefabAttempts ?? COMMON_DEFAULTS.prefabAttempts,
    maxPrefabs: params.maxPrefabs ?? COMMON_DEFAULTS.maxPrefabs,
  });
  return level;
}

/** Random noise, then cellular-automaton smoothing. The outer border is always solid. */
function smooth(rng: Rng, width: number, height: number, fillRatio: number, steps: number): Uint8Array {
  let grid = new Uint8Array(width * height);
  for (let y = 1; y < height - 1; y++) {
    for (let x = 1; x < width - 1; x++) grid[y * width + x] = rng.chance(fillRatio) ? 1 : 0;
  }

  for (let step = 0; step < steps; step++) {
    const next = new Uint8Array(width * height);
    for (let y = 1; y < height - 1; y++) {
      for (let x = 1; x < width - 1; x++) {
        // A cell becomes solid when 5 or more of its 8 neighbours are solid (the 4-5 rule).
        next[y * width + x] = openNeighbours(grid, width, height, x, y) >= 4 ? 1 : 0;
      }
    }
    grid = next;
  }
  return grid;
}

function openNeighbours(grid: Uint8Array, width: number, height: number, x: number, y: number): number {
  let count = 0;
  for (let dy = -1; dy <= 1; dy++) {
    for (let dx = -1; dx <= 1; dx++) {
      if (dx === 0 && dy === 0) continue;
      const nx = x + dx;
      const ny = y + dy;
      if (nx >= 0 && ny >= 0 && nx < width && ny < height) count += grid[ny * width + nx];
    }
  }
  return count;
}

/** Keeps only the largest 4-connected open region; everything else becomes solid. */
function largestRegion(grid: Uint8Array, width: number, height: number): Uint8Array {
  const label = new Int32Array(width * height).fill(-1);
  let best: number[] = [];
  for (let start = 0; start < grid.length; start++) {
    if (!grid[start] || label[start] !== -1) continue;
    const component: number[] = [start];
    label[start] = start;
    for (let head = 0; head < component.length; head++) {
      const idx = component[head];
      const x = idx % width;
      const y = Math.floor(idx / width);
      for (const [nx, ny] of [
        [x + 1, y],
        [x - 1, y],
        [x, y + 1],
        [x, y - 1],
      ] as const) {
        if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
        const n = ny * width + nx;
        if (!grid[n] || label[n] !== -1) continue;
        label[n] = start;
        component.push(n);
      }
    }
    if (component.length > best.length) best = component;
  }

  const result = new Uint8Array(width * height);
  for (const idx of best) result[idx] = 1;
  return result;
}

function countOnes(grid: Uint8Array): number {
  let n = 0;
  for (const v of grid) n += v;
  return n;
}

/** The map cut into square zones; spawn rules run once per zone. */
function zoneGrid(width: number, height: number, size: number): Rect[] {
  const zones: Rect[] = [];
  for (let y = 0; y < height; y += size) {
    for (let x = 0; x < width; x += size) {
      zones.push({ x, y, w: Math.min(size, width - x), h: Math.min(size, height - y) });
    }
  }
  return zones;
}
