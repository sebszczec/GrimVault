import { SCHEMA_VERSION, type Level } from "./model.js";

/** Canonical JSON text for a level template (stable, diff-friendly formatting). */
export function serializeLevel(level: Level): string {
  return JSON.stringify(level, null, 2) + "\n";
}

/**
 * Parses and checks the shape of a level template. Throws on unknown schema
 * versions or structurally broken input; semantic checks live in validateLevel.
 */
export function parseLevel(text: string): Level {
  const data: unknown = JSON.parse(text);
  if (typeof data !== "object" || data === null) throw new Error("level: not an object");

  const level = data as Partial<Level>;
  if (level.schemaVersion !== SCHEMA_VERSION) {
    throw new Error(`level: unsupported schemaVersion ${String(level.schemaVersion)}`);
  }
  if (!Number.isInteger(level.width) || !Number.isInteger(level.height)) {
    throw new Error("level: width and height must be integers");
  }
  if (
    !Array.isArray(level.tiles) ||
    !Array.isArray(level.rooms) ||
    !Array.isArray(level.prefabs) ||
    !Array.isArray(level.markers)
  ) {
    throw new Error("level: tiles, rooms, prefabs and markers must be arrays");
  }
  return level as Level;
}
