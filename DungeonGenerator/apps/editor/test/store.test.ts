import { describe, expect, it } from "vitest";
import { TILE, serializeLevel } from "@dungeon/core";
import type { LevelFile } from "../src/files";
import { useEditor } from "../src/store";

describe("editor store history", () => {
  it("groups one drag into a single undo step", () => {
    const store = useEditor.getState();
    store.setTool({ type: "tile", tile: TILE.Water });
    const before = useEditor.getState().level;
    const historyBefore = useEditor.getState().past.length;

    store.paint(2, 2);
    store.paint(3, 2);
    store.paint(4, 2);
    store.endStroke();

    expect(useEditor.getState().past.length).toBe(historyBefore + 1);
    useEditor.getState().undo();
    expect(useEditor.getState().level).toBe(before);
  });

  it("redo restores the undone stroke", () => {
    const store = useEditor.getState();
    store.setTool({ type: "tile", tile: TILE.Water });
    const before = useEditor.getState().level;
    store.paint(5, 5);
    store.endStroke();
    const painted = useEditor.getState().level;

    useEditor.getState().undo();
    useEditor.getState().redo();
    expect(useEditor.getState().level).toBe(painted);
    expect(painted).not.toBe(before);
  });

  it("generating discards redo history", () => {
    const store = useEditor.getState();
    store.setTool({ type: "tile", tile: TILE.Water });
    store.paint(6, 6);
    store.endStroke();
    store.undo();
    expect(useEditor.getState().future.length).toBeGreaterThan(0);

    store.generate();
    expect(useEditor.getState().future).toEqual([]);
  });

  it("reports a file that is not a level", () => {
    useEditor.getState().loadText("{}");
    expect(useEditor.getState().status).toMatch(/Could not open file/);
  });
});

describe("editor store file target", () => {
  const fakeFile = (name: string): LevelFile => ({ name, write: async () => {} });
  const levelText = () => serializeLevel(useEditor.getState().level);

  it("opening a file makes it the Save target, with no unsaved changes", () => {
    const file = fakeFile("crypt.level.json");
    useEditor.getState().loadText(levelText(), file);
    expect(useEditor.getState().file).toBe(file);
    expect(useEditor.getState().dirty).toBe(false);
  });

  it("opening without a writable file leaves no Save target", () => {
    useEditor.getState().setFile(fakeFile("old.level.json"));
    useEditor.getState().loadText(levelText());
    expect(useEditor.getState().file).toBeNull();
  });

  it("a file that fails to parse keeps the previous Save target", () => {
    const file = fakeFile("keep.level.json");
    useEditor.getState().loadText(levelText(), file);
    useEditor.getState().loadText("{}", fakeFile("broken.json"));
    expect(useEditor.getState().file).toBe(file);
  });

  it("painting marks the level dirty and markSaved clears it", () => {
    useEditor.getState().loadText(levelText(), fakeFile("a.level.json"));
    useEditor.getState().setTool({ type: "tile", tile: TILE.Water });
    useEditor.getState().paint(7, 7);
    useEditor.getState().endStroke();
    expect(useEditor.getState().dirty).toBe(true);
    useEditor.getState().markSaved();
    expect(useEditor.getState().dirty).toBe(false);
  });

  it("generating a new level clears the Save target", () => {
    useEditor.getState().loadText(levelText(), fakeFile("b.level.json"));
    useEditor.getState().generate();
    expect(useEditor.getState().file).toBeNull();
  });
});
