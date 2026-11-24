import { create } from "zustand";
import { generateLevel, parseLevel, TILE, type Algorithm, type Level } from "@dungeon/core";
import type { LevelFile } from "./files";
import { applyTool, type Tool } from "./tools";

export interface GenParams {
  width: number;
  height: number;
  seed: number;
  algorithm: Algorithm;
  theme: string;
  depth: number;
}

const MAX_HISTORY = 100;

export interface EditorState {
  level: Level;
  /** Earlier and later snapshots for undo and redo. */
  past: Level[];
  future: Level[];
  /** True while a mouse drag is painting; the whole drag is one undo step. */
  strokeOpen: boolean;
  tool: Tool;
  params: GenParams;
  showRooms: boolean;
  status: string;
  /** Where Save writes. Set by Open and Save As, cleared by generating a new level. */
  file: LevelFile | null;
  /** True when the level has changed since it was opened or last saved. */
  dirty: boolean;

  setTool(tool: Tool): void;
  setParams(patch: Partial<GenParams>): void;
  setShowRooms(show: boolean): void;
  generate(): void;
  reroll(): void;
  randomSeed(): void;
  /** Parses and shows a level. `file` becomes the Save target (null: nowhere to save back to). */
  loadText(text: string, file?: LevelFile | null): void;
  setFile(file: LevelFile): void;
  markSaved(): void;
  paint(x: number, y: number, tool?: Tool): void;
  endStroke(): void;
  undo(): void;
  redo(): void;
}

const INITIAL_PARAMS: GenParams = { width: 80, height: 56, seed: 1, algorithm: "rooms", theme: "cathedral", depth: 1 };

function generateFrom(params: GenParams): Level {
  return generateLevel(params.algorithm, { ...params });
}

/** Keeps typed-in values inside the ranges the panel offers; huge sizes would freeze the page. */
function clampParams(params: GenParams): GenParams {
  const clamp = (n: number, min: number, max: number) => Math.min(max, Math.max(min, n));
  return {
    ...params,
    width: clamp(params.width, 16, 256),
    height: clamp(params.height, 16, 256),
    seed: Math.max(0, params.seed),
    depth: clamp(params.depth, 1, 30),
  };
}

export const useEditor = create<EditorState>()((set, get) => {
  /** Makes `level` current and records the previous level as one undo step. */
  const commit = (level: Level, status: string): void => {
    set((s) => ({
      level,
      past: [...s.past, s.level].slice(-MAX_HISTORY),
      future: [],
      strokeOpen: false,
      dirty: true,
      status,
    }));
  };

  return {
    level: generateFrom(INITIAL_PARAMS),
    past: [],
    future: [],
    strokeOpen: false,
    tool: { type: "tile", tile: TILE.Floor },
    params: INITIAL_PARAMS,
    showRooms: false,
    status: "Generated a level. Paint, generate, or open a template.",
    file: null,
    dirty: false,

    setTool: (tool) => set({ tool }),
    setParams: (patch) => set((s) => ({ params: { ...s.params, ...patch } })),
    setShowRooms: (showRooms) => set({ showRooms }),

    generate: () => {
      try {
        const params = clampParams(get().params);
        // A generated level is not the opened file; Save waits for Save As.
        set({ params, file: null });
        commit(
          generateFrom(params),
          `Generated ${params.algorithm} ${params.theme} depth ${params.depth}, seed ${params.seed}`,
        );
      } catch (error) {
        set({ status: error instanceof Error ? error.message : String(error) });
      }
    },

    reroll: () => {
      set((s) => ({ params: { ...s.params, seed: s.params.seed + 1 } }));
      get().generate();
    },

    randomSeed: () => {
      set((s) => ({ params: { ...s.params, seed: Math.floor(Math.random() * 1_000_000_000) } }));
      get().generate();
    },

    loadText: (text, file = null) => {
      try {
        const level = parseLevel(text);
        commit(level, `Loaded ${file?.name ?? level.name}`);
        set({ file, dirty: false });
      } catch (error) {
        set({ status: `Could not open file: ${error instanceof Error ? error.message : String(error)}` });
      }
    },

    paint: (x, y, tool) => {
      const { level, tool: current, strokeOpen } = get();
      const next = applyTool(level, tool ?? current, x, y);
      if (!next) return;
      set((s) => ({
        level: next,
        past: strokeOpen ? s.past : [...s.past, level].slice(-MAX_HISTORY),
        future: [],
        strokeOpen: true,
        dirty: true,
      }));
    },

    endStroke: () => set({ strokeOpen: false }),

    setFile: (file) => set({ file }),
    markSaved: () => set({ dirty: false }),

    undo: () => {
      const { past, future, level } = get();
      const previous = past[past.length - 1];
      if (!previous) return;
      set({
        level: previous,
        past: past.slice(0, -1),
        future: [level, ...future].slice(0, MAX_HISTORY),
        strokeOpen: false,
        dirty: true,
        status: "Undo",
      });
    },

    redo: () => {
      const { past, future, level } = get();
      const [next, ...rest] = future;
      if (!next) return;
      set({
        level: next,
        past: [...past, level].slice(-MAX_HISTORY),
        future: rest,
        strokeOpen: false,
        dirty: true,
        status: "Redo",
      });
    },
  };
});
