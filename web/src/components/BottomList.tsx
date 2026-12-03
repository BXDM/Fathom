// 空间浏览下方的列表：此目录内容 / 最大文件 / 搜索。范围 = 当前 Treemap 根目录。
import { SearchOutlined } from "@ant-design/icons";
import { Input, Table, type TableColumnsType } from "antd";
import { useEffect, useRef, useState } from "react";
import { api, type NodeInfo } from "../api";
import { selectNode, setTreemapRoot } from "../state/actions";
import { setState, useStore, type ListTab } from "../state/store";
import { formatBytes, formatCount, formatDate, formatPercent } from "../theme/tokens";
import { CatChip, Flags, NodeIcon } from "./cells";
import { useNodeMenu } from "./NodeMenu";

const TABS: { key: ListTab; label: string }[] = [
  { key: "contents", label: "此目录内容" },
  { key: "largest", label: "最大文件" },
  { key: "search", label: "搜索" },
];

export function BottomList({ root, rootAlloc, height }: { root: number; rootAlloc: number; height: number }) {
  const tab = useStore((s) => s.listTab);
  const mode = useStore((s) => s.mode);
  const selected = useStore((s) => s.selected);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const openMenu = useNodeMenu();
  const [rows, setRows] = useState<NodeInfo[]>([]);
  const [total, setTotal] = useState(0);
  const [loading, setLoading] = useState(false);
  const [q, setQ] = useState("");
  const [qDeb, setQDeb] = useState("");
  const req = useRef(0);

  useEffect(() => {
    const t = setTimeout(() => setQDeb(q.trim()), 180);
    return () => clearTimeout(t);
  }, [q]);

  useEffect(() => {
    const id = ++req.current;
    const ac = new AbortController();
    setLoading(true);
    const p =
      tab === "contents" ? api.children(root, 0, 2000, ac.signal)
      : tab === "largest" ? api.files({ root, limit: 1000 }, ac.signal)
      : qDeb ? api.files({ root, q: qDeb, limit: 1000 }, ac.signal)
      : Promise.resolve({ total: 0, items: [] as NodeInfo[] });
    p.then((r) => {
      if (id !== req.current) return;
      setRows(r.items);
      setTotal(r.total);
    }).catch(() => {}).finally(() => id === req.current && setLoading(false));
    return () => ac.abort();
  }, [tab, root, qDeb, scanGen, clsGen]);

  const columns: TableColumnsType<NodeInfo> = [
    {
      title: "名称", key: "name", ellipsis: true,
      render: (_, n) => (
        <span className="name-cell">
          <NodeIcon dir={n.dir} ext={n.ext} name={n.name} mode={mode} />
          <span className="ell" title={n.name}>{n.name}</span>
          <Flags flags={n.flags} />
        </span>
      ),
    },
    ...(tab !== "contents"
      ? [{ title: "所在目录", key: "dir", width: "30%", render: (_: unknown, n: NodeInfo) => <span className="path-tail" title={n.dirPath}><bdi>{n.dirPath}</bdi></span> }]
      : []),
    { title: "用途", key: "cat", width: 112, render: (_, n) => <CatChip cat={n.cat} mode={mode} /> },
    { title: "实际占用", key: "alloc", width: 90, align: "right", render: (_, n) => <span className="num strong">{formatBytes(n.alloc)}</span> },
    { title: "占比", key: "pct", width: 64, align: "right", render: (_, n) => <span className="num t2">{formatPercent(n.alloc, rootAlloc)}</span> },
    { title: "修改时间", key: "mtime", width: 92, render: (_, n) => <span className="num t2">{formatDate(n.mtime)}</span> },
  ];

  return (
    <div className="list" style={{ height }}>
      <div className="list-head">
        <div className="tabs" role="tablist">
          {TABS.map((t) => (
            <button key={t.key} className={`tab ${tab === t.key ? "on" : ""}`} onClick={() => setState({ listTab: t.key })}>{t.label}</button>
          ))}
        </div>
        {tab === "search" && (
          <Input
            className="list-search"
            autoFocus
            allowClear
            size="small"
            prefix={<SearchOutlined style={{ color: "var(--ds-text3)" }} />}
            placeholder="在当前目录下搜索文件名"
            value={q}
            onChange={(e) => setQ(e.target.value)}
          />
        )}
        <span className="t3 num" style={{ marginLeft: "auto", fontSize: 12 }}>
          {tab === "search" && !qDeb ? "输入关键词" : `${formatCount(total)} 项${total > rows.length ? `（显示前 ${formatCount(rows.length)}）` : ""}`}
        </span>
      </div>
      <div className="tbl">
        <Table<NodeInfo>
          virtual
          size="small"
          rowKey="id"
          columns={columns}
          dataSource={rows}
          loading={loading && rows.length === 0}
          pagination={false}
          scroll={{ y: Math.max(60, height - 32 - 27) }}
          showSorterTooltip={false}
          locale={{ emptyText: tab === "search" && !qDeb ? " " : "没有内容" }}
          rowClassName={(n) => (n.id === selected ? "row-sel" : "")}
          onRow={(n) => ({
            onClick: () => selectNode(n.id, "list"),
            onDoubleClick: () => n.dir && setTreemapRoot(n.id),
            onContextMenu: (e) => { selectNode(n.id, "list"); openMenu(e, { id: n.id, dir: n.dir, parent: tab === "contents" ? root : undefined }); },
          })}
        />
      </div>
    </div>
  );
}
