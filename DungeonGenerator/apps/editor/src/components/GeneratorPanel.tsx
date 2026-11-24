import { ALGORITHMS, THEMES } from "@dungeon/core";
import { useEditor } from "../store";

export function GeneratorPanel() {
  const params = useEditor((s) => s.params);
  const setParams = useEditor((s) => s.setParams);
  const generate = useEditor((s) => s.generate);
  const reroll = useEditor((s) => s.reroll);
  const randomSeed = useEditor((s) => s.randomSeed);
  const showRooms = useEditor((s) => s.showRooms);
  const setShowRooms = useEditor((s) => s.setShowRooms);

  return (
    <section className="space-y-3">
      <h2 className="text-xs font-semibold uppercase tracking-wide text-zinc-500">Generator</h2>

      <div className="grid grid-cols-2 gap-2">
        <NumberField label="Width" value={params.width} min={16} max={256} onChange={(width) => setParams({ width })} />
        <NumberField label="Height" value={params.height} min={16} max={256} onChange={(height) => setParams({ height })} />
        <NumberField label="Seed" value={params.seed} min={0} onChange={(seed) => setParams({ seed })} />
        <NumberField label="Depth" value={params.depth} min={1} max={30} onChange={(depth) => setParams({ depth })} />
      </div>

      <label className="block text-xs text-zinc-400">
        Layout
        <select
          value={params.algorithm}
          onChange={(e) => setParams({ algorithm: e.target.value as (typeof ALGORITHMS)[number] })}
          className="mt-1 w-full rounded bg-zinc-800 px-2 py-1.5 text-sm text-zinc-100"
        >
          <option value="rooms">Rooms and corridors</option>
          <option value="bsp">Binary split rooms</option>
          <option value="cave">Caves</option>
        </select>
      </label>

      <label className="block text-xs text-zinc-400">
        Theme
        <select
          value={params.theme}
          onChange={(e) => setParams({ theme: e.target.value })}
          className="mt-1 w-full rounded bg-zinc-800 px-2 py-1.5 text-sm text-zinc-100"
        >
          {THEMES.map((t) => (
            <option key={t} value={t}>
              {t[0].toUpperCase() + t.slice(1)}
            </option>
          ))}
        </select>
      </label>

      <div className="grid grid-cols-3 gap-1.5">
        <button type="button" onClick={generate} className="rounded bg-indigo-600 px-2 py-1.5 text-sm font-medium text-white hover:bg-indigo-500">
          Generate
        </button>
        <button type="button" onClick={reroll} className="rounded bg-zinc-800 px-2 py-1.5 text-sm text-zinc-200 hover:bg-zinc-700">
          Next seed
        </button>
        <button type="button" onClick={randomSeed} className="rounded bg-zinc-800 px-2 py-1.5 text-sm text-zinc-200 hover:bg-zinc-700">
          Random
        </button>
      </div>

      <label className="flex items-center gap-2 text-sm text-zinc-300">
        <input type="checkbox" checked={showRooms} onChange={(e) => setShowRooms(e.target.checked)} />
        Show room outlines
      </label>
    </section>
  );
}

function NumberField(props: {
  label: string;
  value: number;
  min?: number;
  max?: number;
  onChange: (value: number) => void;
}) {
  return (
    <label className="block text-xs text-zinc-400">
      {props.label}
      <input
        type="number"
        value={props.value}
        min={props.min}
        max={props.max}
        onChange={(e) => {
          const n = Number(e.target.value);
          if (Number.isInteger(n)) props.onChange(n);
        }}
        className="mt-1 w-full rounded bg-zinc-800 px-2 py-1.5 text-sm text-zinc-100"
      />
    </label>
  );
}
