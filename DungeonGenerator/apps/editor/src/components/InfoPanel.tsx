import { useMemo } from "react";
import { validateLevel, TILE } from "@dungeon/core";
import { useEditor } from "../store";

export function InfoPanel() {
  const level = useEditor((s) => s.level);
  const issues = useMemo(() => validateLevel(level), [level]);

  const doors = level.tiles.filter((t) => t === TILE.Door).length;
  const markerCounts = new Map<string, number>();
  for (const m of level.markers) markerCounts.set(m.kind, (markerCounts.get(m.kind) ?? 0) + 1);

  return (
    <section className="space-y-4">
      <div>
        <h2 className="text-xs font-semibold uppercase tracking-wide text-zinc-500">Level</h2>
        <dl className="mt-2 grid grid-cols-2 gap-x-3 gap-y-1 text-sm">
          <dt className="text-zinc-500">Name</dt>
          <dd className="truncate text-zinc-200">{level.name}</dd>
          <dt className="text-zinc-500">Theme</dt>
          <dd className="text-zinc-200">{level.theme}</dd>
          <dt className="text-zinc-500">Depth</dt>
          <dd className="text-zinc-200">{level.depth}</dd>
          <dt className="text-zinc-500">Size</dt>
          <dd className="text-zinc-200">
            {level.width} x {level.height}
          </dd>
          <dt className="text-zinc-500">Rooms</dt>
          <dd className="text-zinc-200">{level.rooms.length}</dd>
          <dt className="text-zinc-500">Prefabs</dt>
          <dd className="text-zinc-200">{level.prefabs.map((p) => p.id).join(", ") || "none"}</dd>
          <dt className="text-zinc-500">Doors</dt>
          <dd className="text-zinc-200">{doors}</dd>
        </dl>
        <p className="mt-2 flex flex-wrap gap-x-3 gap-y-1 text-xs text-zinc-400">
          {[...markerCounts.entries()].map(([kind, count]) => (
            <span key={kind}>
              {kind}: {count}
            </span>
          ))}
        </p>
      </div>

      <div>
        <h2 className="text-xs font-semibold uppercase tracking-wide text-zinc-500">
          Validation {issues.length === 0 ? "" : `(${issues.length})`}
        </h2>
        {issues.length === 0 ? (
          <p className="mt-2 text-sm text-emerald-400">No problems found.</p>
        ) : (
          <ul className="mt-2 max-h-64 space-y-1.5 overflow-y-auto pr-1">
            {issues.map((issue, i) => (
              <li key={i} className="rounded bg-red-950/50 px-2 py-1.5 text-xs text-red-300">
                <span className="font-mono text-red-400">{issue.code}</span>
                <br />
                {issue.message}
              </li>
            ))}
          </ul>
        )}
      </div>
    </section>
  );
}
