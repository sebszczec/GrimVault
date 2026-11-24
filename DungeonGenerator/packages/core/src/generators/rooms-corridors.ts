import { createRng, type Rng } from "../rng.js";
import { createEmptyLevel, type Level, type Rect } from "../model.js";
import { COMMON_DEFAULTS, finishLevel, joinRooms, overlapsWithMargin, type CommonParams } from "./common.js";

export interface RoomsCorridorsParams extends CommonParams {
  /** How many random room placements to try. */
  roomAttempts?: number;
  minRoomSize?: number;
  maxRoomSize?: number;
}

const DEFAULTS = {
  roomAttempts: 60,
  minRoomSize: 4,
  maxRoomSize: 9,
} as const;

/**
 * Diablo-1 style layout: random non-overlapping rooms joined by corridors,
 * with hand-made prefabs wired in through their entrances, doors on room
 * edges, and walls around all open ground. Up stairs go in the first room,
 * down stairs in the room farthest from it by walking distance.
 */
export function generateRoomsCorridors(params: RoomsCorridorsParams): Level {
  const { width, height, seed } = params;
  const theme = params.theme ?? COMMON_DEFAULTS.theme;
  const depth = params.depth ?? COMMON_DEFAULTS.depth;
  const rng = createRng(seed);
  const level = createEmptyLevel(width, height, { name: params.name, theme, depth, seed });

  level.rooms = placeRooms(
    rng,
    width,
    height,
    params.roomAttempts ?? DEFAULTS.roomAttempts,
    params.minRoomSize ?? DEFAULTS.minRoomSize,
    params.maxRoomSize ?? DEFAULTS.maxRoomSize,
  );
  if (level.rooms.length === 0) {
    throw new Error(`rooms-corridors: could not place any room in ${width}x${height}`);
  }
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

function placeRooms(
  rng: Rng,
  width: number,
  height: number,
  attempts: number,
  minSize: number,
  maxSize: number,
): Rect[] {
  const rooms: Rect[] = [];
  for (let attempt = 0; attempt < attempts; attempt++) {
    const w = rng.int(minSize, maxSize);
    const h = rng.int(minSize, maxSize);
    const maxX = width - w - 2;
    const maxY = height - h - 2;
    if (maxX < 1 || maxY < 1) continue;

    const candidate: Rect = { x: rng.int(1, maxX), y: rng.int(1, maxY), w, h };
    // Keep a 2-tile margin so walls never merge two rooms.
    if (!rooms.some((r) => overlapsWithMargin(r, candidate, 2))) rooms.push(candidate);
  }
  return rooms;
}
