// Squarified Treemap 布局（Bruls et al.），带目录标题栏的嵌套布局。
import type { TreemapNode } from "../api";

export type Kind = "dir" | "leaf" | "more" | "other";

export interface LRect {
  x: number;
  y: number;
  w: number;
  h: number;
  node: TreemapNode;
  kind: Kind;
  depth: number;
  parent: number;     // 父矩形下标，-1 为根
  header: boolean;    // 目录是否画了标题栏
}

export const HEADER = 18;
const PAD = 1;
const MIN_NEST = 14;

function worst(row: number[], side: number, scale: number) {
  let s = 0, mx = 0, mn = Infinity;
  for (const v of row) {
    const a = v * scale;
    s += a;
    if (a > mx) mx = a;
    if (a < mn) mn = a;
  }
  const s2 = s * s, w2 = side * side;
  return Math.max((w2 * mx) / s2, s2 / (w2 * mn));
}

// 把 values（降序）铺进矩形，返回每项的矩形
function squarify(values: number[], x: number, y: number, w: number, h: number): [number, number, number, number][] {
  const out: [number, number, number, number][] = [];
  const total = values.reduce((a, b) => a + b, 0);
  if (total <= 0 || w <= 0 || h <= 0) return values.map(() => [x, y, 0, 0]);
  const scale = (w * h) / total;
  let i = 0;
  while (i < values.length) {
    const side = Math.min(w, h);
    const row: number[] = [values[i]];
    let j = i + 1;
    while (j < values.length) {
      const cur = worst(row, side, scale);
      row.push(values[j]);
      if (worst(row, side, scale) > cur) {
        row.pop();
        break;
      }
      j++;
    }
    const rowArea = row.reduce((a, b) => a + b, 0) * scale;
    if (w >= h) {
      // 竖条：靠左
      const rw = Math.min(w, rowArea / h);
      let cy = y;
      for (const v of row) {
        const rh = (v * scale) / rw;
        out.push([x, cy, rw, rh]);
        cy += rh;
      }
      x += rw;
      w -= rw;
    } else {
      const rh = Math.min(h, rowArea / w);
      let cx = x;
      for (const v of row) {
        const rw = (v * scale) / rh;
        out.push([cx, y, rw, rh]);
        cx += rw;
      }
      y += rh;
      h -= rh;
    }
    i = j;
  }
  return out;
}

export function layoutTreemap(root: TreemapNode, W: number, H: number): LRect[] {
  const rects: LRect[] = [];
  const visit = (node: TreemapNode, x: number, y: number, w: number, h: number, depth: number, parent: number) => {
    const kids = node.kids?.filter((k) => k.alloc > 0) ?? [];
    let kind: Kind = node.other ? "other" : kids.length ? "dir" : node.dir && (node.more || node.files) ? "more" : node.dir ? "more" : "leaf";
    if (kind === "dir" && depth > 0 && (w < MIN_NEST || h < MIN_NEST)) kind = "more";
    const header = kind === "dir" && depth > 0 && h >= HEADER + 12 && w >= 36;
    const idx = rects.length;
    if (depth > 0) rects.push({ x, y, w, h, node, kind, depth, parent, header });
    if (kind !== "dir") return;
    let ix = x, iy = y, iw = w, ih = h;
    if (depth > 0) {
      ix += PAD;
      iw -= PAD * 2;
      iy += header ? HEADER : PAD;
      ih -= (header ? HEADER : PAD) + PAD;
    }
    if (iw < 2 || ih < 2) return;
    const boxes = squarify(kids.map((k) => k.alloc), ix, iy, iw, ih);
    kids.forEach((k, i) => {
      const [bx, by, bw, bh] = boxes[i];
      if (bw < 0.75 || bh < 0.75) return;
      visit(k, bx, by, bw, bh, depth + 1, depth > 0 ? idx : -1);
    });
  };
  visit(root, 0, 0, W, H, 0, -1);
  return rects;
}

// 命中测试：返回最深的命中矩形下标
export function hitTest(rects: LRect[], px: number, py: number): number {
  for (let i = rects.length - 1; i >= 0; i--) {
    const r = rects[i];
    if (px >= r.x && py >= r.y && px < r.x + r.w && py < r.y + r.h) return i;
  }
  return -1;
}
