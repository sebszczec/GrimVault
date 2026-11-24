import { useEffect } from "react";
import { serializeLevel } from "@dungeon/core";
import { useEditor } from "./store";
import { canWriteBack, openLevelFile, saveLevelFileAs } from "./files";
import { LevelCanvas } from "./components/LevelCanvas";
import { ToolPanel } from "./components/ToolPanel";
import { GeneratorPanel } from "./components/GeneratorPanel";
import { InfoPanel } from "./components/InfoPanel";

export function App() {
  const status = useEditor((s) => s.status);
  const canUndo = useEditor((s) => s.past.length > 0);
  const canRedo = useEditor((s) => s.future.length > 0);
  const undo = useEditor((s) => s.undo);
  const redo = useEditor((s) => s.redo);
  const file = useEditor((s) => s.file);
  const dirty = useEditor((s) => s.dirty);

  const report = (prefix: string, error: unknown) =>
    useEditor.setState({ status: `${prefix}: ${error instanceof Error ? error.message : String(error)}` });

  const open = async () => {
    try {
      const picked = await openLevelFile();
      if (picked) useEditor.getState().loadText(picked.text, picked.file);
    } catch (error) {
      report("Could not open file", error);
    }
  };

  const saveAs = async () => {
    const { level, file: current, setFile, markSaved } = useEditor.getState();
    try {
      const saved = await saveLevelFileAs(
        current?.name ?? `${level.theme}-d${level.depth}-${level.seed}.level.json`,
        serializeLevel(level),
      );
      if (!saved) return;
      setFile(saved);
      markSaved();
      useEditor.setState({ status: `Saved to ${saved.name}` });
    } catch (error) {
      report("Could not save", error);
    }
  };

  const save = async () => {
    const { level, file: current, markSaved } = useEditor.getState();
    if (!current) return;
    try {
      await current.write(serializeLevel(level));
      markSaved();
      useEditor.setState({ status: `Saved to ${current.name}` });
    } catch (error) {
      report("Could not save", error);
    }
  };

  // Ctrl+Z / Ctrl+Y (also Ctrl+Shift+Z), Ctrl+S / Ctrl+Shift+S, when not typing in a field.
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if (!(e.ctrlKey || e.metaKey)) return;
      const target = e.target;
      if (target instanceof HTMLInputElement || target instanceof HTMLSelectElement) return;
      const key = e.key.toLowerCase();
      if (key === "s") {
        e.preventDefault();
        if (e.shiftKey || !useEditor.getState().file) void saveAs();
        else void save();
      } else if (key === "z" && !e.shiftKey) {
        e.preventDefault();
        undo();
      } else if (key === "y" || (key === "z" && e.shiftKey)) {
        e.preventDefault();
        redo();
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, [undo, redo]);

  return (
    <div className="flex h-screen flex-col">
      <header className="flex items-center gap-2 border-b border-zinc-800 bg-zinc-950 px-4 py-2">
        <h1 className="mr-4 text-sm font-semibold tracking-tight text-zinc-100">Dungeon Template Editor</h1>
        <button type="button" onClick={() => void open()} className={headerButton}>
          Open
        </button>
        <button
          type="button"
          onClick={() => void save()}
          disabled={!file}
          className={headerButton}
          title={
            file
              ? `Save to ${file.name} (Ctrl+S)`
              : canWriteBack()
                ? "Use Save As or Open first"
                : "This browser cannot write back to a file; use Save As (downloads) or a Chromium browser"
          }
        >
          Save
        </button>
        <button type="button" onClick={() => void saveAs()} className={headerButton} title="Choose where to save (Ctrl+Shift+S)">
          Save As
        </button>
        <span className="ml-2 max-w-48 truncate text-xs text-zinc-400" title={file?.name}>
          {file ? `${file.name}${dirty ? " •" : ""}` : "unsaved level"}
        </span>
        <span className="mx-1 h-5 w-px bg-zinc-800" />
        <button type="button" onClick={undo} disabled={!canUndo} className={headerButton} title="Undo (Ctrl+Z)">
          Undo
        </button>
        <button type="button" onClick={redo} disabled={!canRedo} className={headerButton} title="Redo (Ctrl+Y)">
          Redo
        </button>
        <p className="ml-auto truncate text-xs text-zinc-500">{status}</p>
      </header>

      <div className="grid min-h-0 flex-1 grid-cols-[17rem_1fr_17rem]">
        <aside className="space-y-6 overflow-y-auto border-r border-zinc-800 bg-zinc-950 p-4">
          <GeneratorPanel />
          <ToolPanel />
        </aside>
        <main className="min-w-0">
          <LevelCanvas />
        </main>
        <aside className="overflow-y-auto border-l border-zinc-800 bg-zinc-950 p-4">
          <InfoPanel />
        </aside>
      </div>
    </div>
  );
}

const headerButton =
  "rounded bg-zinc-800 px-2.5 py-1 text-sm text-zinc-200 hover:bg-zinc-700 disabled:opacity-40 disabled:hover:bg-zinc-800";
