// 底部状态栏：文件数、目录数、扫描耗时、扫描引擎、选中路径。
import { useStore } from "../state/store";
import { formatCount, formatDuration } from "../theme/tokens";

export function StatusBar() {
  const summary = useStore((s) => s.summary);
  const selectedPath = useStore((s) => s.selectedPath);
  const r = summary?.result;
  const state = summary?.state ?? "idle";
  const label =
    state === "scanning" ? "扫描中" : state === "error" ? `扫描失败：${summary?.error}` : state === "cancelled" ? "已取消" : r ? "就绪" : "就绪 · 本地扫描，数据不离开本机";
  const engine = r?.engine ?? summary?.engine;
  return (
    <footer className="status">
      <span className={`led ${r && state !== "scanning" && state !== "error" ? "done" : state}`} />
      <span className="ell" style={{ flex: "none", maxWidth: 360 }}>{label}</span>
      {r && (
        <>
          <span className="st num"><b>{formatCount(r.files)}</b> 文件</span>
          <span className="st num"><b>{formatCount(r.dirs)}</b> 目录</span>
          <span className="st num">扫描 <b>{formatDuration(r.scanMs)}</b></span>
          {r.classifyMs !== undefined && <span className="st num t3">分类 {formatDuration(r.classifyMs)}</span>}
        </>
      )}
      <span className="path mono ell" title={selectedPath?.path}>{selectedPath?.path}</span>
      <span className="eng">
        {engine === "NTFS/MFT" ? "NTFS / MFT 引擎" : engine === "Generic" ? (summary?.platform === "linux" ? "Generic 引擎（Linux）" : "Generic 引擎（Win32）") : "Fathom"}
        {summary?.elevated === false && engine === "NTFS/MFT" ? " · 管理员授权仅用于扫描进程" : ""}
      </span>
    </footer>
  );
}
