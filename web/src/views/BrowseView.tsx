// 空间浏览：目录树 | Treemap + 列表 | 检查器。1px 细线分隔，左栏宽度与列表高度可拖动。
import { lazy, Suspense, useEffect, useRef, useState } from "react";
import { api, type Analysis } from "../api";
import { BottomList } from "../components/BottomList";
import { Crumbs, useBackspaceUp } from "../components/Crumbs";
import { DirTree } from "../components/DirTree";
import { Inspector } from "../components/Inspector";
import { setColorMode, useStore, type ColorMode } from "../state/store";
import { AGES, catColor, CATS, EXT_GROUPS, formatBytes } from "../theme/tokens";

const TreemapChart = lazy(() => import("../treemap/TreemapChart"));

const COLOR_MODES: { key: ColorMode; label: string }[] = [
  { key: "category", label: "用途" },
  { key: "ext", label: "扩展名" },
  { key: "age", label: "年龄" },
];

function Legend({ root }: { root: number }) {
  const cm = useStore((s) => s.colorMode);
  const mode = useStore((s) => s.mode);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const [an, setAn] = useState<Analysis | null>(null);
  useEffect(() => {
    if (cm !== "category") return;
    const ac = new AbortController();
    api.analysis(root, ac.signal).then(setAn).catch(() => {});
    return () => ac.abort();
  }, [root, cm, scanGen, clsGen]);
  if (cm === "category")
    return (
      <div className="legend">
        {(an?.cats ?? []).filter((c) => c.alloc > 0).sort((a, b) => b.alloc - a.alloc).map((c) => {
          const def = CATS.find((x) => x.key === c.cat)!;
          return (
            <span key={c.cat} title={def.desc}>
              <span className="dot" style={{ background: catColor(c.cat, mode) }} />{def.label}<span className="t3 num">{formatBytes(c.alloc)}</span>
            </span>
          );
        })}
      </div>
    );
  if (cm === "age")
    return (
      <div className="legend">
        {AGES.map((a) => <span key={a.label}><span className="dot" style={{ background: a[mode] }} />{a.label}</span>)}
        <span className="t3">按最后修改时间</span>
      </div>
    );
  return (
    <div className="legend">
      {EXT_GROUPS.map((g) => <span key={g.key}><span className="dot" style={{ background: g[mode] }} />{g.label}</span>)}
      <span className="t3">同类扩展名明度微调区分</span>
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
