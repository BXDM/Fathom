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
  ageColor, AGES, catColor, catDef, extLabel, FONT_UI, formatBytes, formatCount, formatPercent, luminance, PALETTES, shade,
  type Palette,
} from "../theme/tokens";
import { DEBUG_NO_TREEMAP } from "../debugFlags";
import { HEADER, hitTest, layoutTreemap, type LRect } from "./squarify";
import { folderGlyphPath, glyphPath, kindOf, tagOf } from "../icons/fileTypes";
import { dirHue } from "./colors";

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

// ---------- 颜色 ----------

function computeFills(rects: LRect[], cm: ColorMode, p: Palette): string[] {
  const out: string[] = new Array(rects.length);
  const top = new Int32Array(rects.length);
  const topOrder = new Map<number, number>();
  for (let i = 0; i < rects.length; i++) {
    const r = rects[i];
    if (r.parent < 0) {
      top[i] = i;
      if (r.kind !== "other") topOrder.set(i, topOrder.size);
    } else top[i] = top[r.parent];
    let c: string;
    if (r.kind === "other") c = p.other;
    else if (cm === "dir") {
      const t = topOrder.get(top[i]);
      c = t === undefined ? p.other : shade(dirHue(t), (r.depth - 1) * (p.mode === "dark" ? -0.1 : 0.12));
    } else if (cm === "category") c = catColor(r.node.cat, p.mode);
    else if (cm === "age") c = ageColor(r.node.age, p.mode);
    else c = r.kind === "leaf" ? kindOf(r.node.ext)[p.mode] : p.dirLeaf;
    out[i] = c;
  }
  return out;
}

// ---------- 绘制 ----------

// 按面积分级：大块 = 图形 + 名称 + 容量；中块 = 名称 + 容量；小块 = 名称或后缀；更小 = 纯色块
const BIG = { w: 120, h: 100 }, MID = { w: 80, h: 50 }, SMALL = { w: 40, h: 20 };

// 大块里的文件图标（与列表图标同一形状）：浅色纸张 + 折角 + 深色标签里的白色类型图形，尺寸按 32×40 设计
const PAPER = new Path2D("M5 1.5h15.5L29 10v26.5a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-33a2 2 0 0 1 2-2z");
const FOLD = new Path2D("M20.5 1.5V8a2 2 0 0 0 2 2H29z");
function drawFileIcon(ctx: CanvasRenderingContext2D, x: number, y: number, h: number, c: string, ext: string | undefined) {
  const k = kindOf(ext), s = h / 40;
  ctx.save();
  ctx.translate(x, y);
  ctx.scale(s, s);
  ctx.fillStyle = shade(c, 0.86);
  ctx.fill(PAPER);
  ctx.fillStyle = shade(c, 0.55);
  ctx.fill(FOLD);
  ctx.fillStyle = shade(c, -0.12);
  rr(ctx, 6, 16.5, 20, 14, 3);
  ctx.fill();
  const g = glyphPath(k);
  if (g) {
    ctx.translate(16 - 6, 23.5 - 6);
    ctx.scale(0.5, 0.5);
    ctx.fillStyle = "#fff";
    ctx.fill(g, "evenodd");
  } else {
    ctx.fillStyle = "#fff";
    ctx.font = `700 6.5px ${FONT_UI}`;
    ctx.textAlign = "center";
    ctx.fillText(tagOf(ext), 16, 23.8);
  }
  ctx.restore();
}
function drawFolderIcon(ctx: CanvasRenderingContext2D, x: number, y: number, h: number, c: string) {
  const s = h / 24;
  ctx.save();
  ctx.translate(x, y);
  ctx.scale(s, s);
  ctx.fillStyle = shade(c, 0.8);
  ctx.fill(folderGlyphPath());
  ctx.restore();
}

function label(ctx: CanvasRenderingContext2D, r: LRect, c: string) {
  const { x, y, w, h } = r;
  if (w < SMALL.w || h < SMALL.h) return;
  const darkText = luminance(c) > 0.6;
  const ink = darkText ? "rgba(17,20,28,.88)" : "rgba(255,255,255,.96)";
  const sub = darkText ? "rgba(17,20,28,.58)" : "rgba(255,255,255,.74)";
  const isFile = r.kind === "leaf";
  // 小块：一行名称，放不下时显示后缀
  if (w < MID.w || h < MID.h) {
    ctx.font = `500 11px ${FONT_UI}`;
    ctx.fillStyle = ink;
    let t = fit(ctx, r.node.name, w - 10);
    if (isFile && t.length < 6) t = fit(ctx, tagOf(r.node.ext), w - 10);
    if (t) ctx.fillText(t, x + 6, y + Math.min(h / 2, 13));
    return;
  }
  const size = formatBytes(r.node.alloc);
  // 大块文件：图标居中，名称与容量居中放在下面
  if (isFile && w >= BIG.w && h >= BIG.h) {
    const ih = Math.round(Math.max(30, Math.min(72, (h - 52) * 0.55, (w - 24) * 0.75)));
    const iw = (ih * 32) / 40;
    const block = ih + 10 + 16 + 15;
    const top = y + Math.max(8, (h - block) / 2);
    const cx = x + w / 2;
    drawFileIcon(ctx, cx - iw / 2, top, ih, c, r.node.ext);
    ctx.textAlign = "center";
    ctx.font = `500 13px ${FONT_UI}`;
    ctx.fillStyle = ink;
    ctx.fillText(fit(ctx, r.node.name, w - 16), cx, top + ih + 18);
    ctx.font = `400 12px ${FONT_UI}`;
    ctx.fillStyle = sub;
    ctx.fillText(fit(ctx, size, w - 16), cx, top + ih + 34);
    ctx.textAlign = "start";
    return;
  }
  // 大块未展开目录：文件夹图标在左，名称、容量、文件数在右
  if (!isFile && w >= BIG.w && h >= BIG.h) {
    const ih = Math.round(Math.max(28, Math.min(48, h * 0.3, w * 0.25)));
    drawFolderIcon(ctx, x + 10, y + 10, ih, c);
    const tx = x + 16 + ih, tw = w - (tx - x) - 8;
    ctx.font = `500 13px ${FONT_UI}`;
    ctx.fillStyle = ink;
    ctx.fillText(fit(ctx, r.node.name, tw), tx, y + 10 + ih * 0.32);
    ctx.font = `400 12px ${FONT_UI}`;
    ctx.fillStyle = sub;
    ctx.fillText(fit(ctx, `${size} · ${formatCount(r.node.files)} 个文件`, tw), tx, y + 10 + ih * 0.32 + 17);
    return;
  }
  // 中块：名称 + 容量，左上
  ctx.font = `500 12px ${FONT_UI}`;
  ctx.fillStyle = ink;
  const t = fit(ctx, r.node.name, w - 14);
  if (t) ctx.fillText(t, x + 7, y + 14);
  ctx.font = `400 11px ${FONT_UI}`;
  ctx.fillStyle = sub;
  ctx.fillText(fit(ctx, size, w - 14), x + 7, y + 29);
}

function draw(cv: HTMLCanvasElement, rects: LRect[], fills: string[], p: Palette, W: number, H: number) {
  const dpr = devicePixelRatio || 1;
  cv.width = Math.round(W * dpr);
  cv.height = Math.round(H * dpr);
  const ctx = cv.getContext("2d")!;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.fillStyle = p.tmGap;
  ctx.fillRect(0, 0, W, H);
  ctx.textBaseline = "middle";
  const dark = p.mode === "dark";
  const dirLine = dark ? "rgba(255,255,255,.30)" : "rgba(16,20,30,.34)";
  for (let i = 0; i < rects.length; i++) {
    const r = rects[i], c = fills[i];
    const { x, y, w, h } = r;
    if (r.kind === "dir") {
      // 目录：极淡的底色 + 标题栏，边框在第二遍统一画
      ctx.fillStyle = shade(c, dark ? -0.72 : 0.84);
      ctx.fillRect(x, y, w, h);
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
    // 文件 / 未展开目录：圆角色块，块间留 1px 缝，缝里露出所在目录的底色（不是白线）
    ctx.fillStyle = c;
    if (w > 6 && h > 6) {
      rr(ctx, x + 1, y + 1, w - 2, h - 2, Math.min(4, (Math.min(w, h) - 2) / 4));
      ctx.fill();
    } else {
      ctx.fillRect(x, y, w, h);
    }
    label(ctx, r, c);
  }
  // 目录边界：第一层 2px，更深 1px，比文件间分隔线明显
  ctx.strokeStyle = dirLine;
  for (const r of rects) {
    if (r.kind !== "dir") continue;
    const lw = r.depth === 1 ? 2 : 1;
    ctx.lineWidth = lw;
    ctx.strokeRect(r.x + lw / 2, r.y + lw / 2, r.w - lw, r.h - lw);
  }
}

function rr(ctx: CanvasRenderingContext2D, x: number, y: number, w: number, h: number, r: number) {
  ctx.beginPath();
  if (r <= 0 || w < 2 * r + 1 || h < 2 * r + 1) ctx.rect(x, y, w, h);
  else ctx.roundRect(x, y, w, h, r);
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
  const fills = useMemo(() => computeFills(rects, cm, pal), [rects, cm, pal]);
  const indexById = useMemo(() => {
    const m = new Map<number, number>();
    rects.forEach((r, i) => r.node.id >= 0 && m.set(r.node.id, i));
    return m;
  }, [rects]);

  useEffect(() => {
    if (DEBUG_NO_TREEMAP || !baseRef.current || !hasSize) return;
    draw(baseRef.current, rects, fills, pal, size.w, size.h);
  }, [rects, fills, pal, size, hasSize]);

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
      color: fills[i], rows,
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
