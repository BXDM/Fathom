// 空间分析：范围 = 当前 Treemap 根目录。用途分类 / 文件年龄 / 大小分布 / 容量排行 / 筛选结果。
// 单击任意图表的一项 → 下方筛选结果更新，可跳转到 Treemap（自动切换为对应的着色方式）。
import { Table, type TableColumnsType } from "antd";
import { useEffect, useMemo, useState } from "react";
import { api, type Analysis, type NodeInfo } from "../api";
import HBarChart, { type BarItem } from "../charts/HBarChart";
import VBarChart, { type VBarItem } from "../charts/VBarChart";
import { CatChip, NodeIcon } from "../components/cells";
import { Crumbs, useBackspaceUp } from "../components/Crumbs";
import { useNodeMenu } from "../components/NodeMenu";
import { useHeight } from "../components/useHeight";
import { exportCsv, selectNode, setTreemapRoot } from "../state/actions";
import { setColorMode, setState, useStore, type AnalysisFilter } from "../state/store";
import {
  AGES, catColor, catDef, formatBytes, formatCount, formatDate, formatPercent, PALETTES, SIZE_LABELS, withAlpha,
} from "../theme/tokens";

type Metric = "bytes" | "count";

function filterLabel(f: AnalysisFilter) {
  if (f.kind === "cat") return `用途 = ${catDef(f.value).label}`;
  if (f.kind === "age") return `修改时间 = ${AGES[f.value].label}`;
  return `大小 = ${SIZE_LABELS[f.value]}`;
}

function Rank({ an, mode }: { an: Analysis; mode: "light" | "dark" }) {
  const [kind, setKind] = useState<"dirs" | "files">("dirs");
  const selected = useStore((s) => s.selected);
  const openMenu = useNodeMenu();
  const list = kind === "dirs" ? an.topDirs : an.topFiles;
  const max = list[0]?.alloc || 1;
  return (
    <div className="cell">
      <div className="cell-head">
        <span className="cell-title">容量排行</span>
        <span className="t3" style={{ fontSize: 12 }}>{kind === "dirs" ? "已合并逐层嵌套的单链目录" : "最大的文件"}</span>
        <span className="spacer" />
        <div className="seg sm">
          <button className={kind === "dirs" ? "on" : ""} onClick={() => setKind("dirs")}>目录</button>
          <button className={kind === "files" ? "on" : ""} onClick={() => setKind("files")}>文件</button>
        </div>
      </div>
      <div className="rank">
        {list.map((d, i) => (
          <div
            key={d.id}
            className={`rank-row ${d.id === selected ? "sel" : ""}`}
            title={`${d.dirPath}\\${d.name}\n单击选中 · 双击在 Treemap 中打开`}
            onClick={() => selectNode(d.id, "analysis")}
            onDoubleClick={() => { if (d.dir) setTreemapRoot(d.id); else selectNode(d.id, "analysis"); setState({ view: "browse" }); }}
            onContextMenu={(e) => { selectNode(d.id, "analysis"); openMenu(e, { id: d.id, dir: d.dir }); }}
          >
            <span className="t3 num">{i + 1}</span>
            <span style={{ minWidth: 0 }}>
              <div className="name-cell"><NodeIcon dir={d.dir} ext={d.ext} name={d.name} mode={mode} /><span className="ell">{d.name}</span></div>
              <div className="sub path-tail"><bdi>{d.dirPath}</bdi></div>
            </span>
            <span style={{ textAlign: "right" }}>
              <b className="num">{formatBytes(d.alloc)}</b>
              <div className="rank-bar"><i style={{ width: `${(d.alloc / max) * 100}%`, background: catColor(d.cat, mode) }} /></div>
            </span>
          </div>
        ))}
        {!list.length && <div className="cell-empty">没有数据</div>}
      </div>
    </div>
  );
}

function Results({ root, filter, mode }: { root: number; filter?: AnalysisFilter; mode: "light" | "dark" }) {
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const selected = useStore((s) => s.selected);
  const openMenu = useNodeMenu();
  const [rows, setRows] = useState<NodeInfo[]>([]);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(false);
  const [boxRef, h] = useHeight<HTMLDivElement>();
  useEffect(() => {
    if (!filter) return setRows([]);
    const ac = new AbortController();
    setLoading(true);
    api.files({
      root, limit: 500,
      cat: filter.kind === "cat" ? filter.value : undefined,
      age: filter.kind === "age" ? filter.value : undefined,
      sizeBucket: filter.kind === "size" ? filter.value : undefined,
    }, ac.signal).then((r) => { setRows(r.items); setTotal(r.total); }).catch(() => {}).finally(() => !ac.signal.aborted && setLoading(false));
    return () => ac.abort();
  }, [root, filter, scanGen, clsGen]);
  const sum = rows.reduce((a, r) => a + r.alloc, 0);
  const columns: TableColumnsType<NodeInfo> = [
    { title: "名称", key: "name", ellipsis: true, render: (_, n) => <span className="name-cell"><NodeIcon dir={false} ext={n.ext} mode={mode} /><span className="ell">{n.name}</span></span> },
    { title: "所在目录", key: "dir", render: (_, n) => <span className="path-tail" title={n.dirPath}><bdi>{n.dirPath}</bdi></span> },
    { title: "用途", key: "cat", width: 112, render: (_, n) => <CatChip cat={n.cat} mode={mode} /> },
    { title: "实际占用", key: "alloc", width: 92, align: "right", render: (_, n) => <span className="num strong">{formatBytes(n.alloc)}</span> },
    { title: "修改时间", key: "mtime", width: 96, render: (_, n) => <span className="num t2">{formatDate(n.mtime)}</span> },
  ];
  const toTreemap = () => {
    if (filter?.kind === "cat") setColorMode("category");
    if (filter?.kind === "age") setColorMode("age");
    setState({ view: "browse" });
  };
  return (
    <div className="cell wide">
      <div className="result-head">
        <span className="cell-title">筛选结果</span>
        {filter ? (
          <>
            <span className="filter-pill" title="清除筛选" onClick={() => setState({ analysisFilter: undefined })}>{filterLabel(filter)} ✕</span>
            <span className="t3 num" style={{ fontSize: 12 }}>{formatCount(total)} 个文件{total > rows.length ? ` · 前 ${rows.length} 个共 ${formatBytes(sum)}` : ` · ${formatBytes(sum)}`}</span>
          </>
        ) : (
          <span className="t3" style={{ fontSize: 12 }}>单击上方任意图表中的一项，在这里列出对应文件</span>
        )}
        <span style={{ flex: 1 }} />
        <button className="btn sm ghost" onClick={() => exportCsv(root, "files")}>导出当前范围 CSV</button>
        <button className="btn sm" onClick={toTreemap}>在 Treemap 中查看</button>
      </div>
      <div className="tbl" ref={boxRef}>
        {filter && (
          <Table<NodeInfo>
            virtual size="small" rowKey="id" columns={columns} dataSource={rows} pagination={false}
            loading={loading && !rows.length} scroll={{ y: Math.max(80, h - 27) }}
            rowClassName={(n) => (n.id === selected ? "row-sel" : "")}
            onRow={(n) => ({
              onClick: () => selectNode(n.id, "analysis"),
              onContextMenu: (e) => { selectNode(n.id, "analysis"); openMenu(e, { id: n.id, dir: false }); },
            })}
          />
        )}
      </div>
    </div>
  );
}

export default function AnalysisView() {
  const result = useStore((s) => s.summary?.result);
  const treemapRoot = useStore((s) => s.treemapRoot);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const filter = useStore((s) => s.analysisFilter);
  const mode = useStore((s) => s.mode);
  const root = treemapRoot ?? result?.rootId;
  const [metric, setMetric] = useState<Metric>("bytes");
  const [an, setAn] = useState<Analysis | null>(null);
  const [catRef, catH] = useHeight<HTMLDivElement>();
  useBackspaceUp(root);

  useEffect(() => {
    if (root === undefined) return;
    const ac = new AbortController();
    api.analysis(root, ac.signal).then(setAn).catch(() => {});
    return () => ac.abort();
  }, [root, scanGen, clsGen]);

  const val = (b: { alloc: number; count: number }) => (metric === "bytes" ? b.alloc : b.count);
  const fmt = metric === "bytes" ? (v: number) => formatBytes(v) : (v: number) => formatCount(Math.round(v));
  const accent = PALETTES[mode].accent;

  const catItems = useMemo<BarItem[]>(() => {
    if (!an) return [];
    const total = an.cats.reduce((a, c) => a + val(c), 0);
    return an.cats.filter((c) => val(c) > 0).sort((a, b) => val(b) - val(a)).map((c) => {
      const def = catDef(c.cat);
      return {
        key: c.cat, label: def.label, value: val(c), color: catColor(c.cat, mode), extra: formatPercent(val(c), total),
        tooltip: {
          title: def.label, subtitle: def.desc, color: catColor(c.cat, mode),
          rows: [
            { label: "实际占用", value: formatBytes(c.alloc), strong: metric === "bytes" },
            { label: "文件数", value: formatCount(c.count), strong: metric === "count" },
            { label: "占比", value: formatPercent(val(c), total) },
          ],
          hint: "单击：列出这些文件",
        },
      };
    });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [an, metric, mode]);

  const ageItems = useMemo<VBarItem[]>(() => (an?.ages ?? []).map((b, i) => ({
    key: String(i), label: AGES[i].label, value: val(b), color: AGES[i][mode],
    tooltip: { title: `修改于 ${AGES[i].label}`, color: AGES[i][mode], rows: [{ label: "实际占用", value: formatBytes(b.alloc), strong: true }, { label: "文件数", value: formatCount(b.count) }], hint: "单击：列出这些文件" },
    // eslint-disable-next-line react-hooks/exhaustive-deps
  })), [an, metric, mode]);

  const sizeItems = useMemo<VBarItem[]>(() => (an?.sizes ?? []).map((b, i) => ({
    key: String(i), label: SIZE_LABELS[i].replace(" ", ""), value: b.alloc, line: b.count, color: withAlpha(accent, 0.25 + (0.75 * i) / 7),
    tooltip: { title: `文件大小 ${SIZE_LABELS[i]}`, color: accent, rows: [{ label: "实际占用", value: formatBytes(b.alloc), strong: true }, { label: "文件数", value: formatCount(b.count) }], hint: "单击：列出这些文件" },
  })), [an, accent]);

  if (root === undefined)
    return <main className="view analysis"><div /><div className="blank"><h3>还没有扫描结果</h3><span>扫描磁盘或目录后，在这里按用途、文件年龄和大小分析空间占用。</span></div></main>;

  const pick = (f: AnalysisFilter) =>
    setState((s) => ({ analysisFilter: s.analysisFilter && s.analysisFilter.kind === f.kind && s.analysisFilter.value === f.value ? undefined : f }));
  return (
    <main className="view analysis">
      <div className="scopebar">
        <span className="t3">范围</span>
        <Crumbs root={root} flex={false} />
        {an && <span className="t3 num" style={{ fontSize: 12, whiteSpace: "nowrap" }}>{formatBytes(an.alloc)} · {formatCount(an.files)} 个文件</span>}
        <span style={{ flex: 1 }} />
        <span className="t3" style={{ fontSize: 12 }}>统计口径</span>
        <div className="seg sm">
          <button className={metric === "bytes" ? "on" : ""} onClick={() => setMetric("bytes")}>容量</button>
          <button className={metric === "count" ? "on" : ""} onClick={() => setMetric("count")}>文件数</button>
        </div>
      </div>
      <div className="agrid">
        <div className="cell">
          <div className="cell-head">
            <span className="cell-title">用途分类</span>
            <span className="t3" style={{ fontSize: 12 }}>基于规则 · 可追溯</span>
            <span className="spacer" />
            <button className="link" onClick={() => setState({ rulesOpen: true })}>规则…</button>
          </div>
          <div className="cell-body" ref={catRef}>
            <div style={{ position: "absolute", inset: 0, overflow: "hidden" }}>
            {catItems.length > 0 && (
              <HBarChart
                items={catItems}
                height={Math.min(catH, catItems.length * 26)}
                labelWidth={104}
                extraWidth={44}
                selectedKey={filter?.kind === "cat" ? filter.value : undefined}
                onPick={(it) => pick({ kind: "cat", value: it.key })}
                valueLabels
              />
            )}
            </div>
          </div>
        </div>
        <div className="cell">
          <div className="cell-head"><span className="cell-title">文件年龄</span><span className="t3" style={{ fontSize: 12 }}>按最后修改时间 · {metric === "bytes" ? "容量" : "文件数"}</span></div>
          <div className="cell-body">
            {an && <VBarChart items={ageItems} format={fmt} selectedKey={filter?.kind === "age" ? String(filter.value) : undefined} onPick={(it) => pick({ kind: "age", value: Number(it.key) })} />}
          </div>
        </div>
        <div className="cell">
          <div className="cell-head"><span className="cell-title">文件大小分布</span><span className="t3" style={{ fontSize: 12 }}>柱 = 容量 · 线 = 文件数</span></div>
          <div className="cell-body">
            {an && <VBarChart items={sizeItems} format={(v) => formatBytes(v)} withLine selectedKey={filter?.kind === "size" ? String(filter.value) : undefined} onPick={(it) => pick({ kind: "size", value: Number(it.key) })} />}
          </div>
        </div>
        {an ? <Rank an={an} mode={mode} /> : <div className="cell" />}
        <Results root={root} filter={filter} mode={mode} />
      </div>
    </main>
  );
}

