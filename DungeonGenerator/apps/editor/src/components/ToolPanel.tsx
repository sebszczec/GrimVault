import { useEditor } from "../store";
import { ERASE_TOOL, MARKER_TOOLS, PAN_TOOL, TILE_TOOLS, type Tool } from "../tools";
import { MARKER_STYLE, TILE_COLORS } from "../palette";

function sameTool(a: Tool, b: Tool): boolean {
  if (a.type !== b.type) return false;
  if (a.type === "tile" && b.type === "tile") return a.tile === b.tile;
  if (a.type === "marker" && b.type === "marker") return a.marker === b.marker;
  return true;
}

export function ToolPanel() {
  const tool = useEditor((s) => s.tool);
  const setTool = useEditor((s) => s.setTool);

  const button = (value: Tool, label: string, swatch?: string) => {
    const active = sameTool(tool, value);
    return (
      <button
        key={label}
        type="button"
        onClick={() => setTool(value)}
        aria-pressed={active}
        className={`flex items-center gap-2 rounded px-2.5 py-1.5 text-left text-sm transition ${
          active ? "bg-indigo-600 text-white" : "bg-zinc-800 text-zinc-300 hover:bg-zinc-700"
        }`}
      >
        {swatch && <span className="h-3 w-3 rounded-sm border border-zinc-600" style={{ background: swatch }} />}
        {label}
      </button>
    );
  };

  return (
    <section className="space-y-3">
      <h2 className="text-xs font-semibold uppercase tracking-wide text-zinc-500">Tiles</h2>
      <div className="grid grid-cols-2 gap-1.5">
        {TILE_TOOLS.map((t) => button({ type: "tile", tile: t.tile }, t.label, TILE_COLORS[t.tile]))}
      </div>

      <h2 className="text-xs font-semibold uppercase tracking-wide text-zinc-500">Markers</h2>
      <div className="grid grid-cols-2 gap-1.5">
        {MARKER_TOOLS.map((m) => button({ type: "marker", marker: m.marker }, m.label, MARKER_STYLE[m.marker].color))}
      </div>

      <h2 className="text-xs font-semibold uppercase tracking-wide text-zinc-500">Other</h2>
      <div className="grid grid-cols-2 gap-1.5">
        {button(ERASE_TOOL, "Erase")}
        {button(PAN_TOOL, "Pan")}
      </div>
      <p className="text-xs leading-relaxed text-zinc-500">
        Drag to paint. Right-drag erases. Scroll to zoom. Middle-drag, hold Space, or use the arrow keys to pan (Shift = faster).
      </p>
    </section>
  );
}
