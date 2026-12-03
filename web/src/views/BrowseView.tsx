// 空间浏览：目录树 | Treemap + 列表 | 检查器。1px 细线分隔，左栏宽度与列表高度可拖动。
import { lazy, Suspense, useEffect, useRef, useState } from "react";
import { api } from "../api";
import { BottomList } from "../components/BottomList";
import { Crumbs, useBackspaceUp } from "../components/Crumbs";
import { DirTree } from "../components/DirTree";
import { Inspector } from "../components/Inspector";
import { setColorMode, useStore, type ColorMode } from "../state/store";
import { useLegend } from "../treemap/legend";

const TreemapChart = lazy(() => import("../treemap/TreemapChart"));

const COLOR_MODES: { key: ColorMode; label: string }[] = [
  { key: "category", label: "用途" },
  { key: "ext", label: "类型" },
  { key: "dir", label: "目录" },
  { key: "age", label: "年龄" },
];

function Legend({ root }: { root: number }) {
  const items = useLegend(root);
  return (
    <div className="legend">
      {items.map((it) => (
        <span key={it.key} title={it.title}>
          <span className="dot" style={{ background: it.color }} />{it.label}{it.value && <span className="t3 num">{it.value}</span>}
        </span>
      ))}
    </div>
  );
}

function useDrag(onMove: (dx: number, dy: number) => void) {
  const [on, setOn] = useState(false);
  const start = (e: React.MouseEvent) => {
    e.preventDefault();
    setOn(true);
    let lx = e.clientX, ly = e.clientY;
    const move = (ev: MouseEvent) => { onMove(ev.clientX - lx, ev.clientY - ly); lx = ev.clientX; ly = ev.clientY; };
    const up = () => { setOn(false); removeEventListener("mousemove", move); removeEventListener("mouseup", up); };
    addEventListener("mousemove", move);
    addEventListener("mouseup", up);
  };
  return [on, start] as const;
}

export function BrowseView() {
  const result = useStore((s) => s.summary?.result);
  const scanning = useStore((s) => s.summary?.state === "scanning");
  const treemapRoot = useStore((s) => s.treemapRoot);
  const cm = useStore((s) => s.colorMode);
  const scanGen = useStore((s) => s.scanGen);
  const root = treemapRoot ?? result?.rootId;
  const [treeW, setTreeW] = useState(() => Number(localStorage.getItem("ds.treeW")) || 296);
  const [listH, setListH] = useState(() => Number(localStorage.getItem("ds.listH")) || 220);
  const [rootAlloc, setRootAlloc] = useState(0);
  const centerRef = useRef<HTMLDivElement>(null);
  useBackspaceUp(root);

  useEffect(() => {
    if (root === undefined) return;
    api.node(root).then((n) => setRootAlloc(n.alloc)).catch(() => {});
  }, [root, scanGen]);
  useEffect(() => localStorage.setItem("ds.treeW", String(treeW)), [treeW]);
  useEffect(() => localStorage.setItem("ds.listH", String(listH)), [listH]);

  const [colOn, colStart] = useDrag((dx) => setTreeW((w) => Math.min(560, Math.max(200, w + dx))));
  const [rowOn, rowStart] = useDrag((_, dy) => {
    const h = centerRef.current?.clientHeight ?? 600;
    setListH((v) => Math.min(h - 200, Math.max(90, v - dy)));
  });

  return (
    <main className="view browse" style={{ ["--tree-w" as string]: `${treeW}px` }}>
      <div style={{ position: "relative", minHeight: 0, display: "flex" }}>
        <DirTree />
        <div className={`col-resizer ${colOn ? "on" : ""}`} onMouseDown={colStart} title="拖动调整宽度" />
      </div>
      <section className="pane" ref={centerRef}>
        <div className="pane-head">
          {root !== undefined ? <Crumbs root={root} /> : <div className="crumbs"><span className="pane-title">磁盘空间分布</span></div>}
          <span className="t3" style={{ fontSize: 12 }}>着色</span>
          <div className="seg sm">
            {COLOR_MODES.map((c) => (
              <button key={c.key} className={cm === c.key ? "on" : ""} onClick={() => setColorMode(c.key)}>{c.label}</button>
            ))}
          </div>
        </div>
        {root !== undefined ? (
          <>
            <Suspense fallback={<div className="tm-wrap" />}>
              <TreemapChart root={root} />
            </Suspense>
            <Legend root={root} />
            <div className={`splitter ${rowOn ? "on" : ""}`} onMouseDown={rowStart} title="拖动调整高度" />
            <BottomList root={root} rootAlloc={rootAlloc} height={listH} />
          </>
        ) : (
          <div className="blank" style={{ flex: 1 }}>
            {scanning ? (
              <><span className="pulse" /><h3>正在扫描…</h3><span>完成后在这里显示空间分布</span></>
            ) : (
              <><h3>选择磁盘或目录，点击“扫描”</h3><span>NTFS 磁盘直接读取 MFT，几秒内完成；其他位置使用普通遍历。</span></>
            )}
          </div>
        )}
      </section>
      <Inspector />
    </main>
  );
}
