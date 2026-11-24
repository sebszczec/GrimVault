/**
 * Opening and saving level files. Three backends:
 * - Tauri desktop app: native dialogs (plugin-dialog) and file access (plugin-fs).
 * - Chromium browsers: the File System Access API, which can write back to a chosen file.
 * - Other browsers: a file input to open and a download to save. These cannot write back,
 *   so they never return a LevelFile and Save stays disabled.
 */

/** A file the editor can write the current level back to. */
export interface LevelFile {
  name: string;
  write(text: string): Promise<void>;
}

const FILTER_NAME = "Level template";
const EXTENSIONS = ["json"];

/** True when "Save" can write back to an opened file (desktop app or Chromium). */
export function canWriteBack(): boolean {
  return isTauri() || hasFilePickers();
}

/** Asks for a level file. Returns null when the user cancels. */
export async function openLevelFile(): Promise<{ file: LevelFile | null; text: string } | null> {
  if (isTauri()) {
    const { open } = await import("@tauri-apps/plugin-dialog");
    const { readTextFile } = await import("@tauri-apps/plugin-fs");
    const path = await open({ multiple: false, directory: false, filters: [{ name: FILTER_NAME, extensions: EXTENSIONS }] });
    if (typeof path !== "string") return null;
    return { file: tauriFile(path), text: await readTextFile(path) };
  }

  if (hasFilePickers()) {
    let handles: FileHandle[];
    try {
      handles = await picker().showOpenFilePicker({ types: PICKER_TYPES, multiple: false });
    } catch (error) {
      if (isAbort(error)) return null;
      throw error;
    }
    const handle = handles[0];
    return { file: handleFile(handle), text: await (await handle.getFile()).text() };
  }

  const picked = await pickWithInput();
  return picked ? { file: null, text: await picked.text() } : null;
}

/**
 * Asks where to save and writes the level there. Returns the new file, or null when the
 * user cancels or the browser can only download (the file then cannot be written back).
 */
export async function saveLevelFileAs(suggestedName: string, text: string): Promise<LevelFile | null> {
  if (isTauri()) {
    const { save } = await import("@tauri-apps/plugin-dialog");
    const path = await save({ defaultPath: suggestedName, filters: [{ name: FILTER_NAME, extensions: EXTENSIONS }] });
    if (!path) return null;
    const file = tauriFile(path);
    await file.write(text);
    return file;
  }

  if (hasFilePickers()) {
    let handle: FileHandle;
    try {
      handle = await picker().showSaveFilePicker({ suggestedName, types: PICKER_TYPES });
    } catch (error) {
      if (isAbort(error)) return null;
      throw error;
    }
    const file = handleFile(handle);
    await file.write(text);
    return file;
  }

  download(suggestedName, text);
  return null;
}

function isTauri(): boolean {
  return typeof window !== "undefined" && "__TAURI_INTERNALS__" in window;
}

function tauriFile(path: string): LevelFile {
  return {
    name: path.split(/[\\/]/).pop() ?? path,
    async write(text) {
      const { writeTextFile } = await import("@tauri-apps/plugin-fs");
      await writeTextFile(path, text);
    },
  };
}

// The File System Access API is not in TypeScript's DOM lib yet; only what is used here.
interface FileHandle {
  name: string;
  getFile(): Promise<File>;
  createWritable(): Promise<{ write(data: string): Promise<void>; close(): Promise<void> }>;
}
interface PickerType {
  description: string;
  accept: Record<string, string[]>;
}
interface FilePickers {
  showOpenFilePicker(options: { types: PickerType[]; multiple: boolean }): Promise<FileHandle[]>;
  showSaveFilePicker(options: { suggestedName: string; types: PickerType[] }): Promise<FileHandle>;
}

const PICKER_TYPES: PickerType[] = [{ description: FILTER_NAME, accept: { "application/json": [".json"] } }];

function hasFilePickers(): boolean {
  return typeof window !== "undefined" && "showOpenFilePicker" in window && "showSaveFilePicker" in window;
}

function picker(): FilePickers {
  return window as unknown as FilePickers;
}

function handleFile(handle: FileHandle): LevelFile {
  return {
    name: handle.name,
    async write(text) {
      const writable = await handle.createWritable();
      await writable.write(text);
      await writable.close();
    },
  };
}

/** The pickers reject with AbortError when the user closes the dialog. */
function isAbort(error: unknown): boolean {
  return error instanceof DOMException && error.name === "AbortError";
}

function pickWithInput(): Promise<File | null> {
  return new Promise((resolve) => {
    const input = document.createElement("input");
    input.type = "file";
    input.accept = ".json,.level.json,application/json";
    input.onchange = () => resolve(input.files?.[0] ?? null);
    input.oncancel = () => resolve(null);
    input.click();
  });
}

function download(name: string, text: string): void {
  const url = URL.createObjectURL(new Blob([text], { type: "application/json" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = name;
  a.click();
  // Revoke later; some browsers start the download asynchronously.
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
