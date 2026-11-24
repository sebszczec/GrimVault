import { useEffect, useMemo, useRef, useState, type MouseEvent, type PointerEvent, type WheelEvent } from "react";
import { validateLevel, type Point } from "@dungeon/core";
import { useEditor } from "../store";
import { ERASE_TOOL, type Tool } from "../tools";
import { drawLevel, type View } from "../render";

const MIN_ZOOM = 2;
const MAX_ZOOM = 40;
const FIT_MARGIN = 40;

interface Drag {
  mode: "pan" | "paint";
  lastX: number;
  lastY: number;
  cell: Point;
  tool: Tool;
}

export function LevelCanvas() {
  const level = useEditor((s) => s.level);
  const tool = useEditor((s) => s.tool);
  const showRooms = useEditor((s) => s.showRooms);
  const paint = useEditor((s) => s.paint);
  const endStroke = useEditor((s) => s.endStroke);

  const containerRef = useRef<HTMLDivElement>(null);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const drag = useRef<Drag | null>(null);
  const spaceHeld = useRef(false);

  const [size, setSize] = useState({ width: 0, height: 0 });
  const [view, setView] = useState<View>({ zoom: 12, panX: 40, panY: 40 });
  const [hovered, setHovered] = useState<Point | null>(null);
  const [panning, setPanning] = useState(false);

  const issueCells = useMemo(
    () =>
      validateLevel(level).flatMap((issue) =>
        issue.x === undefined || issue.y === undefined ? [] : [{ x: issue.x, y: issue.y }],
      ),
    [level],
  );

  // Track the canvas container size.
  useEffect(() => {
    const el = containerRef.current;
    if (!el) return;
    const observer = new ResizeObserver(([entry]) => {
      setSize({ width: entry.contentRect.width, height: entry.contentRect.height });
    });
    observer.observe(el);
    return () => observer.disconnect();
  }, []);

  // Fit the whole level in view when its size or the viewport changes.
  useEffect(() => {
    if (size.width === 0 || size.height === 0) return;
    setView(fitView(level.width, level.height, size.width, size.height));
  }, [level.width, level.height, size.width, size.height]);

  // Space held = temporary pan.
  useEffect(() => {
    const down = (e: KeyboardEvent) => {
      if (e.code === "Space" && !isTyping(e.target)) {
        e.preventDefault();
        spaceHeld.current = true;
      }
    };
    const up = (e: KeyboardEvent) => {
      if (e.code === "Space") spaceHeld.current = false;
    };
    window.addEventListener("keydown", down);
    window.addEventListener("keyup", up);
    return () => {
      window.removeEventListener("keydown", down);
      window.removeEventListener("keyup", up);
    };
  }, []);

  // Arrow keys pan the view, camera style: Right shows what is to the right.
  useEffect(() => {
    const onArrow = (e: KeyboardEvent) => {
      if (isTyping(e.target)) return;
      const step = e.shiftKey ? 240 : 60;
      const moves: Record<string, [number, number]> = {
        ArrowLeft: [step, 0],
        ArrowRight: [-step, 0],
        ArrowUp: [0, step],
        ArrowDown: [0, -step],
      };
      const move = moves[e.key];
      if (!move) return;
      e.preventDefault();
      setView((v) => ({ ...v, panX: v.panX + move[0], panY: v.panY + move[1] }));
    };
    window.addEventListener("keydown", onArrow);
    return () => window.removeEventListener("keydown", onArrow);
  }, []);

  // Redraw whenever anything visible changes.
  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas || size.width === 0) return;
    const dpr = window.devicePixelRatio || 1;
    canvas.width = Math.floor(size.width * dpr);
    canvas.height = Math.floor(size.height * dpr);
    const ctx = canvas.getContext("2d");
    if (!ctx) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    drawLevel(ctx, level, view, { issueCells, hovered, rooms: showRooms }, size);
  }, [level, view, hovered, showRooms, issueCells, size]);

  const localPoint = (e: PointerEvent | WheelEvent) => {
    const rect = canvasRef.current!.getBoundingClientRect();
    return { px: e.clientX - rect.left, py: e.clientY - rect.top };
  };
  const cellAt = (px: number, py: number): Point => ({
    x: Math.floor((px - view.panX) / view.zoom),
    y: Math.floor((py - view.panY) / view.zoom),
  });

  const onPointerDown = (e: PointerEvent<HTMLCanvasElement>) => {
    const { px, py } = localPoint(e);
    e.currentTarget.setPointerCapture(e.pointerId);
    if (spaceHeld.current || tool.type === "pan") {
      drag.current = { mode: "pan", lastX: px, lastY: py, cell: cellAt(px, py), tool };
      setPanning(true);
      return;
    }
    if (e.button !== 0 && e.button !== 2) return;
    // Right mouse button erases, whatever tool is selected.
    const activeTool = e.button === 2 ? ERASE_TOOL : tool;
    const cell = cellAt(px, py);
    drag.current = { mode: "paint", lastX: px, lastY: py, cell, tool: activeTool };
    paint(cell.x, cell.y, activeTool);
  };

  const onPointerMove = (e: PointerEvent<HTMLCanvasElement>) => {
    const { px, py } = localPoint(e);
    const cell = cellAt(px, py);
    setHovered(inBounds(cell, level.width, level.height) ? cell : null);

    const current = drag.current;
    if (!current) return;
    if (current.mode === "pan") {
      setView((v) => ({ ...v, panX: v.panX + px - current.lastX, panY: v.panY + py - current.lastY }));
      current.lastX = px;
      current.lastY = py;
      return;
    }
    if (cell.x !== current.cell.x || cell.y !== current.cell.y) {
      current.cell = cell;
      paint(cell.x, cell.y, current.tool);
    }
  };

  const onPointerUp = () => {
    if (drag.current?.mode === "paint") endStroke();
    drag.current = null;
    setPanning(false);
  };

  // Middle-button pan uses window mouse events, not pointer events. Windows starts
  // middle-click auto-scroll, and the browser then sends pointercancel, which would
  // end a pointer-based drag straight away.
  const onMouseDown = (e: MouseEvent<HTMLCanvasElement>) => {
    if (e.button !== 1) return;
    e.preventDefault(); // stops the auto-scroll icon from appearing
    let lastX = e.clientX;
    let lastY = e.clientY;
    setPanning(true);

    const move = (ev: globalThis.MouseEvent) => {
      const dx = ev.clientX - lastX;
      const dy = ev.clientY - lastY;
      lastX = ev.clientX;
      lastY = ev.clientY;
      setView((v) => ({ ...v, panX: v.panX + dx, panY: v.panY + dy }));
    };
    const up = (ev: globalThis.MouseEvent) => {
      if (ev.button !== 1) return;
      window.removeEventListener("mousemove", move);
      window.removeEventListener("mouseup", up);
      setPanning(false);
    };
    window.addEventListener("mousemove", move);
    window.addEventListener("mouseup", up);
  };
  const onAuxClick = (e: MouseEvent<HTMLCanvasElement>) => {
    if (e.button === 1) e.preventDefault();
  };

  const onWheel = (e: WheelEvent<HTMLCanvasElement>) => {
    const { px, py } = localPoint(e);
    const factor = e.deltaY < 0 ? 1.15 : 1 / 1.15;
    setView((v) => {
      const zoom = clamp(v.zoom * factor, MIN_ZOOM, MAX_ZOOM);
      const ratio = zoom / v.zoom;
      return { zoom, panX: px - (px - v.panX) * ratio, panY: py - (py - v.panY) * ratio };
    });
  };

  const hoveredTile = hovered ? level.tiles[hovered.y * level.width + hovered.x] : null;
  const hoveredMarker = hovered
    ? level.markers.find((m) => m.x === hovered.x && m.y === hovered.y)?.kind
    : undefined;

  return (
    <div ref={containerRef} className="relative h-full w-full overflow-hidden bg-zinc-950">
      <canvas
        ref={canvasRef}
        className={`absolute inset-0 h-full w-full touch-none ${panning ? "cursor-grabbing" : "cursor-crosshair"}`}
        style={{ width: size.width, height: size.height }}
        onMouseDown={onMouseDown}
        onAuxClick={onAuxClick}
        onPointerDown={onPointerDown}
        onPointerMove={onPointerMove}
        onPointerUp={onPointerUp}
        onPointerCancel={onPointerUp}
        onPointerLeave={() => !drag.current && setHovered(null)}
        onWheel={onWheel}
        onContextMenu={(e) => e.preventDefault()}
      />
      <div className="pointer-events-none absolute bottom-3 left-3 rounded bg-zinc-900/80 px-2 py-1 font-mono text-xs text-zinc-300">
        {hovered
          ? `${hovered.x}, ${hovered.y}  ${hoveredTile ?? ""}${hoveredMarker ? `  + ${hoveredMarker}` : ""}`
          : `${level.width} x ${level.height}`}
        <span className="ml-3 text-zinc-500">{view.zoom.toFixed(0)} px/cell</span>
      </div>
      <button
        type="button"
        onClick={() => setView(fitView(level.width, level.height, size.width, size.height))}
        className="absolute right-3 top-3 rounded bg-zinc-800/90 px-2.5 py-1 text-xs text-zinc-200 hover:bg-zinc-700"
      >
        Fit
      </button>
    </div>
  );
}

function fitView(levelWidth: number, levelHeight: number, width: number, height: number): View {
  const zoom = clamp(
    Math.min((width - FIT_MARGIN) / levelWidth, (height - FIT_MARGIN) / levelHeight),
    MIN_ZOOM,
    MAX_ZOOM,
  );
  return {
    zoom,
    panX: (width - levelWidth * zoom) / 2,
    panY: (height - levelHeight * zoom) / 2,
  };
}

function inBounds(p: Point, width: number, height: number): boolean {
  return p.x >= 0 && p.y >= 0 && p.x < width && p.y < height;
}

function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value));
}

function isTyping(target: EventTarget | null): boolean {
  return target instanceof HTMLInputElement || target instanceof HTMLSelectElement || target instanceof HTMLTextAreaElement;
}
