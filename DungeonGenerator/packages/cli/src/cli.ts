#!/usr/bin/env node
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";
import { parseArgs } from "node:util";
import {
  ALGORITHMS,
  THEMES,
  generateLevel,
  parseLevel,
  renderAscii,
  serializeLevel,
  validateLevel,
} from "@dungeon/core";

const USAGE = `Usage:
  dungeon gen [--width <n>] [--height <n>] [--seed <n>] [--algorithm rooms|bsp|cave] [--theme <id>] [--depth <n>] [--out <file.level.json>]
      Generate a level (defaults: 80x56, seed 1, rooms, cathedral, depth 1).
      Prints ASCII, or writes the template JSON when --out is given.
  dungeon render <file.level.json>
      Print a saved template as ASCII.
  dungeon validate <file.level.json>
      Check a saved template. Exit code 1 when issues are found.
`;

function fail(message: string): never {
  console.error(message);
  process.exit(1);
}

function toInt(value: string | undefined, name: string, fallback?: number): number {
  if (value === undefined) {
    if (fallback !== undefined) return fallback;
    fail(`missing --${name}\n\n${USAGE}`);
  }
  const n = Number(value);
  if (!Number.isInteger(n)) fail(`--${name} must be an integer, got "${value}"`);
  return n;
}

/** Runs a step and turns a thrown error into a one-line message instead of a stack trace. */
function attempt<T>(fn: () => T): T {
  try {
    return fn();
  } catch (error) {
    fail(error instanceof Error ? error.message : String(error));
  }
}

function loadLevel(path: string | undefined) {
  if (!path) fail(`missing file argument\n\n${USAGE}`);
  return attempt(() => parseLevel(readFileSync(path, "utf8")));
}

const { positionals, values } = parseArgs({
  allowPositionals: true,
  options: {
    width: { type: "string" },
    height: { type: "string" },
    seed: { type: "string" },
    algorithm: { type: "string" },
    theme: { type: "string" },
    depth: { type: "string" },
    out: { type: "string" },
    help: { type: "boolean", short: "h" },
  },
});

const [command, file] = positionals;

if (values.help || !command) {
  console.log(USAGE);
  process.exit(0);
}

switch (command) {
  case "gen": {
    const algorithm = values.algorithm ?? "rooms";
    if (!(ALGORITHMS as readonly string[]).includes(algorithm)) {
      fail(`--algorithm must be one of ${ALGORITHMS.join(", ")}, got "${algorithm}"`);
    }
    if (values.theme !== undefined && !THEMES.includes(values.theme)) {
      fail(`--theme must be one of ${THEMES.join(", ")}, got "${values.theme}"`);
    }
    const params = {
      width: toInt(values.width, "width", 80),
      height: toInt(values.height, "height", 56),
      seed: toInt(values.seed, "seed", 1),
      theme: values.theme,
      depth: values.depth === undefined ? undefined : toInt(values.depth, "depth"),
    };
    const level = attempt(() => generateLevel(algorithm as (typeof ALGORITHMS)[number], params));
    if (values.out) {
      const out = values.out;
      attempt(() => {
        mkdirSync(dirname(out), { recursive: true });
        writeFileSync(out, serializeLevel(level));
      });
      console.log(`wrote ${values.out}`);
    } else {
      console.log(renderAscii(level));
    }
    break;
  }
  case "render": {
    console.log(renderAscii(loadLevel(file)));
    break;
  }
  case "validate": {
    const issues = validateLevel(loadLevel(file));
    if (issues.length === 0) {
      console.log("ok");
    } else {
      for (const issue of issues) console.log(`${issue.code}: ${issue.message}`);
      process.exit(1);
    }
    break;
  }
  default:
    fail(`unknown command "${command}"\n\n${USAGE}`);
}
