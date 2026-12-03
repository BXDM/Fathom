// 扫描进度带：只在扫描期间显示；实时吞吐量图为 SciChart（懒加载）。
import { lazy, Suspense } from "react";
import { cancelScan } from "../state/actions";
import { useStore } from "../state/store";
import { formatBytes, formatCompact, formatCount, formatDuration } from "../theme/tokens";

const ScanPerformanceChart = lazy(() => import("../charts/ScanPerformanceChart"));

export function ScanStrip() {
  const summary = useStore((s) => s.summary);
  const progress = useStore((s) => s.progress);
  const samples = useStore((s) => s.samples);
  const mft = (progress?.engine || summary?.engine) === "NTFS/MFT";
  const building = progress?.phase === "build";
  const pct = progress?.total ? Math.min(100, (progress.items / progress.total) * 100) : undefined;
  const elapsed = progress?.elapsedMs ?? summary?.elapsedMs ?? 0;
  // 最近 8 个采样（约 0.8 秒）的平均速率，避免单个零增量采样造成跳变
  const recent = samples.slice(-8);
  const rate = recent.length ? recent.reduce((a, s) => a + s.rate, 0) / recent.length : 0;
  const eta = pct && pct > 3 && !building ? (elapsed * (100 - pct)) / pct : undefined;
  const title = building ? "正在建立索引与分类" : mft ? "正在读取 MFT" : progress ? "正在遍历目录" : "正在准备扫描";
  return (
    <div className="strip">
      <div className="strip-title">
        <b><span className="pulse" />{title}</b>
        <span className="t3 num ell" style={{ fontSize: 12 }}>
          {summary?.target} · {mft ? "NTFS/MFT 引擎" : summary?.engine ? "Generic 引擎" : "等待授权"} · 已用 {formatDuration(elapsed)}
        </span>
      </div>
      <div className="strip-prog">
        <div className={pct === undefined || building ? "prog indeterminate" : "prog"}>
          <i style={pct !== undefined && !building ? { width: `${pct}%` } : undefined} />
        </div>
        <div className="strip-meta num">
          {progress?.total ? (
            <span><b>{formatCount(progress.items)}</b> / {formatCount(progress.total)} 条记录</span>
          ) : (
            <span>已发现 <b>{formatCount(progress?.items ?? 0)}</b> 项</span>
          )}
          <span><b>{formatBytes(progress?.bytes ?? 0)}</b> {mft ? "已读取" : "已统计"}</span>
          {eta !== undefined && <span>预计剩余 <b>{formatDuration(eta)}</b></span>}
        </div>
      </div>
      <div style={{ height: 40, position: "relative" }}>
        <Suspense fallback={null}>{samples.length > 1 && <ScanPerformanceChart samples={samples} height={40} />}</Suspense>
      </div>
      <div style={{ display: "flex", alignItems: "center", gap: 14 }}>
        <div className="strip-rate">
          <div className="num">{formatCompact(rate)}</div>
          <div className="t3" style={{ fontSize: 11 }}>{mft ? "记录/秒" : "项/秒"}</div>
        </div>
        <button className="btn" onClick={cancelScan}>取消</button>
      </div>
    </div>
  );
}
