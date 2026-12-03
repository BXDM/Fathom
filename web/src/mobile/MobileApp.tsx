// 手机界面：底部四个页签（浏览 / 分析 / 文件 / 扫描），详情与操作放在底部弹层。
// 与桌面版共用 api、全局状态、主题令牌和 Treemap 渲染；图表改用 HTML 条形（手机上不加载 SciChart）。
// 进入目录写进浏览器历史：手机返回键 = 上一级；弹层打开时返回键先关弹层。
import {
  AppstoreOutlined, CloseOutlined, CopyOutlined, DownloadOutlined, EllipsisOutlined, FileSearchOutlined, FolderOpenOutlined, HddOutlined,
  HomeOutlined, LeftOutlined, MoonOutlined, PieChartOutlined, SearchOutlined, SunOutlined,
} from "@ant-design/icons";
import { lazy, Suspense, useEffect, useLayoutEffect, useRef, useState, type ReactNode } from "react";
import { api, type Analysis, type Explain, type NodeInfo, type PathInfo, type Volume } from "../api";
import { NodeIcon, flagTags } from "../components/cells";
import { Logo } from "../components/TopBar";
import { cancelScan, copyPath, exportCsv, startScan } from "../state/actions";
import { getState, setColorMode, setState, setThemePref, useStore, type AnalysisFilter, type ColorMode } from "../state/store";
import {
  AGES, catColor, catDef, EXT_GROUPS, extLabel, formatBytes, formatCompact, formatCount, formatDate, formatDuration, formatPercent,
  formatTime, KIND_LABEL, SIZE_LABELS,
} from "../theme/tokens";
import "./mobile.css";

const TreemapChart = lazy(() => import("../treemap/TreemapChart"));

type Tab = "browse" | "analysis" | "files" | "scan";
const TABS: { key: Tab; label: string; icon: ReactNode }[] = [
  { key: "browse", label: "浏览", icon: <AppstoreOutlined /> },
  { key: "analysis", label: "分析", icon: <PieChartOutlined /> },
  { key: "files", label: "文件", icon: <FileSearchOutlined /> },
  { key: "scan", label: "扫描", icon: <HddOutlined /> },
];
const COLOR_MODES: { key: ColorMode; label: string }[] = [
  { key: "category", label: "用途" },
  { key: "ext", label: "扩展名" },
  { key: "age", label: "年龄" },
];

// ---------- 导航（浏览器历史） ----------

function goDir(id: number, replace = false) {
  const st = { fathom: { root: id, g: getState().scanGen } };
  if (replace) history.replaceState(st, "");
  else history.pushState(st, "");
  setState({ treemapRoot: id });
}

// ---------- 小组件 ----------

function Row({ n, whole, sub, onOpen, onMore }: { n: NodeInfo; whole: number; sub?: string; onOpen: () => void; onMore: () => void }) {
  const mode = useStore((s) => s.mode);
  const pct = whole > 0 ? Math.min(100, (n.alloc / whole) * 100) : 0;
  const meta = sub ?? [
    formatPercent(n.alloc, whole),
    catDef(n.cat).label,
    n.dir ? `${formatCount(n.files)} 个文件` : extLabel(n.ext),
    formatDate(n.mtime),
  ].join(" · ");
  return (
    <div className="m-row" onClick={onOpen}>
      <NodeIcon dir={n.dir} ext={n.ext} name={n.name} />
      <div className="m-row-body">
        <div className="m-row-l1">
          <span className="m-name ell">{n.name}</span>
          <span className="m-size num">{formatBytes(n.alloc)}</span>
        </div>
        <div className="m-row-l2 ell">{meta}</div>
        <div className="m-bar"><i style={{ width: `${pct}%`, background: catColor(n.cat, mode) }} /></div>
      </div>
      <button className="m-more" aria-label="更多" onClick={(e) => { e.stopPropagation(); onMore(); }}><EllipsisOutlined /></button>
    </div>
  );
}

function Empty({ title, children }: { title: string; children?: ReactNode }) {
  return (
    <div className="m-empty">
      <h3>{title}</h3>
      {children}
    </div>
  );
}

function NoResult({ onScan }: { onScan: () => void }) {
  const scanning = useStore((s) => s.summary?.state === "scanning");
  return scanning ? (
    <Empty title="正在扫描…"><span>完成后在这里显示空间分布</span></Empty>
  ) : (
    <Empty title="还没有扫描结果">
      <button className="m-btn primary" onClick={onScan}>选择磁盘或目录</button>
    </Empty>
  );
}

function usePath(id: number | undefined) {
  const scanGen = useStore((s) => s.scanGen);
  const [path, setPath] = useState<PathInfo | null>(null);
  useEffect(() => {
    if (id === undefined) return;
    api.path(id).then(setPath).catch(() => {});
  }, [id, scanGen]);
  return path;
}

// ---------- 顶栏与扫描进度 ----------

function Header() {
  const pref = useStore((s) => s.themePref);
  const mode = useStore((s) => s.mode);
  const result = useStore((s) => s.summary?.result);
  const target = useStore((s) => s.summary?.target);
  const nested = location.pathname !== "/" && location.pathname !== "/index.html"; // 挂在反向代理子路径下（例如 MKit）
  const next = pref === "system" ? (mode === "dark" ? "light" : "dark") : pref === "light" ? "dark" : "system";
  return (
    <header className="m-top">
      {nested && <a className="m-icon" href="../" aria-label="返回主页"><HomeOutlined /></a>}
      <Logo size={22} />
      <div className="m-top-t">
        <b>Fathom</b>
        <span className="ell">{result?.rootPath || target || "磁盘空间分析"}</span>
      </div>
      <button className="m-icon" aria-label="切换主题" title={pref === "system" ? "跟随系统" : pref === "light" ? "浅色" : "深色"} onClick={() => setThemePref(next)}>
        {mode === "dark" ? <MoonOutlined /> : <SunOutlined />}
        {pref === "system" && <span className="m-auto">A</span>}
      </button>
    </header>
  );
}

function ScanProgress() {
  const p = useStore((s) => s.progress);
  const summary = useStore((s) => s.summary);
  const samples = useStore((s) => s.samples);
  const rate = samples.length ? samples[samples.length - 1].rate : 0;
  const build = p?.phase === "build";
  const pct = p && p.total > 0 ? Math.min(100, (p.items / p.total) * 100) : undefined;
  return (
    <div className="m-scan">
      <div className="m-scan-l">
        <b>{build ? "正在建立索引与分类" : "正在扫描"}</b>
        <span className="ell">
          {formatCount(p?.items ?? 0)} 项 · {formatBytes(p?.bytes ?? 0)}
          {!build && rate > 0 ? ` · ${formatCompact(rate)} 项/秒` : ""} · {formatDuration(p?.elapsedMs ?? summary?.elapsedMs)}
        </span>
        <div className={`m-prog ${pct === undefined ? "ind" : ""}`}><i style={pct !== undefined ? { width: `${pct}%` } : undefined} /></div>
      </div>
      <button className="m-btn" onClick={cancelScan}>取消</button>
    </div>
  );
}

// ---------- 浏览 ----------

function Crumbs({ root }: { root: number }) {
  const path = usePath(root);
  const ref = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => {
    if (ref.current) ref.current.scrollLeft = ref.current.scrollWidth;
  }, [path]);
  const chain = path?.chain ?? [];
  const up = chain.length > 1 ? chain[chain.length - 2] : undefined;
  return (
    <div className="m-crumbs">
      <button className="m-icon" disabled={!up} aria-label="上一级" onClick={() => up && goDir(up.id)}><LeftOutlined /></button>
      <div className="m-crumb-list" ref={ref}>
        {chain.map((c, i) => {
          const last = i === chain.length - 1;
          return (
            <span key={c.id} className="m-crumb-item">
              {i > 0 && <span className="m-crumb-sep">/</span>}
              <button className={last ? "cur" : ""} onClick={() => !last && goDir(c.id)}>{c.name}</button>
            </span>
          );
        })}
      </div>
    </div>
  );
}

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
  const items =
    cm === "category"
      ? (an?.cats ?? []).filter((c) => c.alloc > 0).sort((a, b) => b.alloc - a.alloc)
          .map((c) => ({ k: c.cat, color: catColor(c.cat, mode), label: catDef(c.cat).label, v: formatBytes(c.alloc) }))
      : cm === "age"
        ? AGES.map((a) => ({ k: a.label, color: a[mode], label: a.label, v: "" }))
        : EXT_GROUPS.map((g) => ({ k: g.key, color: g[mode], label: g.label, v: "" }));
  return (
    <div className="m-legend">
      {items.map((x) => (
        <span key={x.k}><i style={{ background: x.color }} />{x.label}{x.v && <em>{x.v}</em>}</span>
      ))}
    </div>
  );
}

function BrowseTab({ openSheet, onScan }: { openSheet: (id: number) => void; onScan: () => void }) {
  const result = useStore((s) => s.summary?.result);
  const treemapRoot = useStore((s) => s.treemapRoot);
  const cm = useStore((s) => s.colorMode);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const root = treemapRoot ?? result?.rootId;
  const [node, setNode] = useState<NodeInfo | null>(null);
  const [kids, setKids] = useState<{ total: number; items: NodeInfo[] } | null>(null);
  const listRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (root === undefined) return;
    const ac = new AbortController();
    api.node(root).then(setNode).catch(() => {});
    api.children(root, 0, 100, ac.signal).then(setKids).catch(() => {});
    listRef.current?.closest(".m-main")?.scrollTo({ top: 0 });
    return () => ac.abort();
  }, [root, scanGen, clsGen]);

  if (!result || root === undefined) return <NoResult onScan={onScan} />;
  const whole = node?.alloc ?? 0;
  const more = () => kids && api.children(root, kids.items.length, 200).then((r) => setKids({ total: r.total, items: [...kids.items, ...r.items] }));
  const open = (n: NodeInfo) => (n.dir ? goDir(n.id) : openSheet(n.id));

  return (
    <div className="m-browse">
      <div className="m-browse-map">
        <Crumbs root={root} />
        <div className="m-dirhead">
          <div>
            <div className="m-big num">{formatBytes(node?.alloc)}</div>
            <div className="t3">
              {formatCount(node?.files)} 个文件 · {formatCount(node?.dirs)} 个目录 · 占扫描范围 {formatPercent(node?.alloc ?? 0, result.alloc)}
            </div>
          </div>
          <button className="m-icon" aria-label="目录详情" onClick={() => openSheet(root)}><EllipsisOutlined /></button>
        </div>
        <div className="m-tm">
          <Suspense fallback={<div className="tm-wrap" />}>
            <TreemapChart root={root} touch onPick={(id, dir) => (dir ? goDir(id) : openSheet(id))} />
          </Suspense>
        </div>
        <div className="m-seg-row">
          <div className="m-seg">
            {COLOR_MODES.map((c) => (
              <button key={c.key} className={cm === c.key ? "on" : ""} onClick={() => setColorMode(c.key)}>{c.label}</button>
            ))}
          </div>
          <span className="t3">点方块进入目录</span>
        </div>
        <Legend root={root} />
      </div>
      <div className="m-list" ref={listRef}>
        <div className="m-list-head">此目录内容<span className="t3">{kids ? `${formatCount(kids.total)} 项` : ""}</span></div>
        {kids?.items.map((n) => <Row key={n.id} n={n} whole={whole} onOpen={() => open(n)} onMore={() => openSheet(n.id)} />)}
        {kids && kids.items.length < kids.total && <button className="m-loadmore" onClick={more}>再显示 {Math.min(200, kids.total - kids.items.length)} 项</button>}
        {kids && !kids.total && <Empty title="空目录" />}
      </div>
    </div>
  );
}

// ---------- 分析 ----------

interface BarItem { key: string; label: string; color: string; alloc: number; count: number; filter?: AnalysisFilter }

function Bars({ title, items, total, onPick }: { title: string; items: BarItem[]; total: number; onPick: (f: AnalysisFilter) => void }) {
  const max = Math.max(1, ...items.map((i) => i.alloc));
  return (
    <section className="m-card">
      <h4>{title}</h4>
      {items.map((it) => (
        <button key={it.key} className="m-barrow" disabled={!it.count} onClick={() => it.filter && onPick(it.filter)}>
          <span className="m-barrow-t"><i style={{ background: it.color }} />{it.label}</span>
          <span className="m-barrow-v num">{formatBytes(it.alloc)}<em>{formatPercent(it.alloc, total)} · {formatCount(it.count)} 个</em></span>
          <span className="m-barrow-bar"><i style={{ width: `${(it.alloc / max) * 100}%`, background: it.color }} /></span>
        </button>
      ))}
    </section>
  );
}

function AnalysisTab({ onFilter, onBrowse, onScan }: { onFilter: (f: AnalysisFilter) => void; onBrowse: () => void; onScan: () => void }) {
  const result = useStore((s) => s.summary?.result);
  const treemapRoot = useStore((s) => s.treemapRoot);
  const mode = useStore((s) => s.mode);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const root = treemapRoot ?? result?.rootId;
  const path = usePath(root);
  const [an, setAn] = useState<Analysis | null>(null);
  useEffect(() => {
    if (root === undefined) return;
    const ac = new AbortController();
    api.analysis(root, ac.signal).then(setAn).catch(() => {});
    return () => ac.abort();
  }, [root, scanGen, clsGen]);
  if (!result || root === undefined) return <NoResult onScan={onScan} />;
  const total = an?.alloc ?? 0;
  const ageAccent = mode === "dark" ? "#5D9FD0" : "#2D7F9C";
  return (
    <div className="m-pad">
      <div className="m-scope">
        <span className="t3">范围</span>
        <span className="ell mono">{path?.path ?? ""}</span>
      </div>
      <p className="t3 m-hint">范围是“浏览”里当前所在的目录。点任意一项，在“文件”里列出对应文件。</p>
      {an && (
        <>
          <Bars
            title="用途分类"
            total={total}
            onPick={onFilter}
            items={an.cats.filter((c) => c.alloc > 0 || c.count > 0).sort((a, b) => b.alloc - a.alloc).map((c) => ({
              key: c.cat, label: catDef(c.cat).label, color: catColor(c.cat, mode), alloc: c.alloc, count: c.count, filter: { kind: "cat", value: c.cat },
            }))}
          />
          <Bars
            title="文件年龄（最后修改）"
            total={total}
            onPick={onFilter}
            items={an.ages.map((b, i) => ({ key: String(i), label: AGES[i].label, color: AGES[i][mode], alloc: b.alloc, count: b.count, filter: { kind: "age", value: i } }))}
          />
          <Bars
            title="大小分布"
            total={total}
            onPick={onFilter}
            items={an.sizes.map((b, i) => ({ key: String(i), label: SIZE_LABELS[i], color: ageAccent, alloc: b.alloc, count: b.count, filter: { kind: "size", value: i } }))}
          />
          <section className="m-card">
            <h4>容量排行（目录）</h4>
            {an.topDirs.map((d) => (
              <button key={d.id} className="m-rank" onClick={() => { goDir(d.id); onBrowse(); }}>
                <span className="ell">{d.name}<em className="ell">{d.dirPath}</em></span>
                <span className="num">{formatBytes(d.alloc)}</span>
              </button>
            ))}
          </section>
        </>
      )}
    </div>
  );
}

// ---------- 文件 ----------

function filterLabel(f: AnalysisFilter) {
  if (f.kind === "cat") return `用途：${catDef(f.value).label}`;
  if (f.kind === "age") return `年龄：${AGES[f.value]?.label}`;
  return `大小：${SIZE_LABELS[f.value]}`;
}

function FilesTab({ openSheet, onBrowse, onScan }: { openSheet: (id: number) => void; onBrowse: () => void; onScan: () => void }) {
  const result = useStore((s) => s.summary?.result);
  const treemapRoot = useStore((s) => s.treemapRoot);
  const filter = useStore((s) => s.analysisFilter);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const root = treemapRoot ?? result?.rootId;
  const path = usePath(root);
  const [kind, setKind] = useState<"files" | "dirs">("files");
  const [q, setQ] = useState("");
  const [dq, setDq] = useState("");
  const [res, setRes] = useState<{ total: number; items: NodeInfo[] } | null>(null);
  useEffect(() => {
    const t = setTimeout(() => setDq(q.trim()), 300);
    return () => clearTimeout(t);
  }, [q]);
  const query = (offset: number) => ({
    root, sort: "alloc", order: "desc" as const, q: dq || undefined, kind,
    cat: filter?.kind === "cat" ? filter.value : undefined,
    age: filter?.kind === "age" ? filter.value : undefined,
    sizeBucket: filter?.kind === "size" ? filter.value : undefined,
    offset, limit: 100,
  });
  useEffect(() => {
    if (root === undefined) return;
    const ac = new AbortController();
    setRes(null);
    api.files(query(0), ac.signal).then(setRes).catch(() => {});
    return () => ac.abort();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [root, dq, kind, filter, scanGen, clsGen]);
  if (!result || root === undefined) return <NoResult onScan={onScan} />;
  const whole = res?.items[0]?.alloc ?? 0;
  // 所在目录写成相对当前范围的路径，长路径截断时留下有用的部分
  const rel = (d = "") => {
    const base = path?.path ?? "";
    if (!base || !d.startsWith(base)) return d;
    return d.slice(base.length).replace(/^[\\/]/, "") || "（当前目录）";
  };
  const more = () => res && api.files(query(res.items.length)).then((r) => setRes({ total: r.total, items: [...res.items, ...r.items] }));

  return (
    <div className="m-files">
      <div className="m-files-bar">
        <label className="m-search">
          <SearchOutlined />
          <input type="search" value={q} placeholder="在当前目录下搜索名称" onChange={(e) => setQ(e.target.value)} />
        </label>
        <div className="m-seg">
          <button className={kind === "files" ? "on" : ""} onClick={() => setKind("files")}>文件</button>
          <button className={kind === "dirs" ? "on" : ""} onClick={() => setKind("dirs")}>目录</button>
        </div>
      </div>
      <div className="m-files-meta">
        <span className="ell t3 mono">{path?.path}</span>
        {filter && (
          <button className="m-filter" onClick={() => setState({ analysisFilter: undefined })}>
            {filterLabel(filter)}<CloseOutlined />
          </button>
        )}
      </div>
      <div className="m-list-head">
        按实际占用排序<span className="t3">{res ? `${formatCount(res.total)} 项` : "加载中…"}</span>
      </div>
      {res?.items.map((n) => (
        <Row
          key={n.id}
          n={n}
          whole={whole}
          sub={`${formatDate(n.mtime)} · ${rel(n.dirPath)}`}
          onOpen={() => (n.dir ? (goDir(n.id), onBrowse()) : openSheet(n.id))}
          onMore={() => openSheet(n.id)}
        />
      ))}
      {res && res.items.length < res.total && res.items.length < 10000 && <button className="m-loadmore" onClick={more}>再显示 100 项</button>}
      {res && !res.total && <Empty title="没有符合条件的项" />}
    </div>
  );
}

// ---------- 扫描 ----------

function ScanTab() {
  const summary = useStore((s) => s.summary);
  const scanning = summary?.state === "scanning";
  const [vols, setVols] = useState<Volume[]>([]);
  const [target, setTarget] = useState<string>("");
  const [custom, setCustom] = useState(() => localStorage.getItem("ds.m.custom") ?? "");
  useEffect(() => {
    api.volumes().then((v) => {
      setVols(v);
      setTarget((t) => t || v.find((x) => x.type === "fixed")?.path || v[0]?.path || "__dir__");
    }).catch(() => {});
  }, []);
  const linux = summary?.platform === "linux";
  const path = target === "__dir__" ? custom.trim() : target;
  const go = () => {
    if (target === "__dir__") localStorage.setItem("ds.m.custom", custom.trim());
    startScan(path);
  };
  const r = summary?.result;
  return (
    <div className="m-pad">
      {r && (
        <section className="m-card m-last">
          <h4>当前结果</h4>
          <div className="mono ell">{r.rootPath}</div>
          <div className="t3">
            {formatBytes(r.alloc)} · {formatCount(r.files)} 个文件 · {formatCount(r.dirs)} 个目录 · 扫描 {formatDuration(r.scanMs)}
          </div>
        </section>
      )}
      <section className="m-card">
        <h4>扫描位置</h4>
        {vols.map((v) => {
          const used = v.total - v.free;
          return (
            <button key={v.path} className={`m-vol ${target === v.path ? "on" : ""}`} onClick={() => setTarget(v.path)}>
              <span className="m-radio" />
              <span className="m-vol-body">
                <span className="m-vol-l1">
                  <b className="ell">{v.letter}</b>
                  <span className="t3 m-vol-type">{v.label || (v.type === "remote" ? "网络驱动器" : v.type === "removable" ? "可移动磁盘" : "本地磁盘")} · {v.fs}</span>
                </span>
                <span className="m-vol-bar"><i style={{ width: `${v.total ? (used / v.total) * 100 : 0}%` }} /></span>
                <span className="t3 num">{formatBytes(v.free)} 可用 / {formatBytes(v.total)}</span>
              </span>
            </button>
          );
        })}
        <button className={`m-vol ${target === "__dir__" ? "on" : ""}`} onClick={() => setTarget("__dir__")}>
          <span className="m-radio" />
          <span className="m-vol-body">
            <span className="m-vol-l1"><b><FolderOpenOutlined /> 指定目录</b></span>
            {target === "__dir__" && (
              <input
                className="m-input mono"
                value={custom}
                autoCapitalize="off"
                autoCorrect="off"
                spellCheck={false}
                placeholder={linux ? "/home/用户名/目录" : "D:\\Projects"}
                onClick={(e) => e.stopPropagation()}
                onChange={(e) => setCustom(e.target.value)}
              />
            )}
          </span>
        </button>
      </section>
      <button className="m-btn primary block" disabled={scanning || !path} onClick={go}>{scanning ? "正在扫描…" : "开始扫描"}</button>
      <p className="t3 m-hint">
        {linux
          ? "不跟随符号链接，也不进入其他挂载点；外接盘请单独选择。"
          : "NTFS 磁盘读取 MFT，几秒内完成；其他位置使用普通遍历。"}
        只读扫描，不会删除或修改任何文件。
      </p>
    </div>
  );
}

// ---------- 详情弹层 ----------

function Sheet({ id, onClose, onBrowse }: { id: number; onClose: () => void; onBrowse: () => void }) {
  const mode = useStore((s) => s.mode);
  const [n, setN] = useState<(NodeInfo & { path: string; parent: number }) | null>(null);
  const [ex, setEx] = useState<Explain | null>(null);
  useEffect(() => {
    const ac = new AbortController();
    api.node(id).then(setN).catch(() => {});
    api.explain(id, ac.signal).then(setEx).catch(() => {});
    return () => ac.abort();
  }, [id]);
  const tags = flagTags(n?.flags);
  const why =
    ex?.basis === "rule" && ex.rule
      ? `命中规则「${ex.rule.name}」（${KIND_LABEL[ex.rule.kind]}：${ex.rule.pattern}）${ex.atSelf || !ex.atPath ? "" : `，继承自 ${ex.atPath}`}`
      : ex?.basis === "inferred"
        ? "目录本身没有规则命中，按其内容中占比最大的用途显示。"
        : ex?.basis === "none"
          ? "没有规则命中，归为未分类。未分类不代表可以删除。"
          : "";
  // 进入目录：用目录记录替换掉弹层那条历史，返回键直接回到原来的目录
  const enter = (target: number) => { goDir(target, true); onClose(); onBrowse(); };
  return (
    <>
      <div className="m-mask" onClick={() => history.back()} />
      <div className="m-sheet" role="dialog">
        <div className="m-grab" />
        {n && (
          <>
            <div className="m-sh-head">
              <NodeIcon dir={n.dir} ext={n.ext} name={n.name} />
              <div className="m-sh-title">
                <b>{n.name}</b>
                <span className="mono">{n.path}</span>
              </div>
            </div>
            <div className="m-sh-big num">{formatBytes(n.alloc)}<span className="t3">实际占用</span></div>
            <dl className="m-kv">
              <dt>逻辑大小</dt><dd className="num">{formatBytes(n.size)}</dd>
              {n.dir ? (<><dt>包含</dt><dd>{formatCount(n.files)} 个文件 · {formatCount(n.dirs)} 个目录</dd></>) : (<><dt>类型</dt><dd>{extLabel(n.ext)}</dd></>)}
              <dt>修改时间</dt><dd>{formatTime(n.mtime)}</dd>
              {tags.length > 0 && (<><dt>属性</dt><dd>{tags.join("、")}</dd></>)}
            </dl>
            <div className="m-why">
              <b><i style={{ background: catColor(n.cat, mode) }} />{catDef(n.cat).label}</b>
              <span>{why}</span>
            </div>
            <div className="m-actions">
              {n.dir ? (
                <button onClick={() => enter(n.id)}><AppstoreOutlined />进入此目录</button>
              ) : (
                n.parent >= 0 && <button onClick={() => enter(n.parent)}><FolderOpenOutlined />打开所在目录</button>
              )}
              <button onClick={() => copyPath(n.id)}><CopyOutlined />复制完整路径</button>
              {n.dir && <button onClick={() => exportCsv(n.id, "files")}><DownloadOutlined />导出此目录文件清单 (CSV)</button>}
            </div>
          </>
        )}
      </div>
    </>
  );
}

// ---------- 外壳 ----------

export default function MobileApp() {
  const summary = useStore((s) => s.summary);
  const scanGen = useStore((s) => s.scanGen);
  const scanning = summary?.state === "scanning";
  const [tab, setTab] = useState<Tab | null>(null);
  const [sheet, setSheet] = useState<number | undefined>();
  const sheetRef = useRef<number | undefined>(undefined);
  sheetRef.current = sheet;
  const mainRef = useRef<HTMLElement>(null);

  const cur: Tab = tab ?? (summary && !summary.result && !scanning ? "scan" : "browse");
  const switchTab = (t: Tab) => {
    setTab(t);
    mainRef.current?.scrollTo({ top: 0 });
  };

  // 扫描完成：回到浏览
  useEffect(() => {
    if (scanGen) setTab("browse");
  }, [scanGen]);

  useEffect(() => {
    const onPop = (e: PopStateEvent) => {
      if (sheetRef.current !== undefined) {
        setSheet(undefined);
        return;
      }
      const st = getState();
      const r = st.summary?.result;
      if (!r) return;
      const f = e.state?.fathom;
      setState({ treemapRoot: f && f.g === st.scanGen ? f.root : r.rootId });
    };
    addEventListener("popstate", onPop);
    return () => removeEventListener("popstate", onPop);
  }, []);

  const openSheet = (id: number) => {
    history.pushState({ ...(history.state ?? {}), sheet: true }, "");
    setSheet(id);
  };

  return (
    <div className="m-app">
      <Header />
      {scanning && <ScanProgress />}
      <main className="m-main" ref={mainRef}>
        {cur === "browse" && <BrowseTab openSheet={openSheet} onScan={() => switchTab("scan")} />}
        {cur === "analysis" && <AnalysisTab onScan={() => switchTab("scan")} onBrowse={() => switchTab("browse")} onFilter={(f) => { setState({ analysisFilter: f }); switchTab("files"); }} />}
        {cur === "files" && <FilesTab openSheet={openSheet} onBrowse={() => switchTab("browse")} onScan={() => switchTab("scan")} />}
        {cur === "scan" && <ScanTab />}
      </main>
      <nav className="m-tabs">
        {TABS.map((t) => (
          <button key={t.key} className={cur === t.key ? "on" : ""} onClick={() => switchTab(t.key)}>
            {t.icon}<span>{t.label}</span>
          </button>
        ))}
      </nav>
      {sheet !== undefined && <Sheet id={sheet} onClose={() => setSheet(undefined)} onBrowse={() => switchTab("browse")} />}
    </div>
  );
}
