import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { ALGORITHMS, MARKER_KINDS, THEMES, TILE_IDS, type TileId } from "@dungeon/core";
import { z } from "zod";
import { createHandlers } from "./handlers.js";

const tileSchema = z.enum(TILE_IDS as [TileId, ...TileId[]]);
const markerSchema = z.enum(MARKER_KINDS);
const pathSchema = z.string().min(1).describe("Path to a .level.json file, relative to the workspace folder");

type ToolResult = { content: { type: "text"; text: string }[]; isError?: boolean };

/** Runs a handler and turns its result, or its error, into MCP text content. */
async function run(fn: () => unknown): Promise<ToolResult> {
  try {
    const result = await fn();
    const text = typeof result === "string" ? result : JSON.stringify(result, null, 2);
    return { content: [{ type: "text", text }] };
  } catch (error) {
    const text = error instanceof Error ? error.message : String(error);
    return { isError: true, content: [{ type: "text", text }] };
  }
}

export function createServer(workspace: string): McpServer {
  const h = createHandlers(workspace);
  const server = new McpServer({ name: "dungeon", version: "0.1.0" });

  server.registerTool(
    "generate_level",
    {
      title: "Generate level",
      description:
        "Generate a Diablo-style level template from a seed. Returns a summary, validation issues and an ASCII map. Pass `path` to also save it as a .level.json file.",
      inputSchema: {
        width: z.number().int().min(16).max(256),
        height: z.number().int().min(16).max(256),
        seed: z.number().int().min(0),
        algorithm: z
          .enum(ALGORITHMS)
          .optional()
          .describe("rooms: rooms joined by corridors (default). bsp: binary-split rooms. cave: cellular-automaton caves."),
        theme: z.enum(THEMES as [string, ...string[]]).optional(),
        depth: z.number().int().min(1).max(30).optional(),
        name: z.string().optional(),
        path: pathSchema.optional(),
      },
    },
    (args) => run(() => h.generateLevel(args)),
  );

  server.registerTool(
    "load_level",
    {
      title: "Load level",
      description: "Read a saved level template. Returns its summary, validation issues and ASCII map.",
      inputSchema: { path: pathSchema },
    },
    (args) => run(() => h.loadLevel(args)),
  );

  server.registerTool(
    "validate_level",
    {
      title: "Validate level",
      description: "Check a saved level for structural problems (connectivity, stairs, markers, unknown names).",
      inputSchema: { path: pathSchema },
    },
    (args) => run(() => h.validateLevel(args)),
  );

  server.registerTool(
    "render_ascii",
    {
      title: "Render level as ASCII",
      description:
        "Show a saved level as text. Tiles: # wall, . floor, + door, < stairs up, > stairs down, ~ water, space void. Markers: m monster pack, c chest, s shrine, b barrel, B boss, @ player start.",
      inputSchema: { path: pathSchema },
    },
    (args) => run(() => h.renderAscii(args)),
  );

  server.registerTool(
    "save_level",
    {
      title: "Save level",
      description:
        "Save a level template you wrote yourself. `level` must follow the JSON schema (see describe_schema). Problems are returned as issues; the file is still written so you can keep iterating.",
      inputSchema: {
        path: pathSchema,
        level: z.record(z.string(), z.unknown()).describe("Full level object, schemaVersion 2"),
      },
    },
    (args) => run(() => h.saveLevel(args)),
  );

  server.registerTool(
    "edit_cells",
    {
      title: "Edit cells",
      description:
        "Change individual cells of a saved level. Each edit can set a `tile`, and/or set a `marker` (or null to clear it). Applied in order; if any edit fails nothing is written.",
      inputSchema: {
        path: pathSchema,
        edits: z
          .array(
            z.object({
              x: z.number().int().min(0),
              y: z.number().int().min(0),
              tile: tileSchema.optional(),
              marker: markerSchema.nullable().optional(),
            }),
          )
          .min(1),
      },
    },
    (args) => run(() => h.editCells(args)),
  );

  server.registerTool(
    "list_themes",
    {
      title: "List themes, prefabs and spawn rules",
      description: "List the themes, built-in prefabs, spawn rules, tile names and marker names.",
      inputSchema: {},
    },
    () => run(() => h.listThemes()),
  );

  server.registerTool(
    "describe_schema",
    {
      title: "Describe level JSON schema",
      description: "Return the JSON Schema for level templates. Read this before writing a level by hand.",
      inputSchema: {},
    },
    () => run(() => h.describeSchema()),
  );

  return server;
}
