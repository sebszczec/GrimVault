import { type Level, type Point, type Rect } from "@dungeon/core";
import { BACKGROUND_COLOR, MARKER_STYLE, TILE_COLORS, UNKNOWN_TILE_COLOR } from "./palette";

export interface View {
  /** Pixels per cell. */
  zoom: number;
  /** Screen offset of cell (0, 0), in CSS pixels. */
  panX: number;
  panY: number;
}

export interface Overlay {
  issueCells: Point[];
  hovered: Point | null;
  rooms: boolean;
}

/** Draws the level in CSS pixels; the caller has already scaled the context for devicePixelRatio. */
export function drawLevel(
  ctx: CanvasRenderingContext2D,
  level: Level,
  view: View,
  overlay: Overlay,
  viewport: { width: number; height: number },
): void {
  const { zoom, panX, panY } = view;
  ctx.fillStyle = BACKGROUND_COLOR;
  ctx.fillRect(0, 0, viewport.width, viewport.height);

  // Only walk the cells that are on screen.
  const x0 = Math.max(0, Math.floor(-panX / zoom));
  const y0 = Math.max(0, Math.floor(-panY / zoom));
  const x1 = Math.min(level.width, Math.ceil((viewport.width - panX) / zoom));
  const y1 = Math.min(level.height, Math.ceil((viewport.height - panY) / zoom));
  const inset = zoom >= 6 ? 1 : 0;

  for (let y = y0; y < y1; y++) {
    for (let x = x0; x < x1; x++) {
      ctx.fillStyle = TILE_COLORS[level.tiles[y * level.width + x]] ?? UNKNOWN_TILE_COLOR;
      ctx.fillRect(panX + x * zoom, panY + y * zoom, zoom - inset, zoom - inset);
    }
  }

  if (overlay.rooms) {
    ctx.strokeStyle = "rgba(250, 204, 21, 0.7)";
    ctx.lineWidth = 1;
    for (const room of level.rooms) strokeCells(ctx, room, view);
  }

  for (const marker of level.markers) {
    if (marker.x < x0 || marker.y < y0 || marker.x >= x1 || marker.y >= y1) continue;
    const style = MARKER_STYLE[marker.kind];
    const cx = panX + (marker.x + 0.5) * zoom;
    const cy = panY + (marker.y + 0.5) * zoom;
    ctx.fillStyle = style.color;
    ctx.beginPath();
    ctx.arc(cx, cy, zoom * 0.35, 0, Math.PI * 2);
    ctx.fill();
    if (zoom >= 10) {
      ctx.fillStyle = "#09090b";
      ctx.font = `bold ${Math.floor(zoom * 0.5)}px system-ui, sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(style.label, cx, cy);
    }
  }

  ctx.strokeStyle = "#ef4444";
  ctx.lineWidth = 2;
  for (const cell of overlay.issueCells) strokeCell(ctx, cell, view);

  if (overlay.hovered) {
    ctx.strokeStyle = "#f4f4f5";
    ctx.lineWidth = 1.5;
    strokeCell(ctx, overlay.hovered, view);
  }
}

function strokeCell(ctx: CanvasRenderingContext2D, cell: Point, view: View): void {
  ctx.strokeRect(view.panX + cell.x * view.zoom + 1, view.panY + cell.y * view.zoom + 1, view.zoom - 2, view.zoom - 2);
}

function strokeCells(ctx: CanvasRenderingContext2D, r: Rect, view: View): void {
  ctx.strokeRect(
    view.panX + r.x * view.zoom + 0.5,
    view.panY + r.y * view.zoom + 0.5,
    r.w * view.zoom - 1,
    r.h * view.zoom - 1,
  );
}
