// 磁盘空间矩形树图（v0.2 渲染规范）：自研 squarified 布局 + Canvas 2D 底图 + 悬停/选中叠加层。
// 扁平填充、块间 1px 背景缝隙、2px 圆角；目录底色为其主用途色的极淡版本，标题栏文字直接叠加。
// 配色模式：用途 / 扩展名 / 年龄。选型说明见 README（SciChart 无原生层级 Treemap、WebGL 文字无中文字形）。
import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { api, type TreemapNode } from "../api";
import { ChartTooltip, type TooltipData } from "../components/ChartTooltip";
import { useNodeMenu } from "../components/NodeMenu";
import { selectNode, setTreemapRoot } from "../state/actions";
import { useStore, type ColorMode } from "../state/store";
import {
  ageColor, AGES, catColor, catDef, extColor, extLabel, FONT_UI, formatBytes, formatCount, formatPercent, luminance, PALETTES, shade,
  type Palette,
} from "../theme/tokens";
import { DEBUG_NO_TREEMAP } from "../debugFlags";
import { HEADER, hitTest, layoutTreemap, type LRect } from "./squarify";
import { iconImage, nodeIconUrl } from "../icons/fileIcons";

const ellipsis = new Map<string, string>();
function fit(ctx: CanvasRenderingContext2D, text: string, maxW: number): string {
  if (maxW <= 8) return "";
  const key = ctx.font + "|" + text + "|" + Math.floor(maxW / 4);
  const hit = ellipsis.get(key);
  if (hit !== undefined) return hit;
  let out = text;
  if (ctx.measureText(text).width > maxW) {
    let lo = 0, hi = text.length;
    while (lo < hi) {
      const mid = (lo + hi + 1) >> 1;
      if (ctx.measureText(text.slice(0, mid) + "…").width <= maxW) lo = mid;
      else hi = mid - 1;
    }
    out = lo > 0 ? text.slice(0, lo) + "…" : "";
  }
  if (ellipsis.size > 20000) ellipsis.clear();
  ellipsis.set(key, out);
  return out;
}

export function fillOf(n: TreemapNode, kind: LRect["kind"], cm: ColorMode, p: Palette): string {
  if (kind === "other") return p.other;
  if (cm === "category") return catColor(n.cat, p.mode);
  if (cm === "age") return ageColor(n.age, p.mode);
  return kind === "leaf" ? extColor(n.ext || "", p.mode) : p.dirLeaf;
}

function rr(ctx: CanvasRenderingContext2D, x: number, y: number, w: number, h: number, r: number) {
  ctx.beginPath();
  if (r <= 0 || w < 2 * r + 1 || h < 2 * r + 1) ctx.rect(x, y, w, h);
  else ctx.roundRect(x, y, w, h, r);
}

// 大块文件 / 未展开目录：在名称下方居中画类型图标，一眼看出是视频、压缩包还是文件夹
// 放不下居中图标的中等块：右下角画一个小图标
const ICON_MIN = 22, ICON_MAX = 96, TEXT_H = 34, CORNER = 18;
function drawIcon(ctx: CanvasRenderingContext2D, r: LRect, onLoad: () => void) {
  const room = Math.min(r.w - 12, r.h - TEXT_H - 8);
  const s = Math.min(ICON_MAX, Math.floor(room * 0.6));
  const corner = s < ICON_MIN;
  if (corner && (r.w < 34 || r.h < TEXT_H + CORNER + 4)) return;
  const im = iconImage(nodeIconUrl(r.kind !== "leaf", r.node.ext, r.node.name), onLoad);
  if (!im) return;
  if (corner) ctx.drawImage(im, r.x + r.w - CORNER - 5, r.y + r.h - CORNER - 5, CORNER, CORNER);
  else ctx.drawImage(im, r.x + (r.w - s) / 2, r.y + TEXT_H + (r.h - TEXT_H - s) / 2, s, s);
}

function draw(cv: HTMLCanvasElement, rects: LRect[], p: Palette, cm: ColorMode, W: number, H: number, onIcon: () => void) {
  const dpr = devicePixelRatio || 1;
  cv.width = Math.round(W * dpr);
  cv.height = Math.round(H * dpr);
  const ctx = cv.getContext("2d")!;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.fillStyle = p.tmGap;
  ctx.fillRect(0, 0, W, H);
  ctx.textBaseline = "middle";
  const dark = p.mode === "dark";
  for (const r of rects) {
    const { x, y, w, h } = r;
    if (r.kind === "dir") {
      const base = cm === "ext" ? p.dirLeaf : fillOf(r.node, "leaf", cm, p);
      ctx.fillStyle = shade(base, dark ? -0.72 : 0.84);
      rr(ctx, x + 0.5, y + 0.5, w - 1, h - 1, 2);
      ctx.fill();
      if (r.header) {
        ctx.font = `600 11px ${FONT_UI}`;
        ctx.fillStyle = p.tmDirText;
        const size = formatBytes(r.node.alloc);
        const sw = w > 110 ? ctx.measureText(size).width + 8 : 0;
        const t = fit(ctx, r.node.name, w - 12 - sw);
        if (t) ctx.fillText(t, x + 6, y + HEADER / 2 + 0.5);
        if (sw) {
          ctx.font = `400 10.5px ${FONT_UI}`;
          ctx.fillStyle = p.tmDirSub;
          ctx.fillText(size, x + w - sw - 2, y + HEADER / 2 + 0.5);
        }
      }
      continue;
    }
    const c = fillOf(r.node, r.kind, cm, p);
    ctx.fillStyle = c;
    rr(ctx, x + 0.5, y + 0.5, Math.max(w - 1, 0.6), Math.max(h - 1, 0.6), w > 8 && h > 8 ? 2 : 0);
    ctx.fill();
    if (w > 44 && h > 20) {
      const darkText = luminance(c) > 0.62;
      ctx.fillStyle = darkText ? "rgba(17,20,28,.9)" : "rgba(255,255,255,.95)";
      ctx.font = `500 11px ${FONT_UI}`;
      const t = fit(ctx, r.node.name, w - 12);
      if (t) {
        const two = h > 36;
        ctx.fillText(t, x + 6, y + (two ? 12 : h / 2));
        if (two) {
          ctx.font = `400 10.5px ${FONT_UI}`;
          ctx.fillStyle = darkText ? "rgba(17,20,28,.6)" : "rgba(255,255,255,.74)";
          ctx.fillText(fit(ctx, formatBytes(r.node.alloc), w - 12), x + 6, y + 26);
        }
      }
    }
    if (r.kind === "leaf" || r.kind === "more") drawIcon(ctx, r, onIcon);
  }
}

function drawOverlay(cv: HTMLCanvasElement, rects: LRect[], p: Palette, W: number, H: number, hover: number, sel: number) {
  const dpr = devicePixelRatio || 1;
  if (cv.width !== Math.round(W * dpr) || cv.height !== Math.round(H * dpr)) {
    cv.width = Math.round(W * dpr);
    cv.height = Math.round(H * dpr);
  }
  const ctx = cv.getContext("2d")!;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, W, H);
  const dark = p.mode === "dark";
  if (hover >= 0 && hover !== sel && rects[hover]) {
    const r = rects[hover];
    ctx.fillStyle = dark ? "rgba(255,255,255,.10)" : "rgba(255,255,255,.28)";
    rr(ctx, r.x + 0.5, r.y + 0.5, r.w - 1, r.h - 1, 2);
    ctx.fill();
  }
  if (sel >= 0 && rects[sel]) {
    const r = rects[sel];
    ctx.lineWidth = 3;
    ctx.strokeStyle = dark ? "rgba(0,0,0,.75)" : "rgba(255,255,255,.95)";
    rr(ctx, r.x + 1.5, r.y + 1.5, Math.max(r.w - 3, 0), Math.max(r.h - 3, 0), 2);
    ctx.stroke();
    ctx.lineWidth = 1.6;
    ctx.strokeStyle = dark ? "#FFFFFF" : "#151821";
    rr(ctx, r.x + 0.8, r.y + 0.8, Math.max(r.w - 1.6, 0), Math.max(r.h - 1.6, 0), 2);
    ctx.stroke();
  }
}

// touch：手机模式——没有悬停提示；单击落到当前视图的第一层（目录就进入、文件就看详情），交给 onPick
export default function TreemapChart({ root, touch, onPick }: { root: number; touch?: boolean; onPick?: (id: number, dir: boolean) => void }) {
  const mode = useStore((s) => s.mode);
  const cm = useStore((s) => s.colorMode);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const selected = useStore((s) => s.selected);
  const selectedPath = useStore((s) => s.selectedPath);
  const selectSource = useStore((s) => s.selectSource);
  const pal = PALETTES[mode];
  const openMenu = useNodeMenu();

  const boxRef = useRef<HTMLDivElement>(null);
  const baseRef = useRef<HTMLCanvasElement>(null);
  const overRef = useRef<HTMLCanvasElement>(null);
  const [size, setSize] = useState({ w: 0, h: 0 });
  const [data, setData] = useState<{ root: number; tree: TreemapNode } | null>(null);
  const [loading, setLoading] = useState(false);
  const [hover, setHover] = useState(-1);
  const [tip, setTip] = useState<TooltipData | null>(null);
  const [iconGen, setIconGen] = useState(0); // 图标图片加载完后重绘
  const onIcon = useCallback(() => setIconGen((g) => g + 1), []);

  useEffect(() => {
    const el = boxRef.current!;
    const ro = new ResizeObserver(() => {
      const r = el.getBoundingClientRect();
      setSize((s) => (Math.abs(s.w - r.width) < 1 && Math.abs(s.h - r.height) < 1 ? s : { w: Math.floor(r.width), h: Math.floor(r.height) }));
    });
    ro.observe(el);
    return () => ro.disconnect();
  }, []);

  // 节点预算随面积变化（量化，避免拖动分隔条时频繁请求）
  const budget = Math.min(9000, Math.max(600, Math.round((size.w * size.h) / 170 / 500) * 500));
  const hasSize = size.w > 0 && size.h > 0;
  useEffect(() => {
    if (!hasSize) return;
    const ac = new AbortController();
    setLoading(true);
    api.treemap(root, budget, ac.signal)
      .then((t) => setData({ root, tree: t }))
      .catch(() => {})
      .finally(() => !ac.signal.aborted && setLoading(false));
    return () => ac.abort();
  }, [root, budget, scanGen, clsGen, hasSize]);

  const rects = useMemo(() => (data && hasSize ? layoutTreemap(data.tree, size.w, size.h) : []), [data, size, hasSize]);
  const indexById = useMemo(() => {
    const m = new Map<number, number>();
    rects.forEach((r, i) => r.node.id >= 0 && m.set(r.node.id, i));
    return m;
  }, [rects]);

  useEffect(() => {
    if (DEBUG_NO_TREEMAP || !baseRef.current || !hasSize) return;
    draw(baseRef.current, rects, pal, cm, size.w, size.h, onIcon);
  }, [rects, pal, cm, size, hasSize, iconGen, onIcon]);

  const selIdx = selected !== undefined ? indexById.get(selected) ?? -1 : -1;
  useEffect(() => {
    if (overRef.current && hasSize) drawOverlay(overRef.current, rects, pal, size.w, size.h, hover, selIdx);
  }, [rects, pal, size, hover, selIdx, hasSize]);

  // 外部选中但当前视图里没有：切换到它的父目录
  useEffect(() => {
    if (!data || selected === undefined || !selectedPath || selectSource === "treemap") return;
    const chain = selectedPath.chain;
    if (chain[chain.length - 1]?.id !== selected) return;
    if (indexById.has(selected) || selected === data.root) return;
    const parent = chain.length >= 2 ? chain[chain.length - 2].id : chain[0].id;
    if (parent !== root) setTreemapRoot(parent);
  }, [selected, selectedPath, selectSource, data, indexById, root]);

  const rootAlloc = data?.tree.alloc ?? 0;
  const pathOf = useCallback((i: number) => {
    const names: string[] = [];
    for (let k = rects[i]?.parent ?? -1; k >= 0; k = rects[k].parent) names.unshift(rects[k].node.name);
    return names.join(" › ");
  }, [rects]);
  const at = (e: React.MouseEvent) => {
    const r = boxRef.current!.getBoundingClientRect();
    return hitTest(rects, e.clientX - r.left, e.clientY - r.top);
  };
  const parentDirId = (i: number) => {
    const p = rects[i].parent;
    return p >= 0 ? rects[p].node.id : data?.root;
  };

  const onMove = (e: React.MouseEvent) => {
    if (touch) return;
    const i = at(e);
    setHover(i);
    if (i < 0) return setTip(null);
    const r = rects[i], n = r.node;
    const isDir = r.kind === "dir" || r.kind === "more";
    const rows: TooltipData["rows"] = [
      { label: "实际占用", value: formatBytes(n.alloc), strong: true },
      ...(n.size !== undefined ? [{ label: "逻辑大小", value: formatBytes(n.size) }] : []),
      { label: "占当前视图", value: formatPercent(n.alloc, rootAlloc) },
    ];
    if (r.kind !== "other") rows.push({ label: "用途", value: catDef(n.cat).label });
    if (isDir) rows.push({ label: "文件数", value: formatCount(n.files) });
    if (r.kind === "leaf") rows.push({ label: "类型", value: extLabel(n.ext) });
    if (r.kind !== "other" && n.age !== undefined) rows.push({ label: "修改时间", value: AGES[n.age].label });
    if (r.kind === "other") rows.push({ label: "项数", value: formatCount(n.other) });
    setTip({
      x: e.clientX, y: e.clientY, title: n.name, subtitle: pathOf(i) || undefined,
      color: fillOf(n, r.kind === "dir" ? "leaf" : r.kind, cm, pal), rows,
      hint: isDir ? "单击查看依据 · 双击进入 · 右键更多" : r.kind === "leaf" ? "单击在检查器中查看 · 右键更多" : undefined,
    });
  };

  return (
    <div className="tm-wrap" ref={boxRef}>
      <canvas ref={baseRef} className={loading ? "tm-base loading" : "tm-base"} style={{ width: size.w, height: size.h }} />
      <canvas
        ref={overRef}
        className="tm-over"
        style={{ width: size.w, height: size.h }}
        onMouseMove={onMove}
        onMouseLeave={() => { setHover(-1); setTip(null); }}
        onClick={(e) => {
          let i = at(e);
          if (touch) {
            while (i >= 0 && rects[i].parent >= 0) i = rects[i].parent;
            if (i >= 0 && rects[i].node.id >= 0) onPick?.(rects[i].node.id, rects[i].kind === "dir" || rects[i].kind === "more");
            return;
          }
          if (i >= 0 && rects[i].node.id >= 0) selectNode(rects[i].node.id, "treemap");
        }}
        onDoubleClick={(e) => {
          if (touch) return;
          const i = at(e);
          if (i < 0) return;
          const r = rects[i];
          if ((r.kind === "dir" || r.kind === "more") && r.node.id >= 0) setTreemapRoot(r.node.id);
          else {
            const p = parentDirId(i);
            if (p !== undefined && p !== root) setTreemapRoot(p);
          }
          setTip(null);
        }}
        onContextMenu={(e) => {
          if (touch) return e.preventDefault();
          const i = at(e);
          if (i < 0 || rects[i].node.id < 0) return e.preventDefault();
          const r = rects[i];
          selectNode(r.node.id, "treemap");
          openMenu(e, { id: r.node.id, dir: r.kind === "dir" || r.kind === "more", parent: parentDirId(i) });
        }}
      />
      <ChartTooltip data={tip} />
    </div>
  );
}
