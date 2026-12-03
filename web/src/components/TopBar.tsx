// 顶栏（44px，一行）：品牌、扫描目标、扫描、一级视图、容量条、主题、导出。
import { ExportOutlined, FolderOpenOutlined, MoonOutlined, SunOutlined } from "@ant-design/icons";
import { Dropdown, Input, Select, Tooltip } from "antd";
import { useEffect, useMemo, useState } from "react";
import { api, type NodeInfo, type Volume } from "../api";
import { exportCsv, startScan } from "../state/actions";
import { setState, setThemePref, useStore, type View } from "../state/store";
import { formatBytes, formatPercent, PALETTES, shade } from "../theme/tokens";

export function Logo({ size = 20 }: { size?: number }) {
  return (
    <svg width={size} height={size} viewBox="0 0 64 64" aria-hidden>
      <rect x="2" y="2" width="60" height="60" rx="14" fill="#161b2d" />
      <rect x="11" y="11" width="24" height="42" rx="3" fill="#4c6ef5" />
      <rect x="38" y="11" width="15" height="21" rx="3" fill="#20c997" />
      <rect x="38" y="35" width="15" height="8" rx="3" fill="#fab005" />
      <rect x="38" y="46" width="15" height="7" rx="3" fill="#f06595" />
    </svg>
  );
}

const VIEWS: { key: View; label: string }[] = [
  { key: "browse", label: "空间浏览" },
  { key: "analysis", label: "空间分析" },
  { key: "changes", label: "空间变化" },
];

function CapacityBar() {
  const summary = useStore((s) => s.summary);
  const volume = useStore((s) => s.volume);
  const scanGen = useStore((s) => s.scanGen);
  const mode = useStore((s) => s.mode);
  const r = summary?.result;
  const isVolume = !!r && /^[A-Za-z]:\\$/.test(r.rootPath);
  const [top, setTop] = useState<NodeInfo[]>([]);
  useEffect(() => {
    if (!r || !isVolume) return setTop([]);
    api.children(r.rootId, 0, 4).then((c) => setTop(c.items.filter((x) => x.dir))).catch(() => {});
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [scanGen, isVolume]);

  const fromScan = !!summary?.total && (summary.state !== "idle" || !volume);
  const total = fromScan ? summary!.total : volume?.total ?? 0;
  const free = fromScan ? summary!.free : volume?.free ?? 0;
  const used = total - free;
  if (!total) return null;
  const accent = PALETTES[mode].accent;
  const segs: { label: string; v: number; c: string }[] = top.map((d, i) => ({ label: d.name, v: d.alloc, c: shade(accent, (mode === "dark" ? -0.16 : 0.2) * i) }));
  segs.push({ label: "其他已用", v: Math.max(0, used - segs.reduce((a, s) => a + s.v, 0)), c: mode === "dark" ? "#3A4150" : "#B9C0CE" });
  const tip = (
    <div style={{ display: "grid", gap: 2, fontSize: 12 }}>
      {segs.map((s) => (
        <div key={s.label} style={{ display: "flex", gap: 8, alignItems: "center" }}>
          <span className="dot" style={{ background: s.c }} />
          <span style={{ flex: 1 }}>{s.label}</span>
          <span className="num">{formatBytes(s.v)}</span>
        </div>
      ))}
      <div style={{ display: "flex", gap: 8 }}>
        <span className="dot" style={{ background: "transparent", border: "1px solid currentColor" }} />
        <span style={{ flex: 1 }}>可用</span>
        <span className="num">{formatBytes(free)}</span>
      </div>
    </div>
  );
  return (
    <Tooltip title={tip} placement="bottomRight" color={PALETTES[mode].surface} styles={{ container: { color: PALETTES[mode].text } }}>
      <div className="cap">
        <div className="cap-bar">
          {segs.map((s) => (
            <i key={s.label} style={{ width: `${Math.max(s.v > 0 ? 0.8 : 0, (s.v / total) * 100)}%`, background: s.c }} />
          ))}
        </div>
        <span className="cap-text num">
          <b>{formatBytes(used, 0)}</b> / {formatBytes(total)} · {formatPercent(used, total, 0)}
        </span>
      </div>
    </Tooltip>
  );
}

export function TopBar() {
  const summary = useStore((s) => s.summary);
  const linux = summary?.platform === "linux";
  const view = useStore((s) => s.view);
  const mode = useStore((s) => s.mode);
  const treemapRoot = useStore((s) => s.treemapRoot);
  const [volumes, setVolumes] = useState<Volume[]>([]);
  const [target, setTarget] = useState("");
  const [customPath, setCustomPath] = useState("");
  const scanning = summary?.state === "scanning";

  useEffect(() => {
    api.volumes().then((v) => {
      setVolumes(v);
      setTarget((t) => t || v.find((x) => x.type === "fixed")?.path || v[0]?.path || "");
    }).catch(() => {});
  }, []);
  useEffect(() => {
    const v = volumes.find((x) => x.path === target);
    setState({ volume: v ? { path: v.path, total: v.total, free: v.free } : undefined });
  }, [volumes, target]);

  const options = useMemo(
    () => [
      ...volumes.map((v) => ({
        value: v.path,
        label: (
          <span className="target-opt">
            <b>{v.letter}</b>
            <span>{v.label || (v.type === "remote" ? "网络驱动器" : v.type === "removable" ? "可移动磁盘" : "本地磁盘")}</span>
            <span className="t3">{v.fs}</span>
          </span>
        ),
        desc: `${formatBytes(v.free)} 可用 / ${formatBytes(v.total)}`,
      })),
      { value: "__dir__", label: <span className="target-opt"><FolderOpenOutlined /> 指定目录…</span>, desc: "扫描任意文件夹" },
    ],
    [volumes],
  );
  const scanPath = target === "__dir__" ? customPath.trim() : target;

  return (
    <header className="top">
      <div className="top-l">
        <div className="brand">
          <Logo />
          Fathom <small>{summary?.version?.replace(/\.0$/, "") ?? "0.2"}</small>
        </div>
        <span className="sep" />
        <Select
          className="target"
          value={target || undefined}
          onChange={setTarget}
          options={options}
          style={{ width: target === "__dir__" ? 132 : 190 }}
          popupMatchSelectWidth={300}
          disabled={scanning}
          variant="borderless"
          optionRender={(o) => (
            <div style={{ display: "flex", flexDirection: "column" }}>
              {o.data.label}
              <span className="t3" style={{ fontSize: 11 }}>{o.data.desc}</span>
            </div>
          )}
        />
        {target === "__dir__" && (
          <Input
            className="path-input"
            value={customPath}
            onChange={(e) => setCustomPath(e.target.value)}
            onPressEnter={() => scanPath && startScan(scanPath)}
            placeholder={linux ? "/home/用户名/目录" : "D:\\Projects"}
            style={{ width: 220 }}
            disabled={scanning}
          />
        )}
        <button className="btn primary" disabled={!scanPath || scanning} onClick={() => startScan(scanPath)}>
          {scanning ? "扫描中…" : "扫描"}
        </button>
      </div>

      <div className="seg" role="tablist">
        {VIEWS.map((v) => (
          <button key={v.key} role="tab" aria-selected={view === v.key} className={view === v.key ? "on" : ""} onClick={() => setState({ view: v.key })}>
            {v.label}
          </button>
        ))}
      </div>

      <div className="top-r">
        <CapacityBar />
        <span className="sep" />
        <Tooltip title={mode === "dark" ? "切换到浅色" : "切换到深色"}>
          <button className="icon-btn" onClick={() => setThemePref(mode === "dark" ? "light" : "dark")} aria-label="切换主题">
            {mode === "dark" ? <SunOutlined /> : <MoonOutlined />}
          </button>
        </Tooltip>
        <Dropdown
          disabled={!summary?.result}
          trigger={["click"]}
          menu={{
            items: [
              { key: "files", label: "导出当前目录的文件清单 (CSV)" },
              { key: "dirs", label: "导出当前目录的子目录汇总 (CSV)" },
            ],
            onClick: ({ key }) => exportCsv(treemapRoot ?? summary!.result!.rootId, key as "files" | "dirs"),
          }}
        >
          <button className="icon-btn" disabled={!summary?.result} aria-label="导出">
            <ExportOutlined />
          </button>
        </Dropdown>
      </div>
    </header>
  );
}
