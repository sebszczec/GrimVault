import type { Level } from "../model.js";
import { generateBsp, type BspParams } from "./bsp.js";
import { generateCave, type CaveParams } from "./cave.js";
import { generateRoomsCorridors, type RoomsCorridorsParams } from "./rooms-corridors.js";
import { placeTorches, type CommonParams } from "./common.js";

export { generateBsp, generateCave, generateRoomsCorridors, placeTorches };
export type { BspParams, CaveParams, CommonParams, RoomsCorridorsParams };

export const ALGORITHMS = ["rooms", "bsp", "cave"] as const;
export type Algorithm = (typeof ALGORITHMS)[number];

/** Runs a generator by name, with its default settings. */
export function generateLevel(algorithm: Algorithm, params: CommonParams): Level {
  switch (algorithm) {
    case "rooms":
      return generateRoomsCorridors(params);
    case "bsp":
      return generateBsp(params);
    case "cave":
      return generateCave(params);
    default:
      throw new Error(`unknown algorithm "${String(algorithm)}"; expected one of ${ALGORITHMS.join(", ")}`);
  }
}
