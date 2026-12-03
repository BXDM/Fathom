// 目录树（左栏）：只列目录，三列（名称 / 占用 / 比例条），自研虚拟列表，展开时按需加载。
import { CaretRightOutlined, LoadingOutlined, SearchOutlined } from "@ant-design/icons";
import { Input } from "antd";
import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { api, type NodeInfo } from "../api";
import { selectNode, setTreemapRoot } from "../state/actions";
import { useStore } from "../state/store";
import { catColor, formatBytes, formatCount } from "../theme/tokens";
import { FolderIcon } from "./cells";
import { useNodeMenu } from "./NodeMenu";

const ROW = 26;
const PAGE = 400;

interface Row {
  key: string;
  node?: NodeInfo;
  depth: number;
  parent?: NodeInfo;
  moreOf?: number;
  moreCount?: number;
  sub?: string; // 筛选结果：所在目录
}

export function DirTree() {
  const result = useStore((s) => s.summary?.result);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const mode = useStore((s) => s.mode);
  const selectedPath = useStore((s) => s.selectedPath);
  const selectSource = useStore((s) => s.selectSource);
  const openMenu = useNodeMenu();

  const [rootNode, setRootNode] = useState<NodeInfo | null>(null);
  const [kids, setKids] = useState<Map<number, { items: NodeInfo[]; total: number; seen: number }>>(new Map());
  const [expanded, setExpanded] = useState<Set<number>>(new Set());
  const [loading, setLoading] = useState<Set<number>>(new Set());
  const [filter, setFilter] = useState("");
  const [hits, setHits] = useState<NodeInfo[] | null>(null);
  const kidsRef = useRef(kids);
  kidsRef.current = kids;
  const boxRef = useRef<HTMLDivElement>(null);
  const [scroll, setScroll] = useState({ top: 0, h: 400 });

  // 子目录：后端按占用降序返回全部子项，这里只保留目录；分页加载
  const load = useCallback(async (id: number, offset = 0) => {
    setLoading((s) => new Set(s).add(id));
    try {
      const r = await api.children(id, offset, PAGE);
      setKids((m) => {
        const n = new Map(m);
        const prev = offset ? n.get(id)?.items ?? [] : [];
        n.set(id, { items: [...prev, ...r.items.filter((x) => x.dir)], total: r.total, seen: offset + r.items.length });
        return n;
      });
    } finally {
      setLoading((s) => {
        const n = new Set(s);
        n.delete(id);
        return n;
      });
    }
  }, []);

  useEffect(() => {
    setKids(new Map());
    setRootNode(null);
    if (!result) return;
    api.node(result.rootId).then((n) => {
      setRootNode({ ...n, name: n.path });
      setExpanded(new Set([n.id]));
      load(n.id);
    }).catch(() => {});
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [scanGen, result?.rootId]);
  // 重新分类只影响用途颜色：保留展开状态，重新拉取根和已展开目录
  useEffect(() => {
    if (!clsGen || !result) return;
    api.node(result.rootId).then((n) => setRootNode({ ...n, name: n.path })).catch(() => {});
    for (const id of expanded) load(id);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [clsGen]);

  const toggle = useCallback((n: NodeInfo) => {
    if (!n.dir || !n.dirs) return;
    setExpanded((s) => {
      const x = new Set(s);
      if (x.has(n.id)) x.delete(n.id);
      else {
        x.add(n.id);
        if (!kidsRef.current.has(n.id)) load(n.id);
      }
      return x;
    });
  }, [load]);

  // 筛选：后端目录名搜索
  useEffect(() => {
    const q = filter.trim();
    if (!q || !result) return setHits(null);
    const ac = new AbortController();
    const t = setTimeout(() => {
      api.files({ kind: "dirs", q, limit: 300 }, ac.signal).then((r) => setHits(r.items)).catch(() => {});
    }, 160);
    return () => { clearTimeout(t); ac.abort(); };
  }, [filter, result, scanGen]);

  const rows = useMemo(() => {
    const out: Row[] = [];
    if (hits) {
      for (const h of hits) out.push({ key: `h${h.id}`, node: h, depth: 0, sub: h.dirPath });
      return out;
    }
    if (!rootNode) return out;
    const walk = (n: NodeInfo, depth: number, parent?: NodeInfo) => {
      out.push({ key: String(n.id), node: n, depth, parent });
      if (!expanded.has(n.id)) return;
      const k = kids.get(n.id);
      if (!k) return;
      for (const c of k.items) walk(c, depth + 1, n);
      if (k.total > k.seen) out.push({ key: `more-${n.id}`, depth: depth + 1, moreOf: n.id, moreCount: k.total - k.seen });
    };
    walk(rootNode, 0);
    return out;
  }, [rootNode, kids, expanded, hits]);

  // 其他视图选中：展开祖先链（文件则定位到其所在目录）并滚动到可见
  const selDir = useMemo(() => {
    if (!selectedPath) return undefined;
    const c = selectedPath.chain;
    const last = c[c.length - 1];
    return last?.dir ? last.id : c[c.length - 2]?.id;
  }, [selectedPath]);
  useEffect(() => {
    if (!selectedPath || !rootNode || selectSource === "tree") return;
    const chain = selectedPath.chain.filter((c) => c.dir);
    let cancelled = false;
    (async () => {
      for (let i = 0; i < chain.length - 1; i++) {
        const id = chain[i].id, next = chain[i + 1].id;
        if (cancelled) return;
        if (!kidsRef.current.has(id)) await load(id).catch(() => {});
        for (let g = 0; g < 20; g++) {
          const k = kidsRef.current.get(id);
          if (!k || k.items.some((x) => x.id === next) || k.seen >= k.total) break;
          await load(id, k.seen).catch(() => {});
        }
      }
      if (cancelled) return;
      setExpanded((s) => {
        const x = new Set(s);
        chain.slice(0, -1).forEach((c) => x.add(c.id));
        return x;
      });
    })();
    return () => { cancelled = true; };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [selectedPath, rootNode]);
  useEffect(() => {
    if (selDir === undefined || selectSource === "tree") return;
    const i = rows.findIndex((r) => r.node?.id === selDir);
    const el = boxRef.current;
    if (i < 0 || !el) return;
    const y = i * ROW;
    if (y < el.scrollTop || y > el.scrollTop + el.clientHeight - ROW) el.scrollTop = Math.max(0, y - el.clientHeight / 2);
  }, [rows, selDir, selectSource]);

  useEffect(() => {
    const el = boxRef.current;
    if (!el) return;
    const ro = new ResizeObserver(() => setScroll((s) => ({ ...s, h: el.clientHeight })));
    ro.observe(el);
    return () => ro.disconnect();
  }, []);

  const first = Math.max(0, Math.floor(scroll.top / ROW) - 8);
  const last = Math.min(rows.length, Math.ceil((scroll.top + scroll.h) / ROW) + 8);

  return (
    <section className="pane tree">
      <div className="pane-head">
        <span className="pane-title">目录</span>
        {result && <span className="pane-sub num">{formatCount(result.dirs)} 个目录</span>}
      </div>
      <Input
        className="tree-filter"
        size="small"
        allowClear
        prefix={<SearchOutlined style={{ color: "var(--ds-text3)" }} />}
        placeholder="筛选目录"
        value={filter}
        onChange={(e) => setFilter(e.target.value)}
        disabled={!result}
      />
      <div className="tree-cols"><span>{hits ? `匹配 ${formatCount(hits.length)} 个目录` : "名称"}</span><span>占用</span><span /></div>
      <div className="vlist" ref={boxRef} onScroll={(e) => setScroll({ top: e.currentTarget.scrollTop, h: e.currentTarget.clientHeight })}>
        {!result && <div className="tree-empty">扫描完成后在这里浏览目录。</div>}
        <div style={{ height: rows.length * ROW }}>
          {rows.slice(first, last).map((r, k) => {
            const i = first + k;
            const style = { top: i * ROW };
            if (r.moreOf !== undefined)
              return (
                <div key={r.key} className="trow" style={style} onClick={() => load(r.moreOf!, kids.get(r.moreOf!)?.seen ?? 0)}>
                  <span className="more-row" style={{ paddingLeft: r.depth * 13 + 20 }}>显示更多（还有 {formatCount(r.moreCount)} 项）</span>
                </div>
              );
            const n = r.node!;
            const share = r.parent ? n.alloc / Math.max(r.parent.alloc, 1) : 1;
            const canExpand = !hits && !!n.dirs;
            const open = expanded.has(n.id);
            return (
              <div
                key={r.key}
                className={`trow ${n.id === selDir ? "sel" : ""}`}
                style={style}
                title={r.sub ? `${r.sub}\\${n.name}` : undefined}
                onClick={() => selectNode(n.id, "tree")}
                onDoubleClick={() => { setTreemapRoot(n.id); if (canExpand && !open) toggle(n); }}
                onContextMenu={(e) => { selectNode(n.id, "tree"); openMenu(e, { id: n.id, dir: true, parent: r.parent?.id }); }}
              >
                <div className="tname" style={{ paddingLeft: r.depth * 13 }}>
                  <span
                    className={`caret ${canExpand ? "" : "none"} ${open ? "open" : ""}`}
                    onClick={(e) => { e.stopPropagation(); toggle(n); }}
                    onDoubleClick={(e) => e.stopPropagation()}
                  >
                    {loading.has(n.id) ? <LoadingOutlined style={{ fontSize: 9 }} /> : <CaretRightOutlined style={{ fontSize: 9 }} />}
                  </span>
                  <FolderIcon name={n.name} />
                  <span className="ell">{n.name}</span>
                </div>
                <span className={`tsize num ${share < 0.05 && r.parent ? "t2" : ""}`}>{formatBytes(n.alloc)}</span>
                <span className="tshare">
                  {!hits && (
                    <span className="mini"><i style={{ width: `${Math.max(3, share * 100)}%`, background: catColor(n.cat, mode) }} /></span>
                  )}
                </span>
              </div>
            );
          })}
        </div>
      </div>
    </section>
  );
}
