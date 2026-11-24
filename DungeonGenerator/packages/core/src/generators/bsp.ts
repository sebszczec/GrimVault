import { createRng, type Rng } from "../rng.js";
import { createEmptyLevel, type Level, type Rect } from "../model.js";
import { COMMON_DEFAULTS, finishLevel, joinRooms, type CommonParams } from "./common.js";

export interface BspParams extends CommonParams {
  /** How many times the map is split in two. More splits give more, smaller rooms. */
  splitDepth?: number;
  /** Smallest side of a leaf region. Must be at least minRoomSize + 2 * roomMargin. */
  minLeafSize?: number;
  minRoomSize?: number;
  /** Empty tiles kept between a room and its leaf boundary. */
  roomMargin?: number;
}

const DEFAULTS = {
  splitDepth: 4,
  minLeafSize: 12,
  // Includes the outline, so interiors are at least 5 cells.
  minRoomSize: 7,
  // Rooms in neighbouring leaves end up at least 4 tiles apart, so a 3-wide corridor fits between them.
  roomMargin: 2,
} as const;

/**
 * Binary space partitioning: split the map into leaf regions, put one room in each
 * leaf, then join rooms in tree order with corridors. Consecutive rooms are close
 * in space, so the corridors stay short.
 */
export function generateBsp(params: BspParams): Level {
  const { width, height, seed } = params;
  const theme = params.theme ?? COMMON_DEFAULTS.theme;
  const depth = params.depth ?? COMMON_DEFAULTS.depth;
  const splitDepth = params.splitDepth ?? DEFAULTS.splitDepth;
  const minLeaf = params.minLeafSize ?? DEFAULTS.minLeafSize;
  const minRoom = params.minRoomSize ?? DEFAULTS.minRoomSize;
  const margin = params.roomMargin ?? DEFAULTS.roomMargin;
  if (minLeaf < minRoom + 2 * margin) {
    throw new Error(`bsp: minLeafSize ${minLeaf} is too small for rooms of ${minRoom} with margin ${margin}`);
  }

  // Leaves start 2 tiles in, so with the room margin corridors can pass rooms at the map edge.
  if (width - 4 < minRoom + 2 * margin || height - 4 < minRoom + 2 * margin) {
    throw new Error(`bsp: ${width}x${height} is too small for a room`);
  }

  const rng = createRng(seed);
  const level = createEmptyLevel(width, height, { name: params.name, theme, depth, seed });

  const leaves = splitRegion(rng, { x: 2, y: 2, w: width - 4, h: height - 4 }, splitDepth, minLeaf);
  level.rooms = leaves.map((leaf) => placeRoomIn(rng, leaf, margin, minRoom));
  const { blocked, doorways } = joinRooms(level, rng);

  finishLevel(level, {
    zones: level.rooms,
    blocked,
    prefabTargets: doorways,
    rng,
    prefabAttempts: params.prefabAttempts ?? COMMON_DEFAULTS.prefabAttempts,
    maxPrefabs: params.maxPrefabs ?? COMMON_DEFAULTS.maxPrefabs,
  });
  return level;
}

/** Recursively splits a region in two, in tree order, until depth runs out or a side is too small. */
function splitRegion(rng: Rng, region: Rect, depthLeft: number, minLeaf: number): Rect[] {
  if (depthLeft === 0) return [region];

  const canSplitH = region.h >= 2 * minLeaf; // cut along y
  const canSplitV = region.w >= 2 * minLeaf; // cut along x
  if (!canSplitH && !canSplitV) return [region];

  const cutHorizontally = canSplitH && (!canSplitV || (region.h === region.w ? rng.chance(0.5) : region.h > region.w));
  if (cutHorizontally) {
    const top = rng.int(minLeaf, region.h - minLeaf);
    return [
      ...splitRegion(rng, { x: region.x, y: region.y, w: region.w, h: top }, depthLeft - 1, minLeaf),
      ...splitRegion(rng, { x: region.x, y: region.y + top, w: region.w, h: region.h - top }, depthLeft - 1, minLeaf),
    ];
  }
  const left = rng.int(minLeaf, region.w - minLeaf);
  return [
    ...splitRegion(rng, { x: region.x, y: region.y, w: left, h: region.h }, depthLeft - 1, minLeaf),
    ...splitRegion(rng, { x: region.x + left, y: region.y, w: region.w - left, h: region.h }, depthLeft - 1, minLeaf),
  ];
}

/** A room somewhere inside a leaf, kept `margin` tiles away from the leaf edge. */
function placeRoomIn(rng: Rng, leaf: Rect, margin: number, minRoom: number): Rect {
  const innerW = leaf.w - 2 * margin;
  const innerH = leaf.h - 2 * margin;
  const w = rng.int(minRoom, innerW);
  const h = rng.int(minRoom, innerH);
  return {
    x: rng.int(leaf.x + margin, leaf.x + margin + innerW - w),
    y: rng.int(leaf.y + margin, leaf.y + margin + innerH - h),
    w,
    h,
  };
}
