// 路径面包屑：空间浏览工具条与空间分析范围栏共用。链很长时折叠中间部分。
import { useEffect, useState } from "react";
import { api, type PathInfo } from "../api";
import { setTreemapRoot } from "../state/actions";
import { useStore } from "../state/store";

export function Crumbs({ root, flex = true }: { root: number; flex?: boolean }) {
  const scanGen = useStore((s) => s.scanGen);
  const [path, setPath] = useState<PathInfo | null>(null);
  useEffect(() => {
    api.path(root).then(setPath).catch(() => {});
  }, [root, scanGen]);
  if (!path) return <div className="crumbs" style={flex ? undefined : { flex: "none" }} />;
  const chain = path.chain;
  return (
    <div className="crumbs" style={flex ? undefined : { flex: "0 1 auto" }} title={path.path}>
      {chain.map((c, i) => {
        if (chain.length > 6 && i > 1 && i < chain.length - 3) return i === 2 ? <span key="…" className="crumb-sep">… ›</span> : null;
        const last = i === chain.length - 1;
        return (
          <span key={c.id} style={{ display: "contents" }}>
            {i > 0 && <span className="crumb-sep">›</span>}
            <button className={`crumb ${last ? "cur" : ""}`} onClick={() => !last && setTreemapRoot(c.id)} title={c.name}>{c.name}</button>
          </span>
        );
      })}
    </div>
  );
}

// Backspace 返回上一级（输入框内除外）
export function useBackspaceUp(root: number | undefined) {
  useEffect(() => {
    const onKey = async (e: KeyboardEvent) => {
      if (e.key !== "Backspace" || root === undefined || (e.target as HTMLElement).closest("input,textarea,[contenteditable]")) return;
      const p = await api.path(root).catch(() => null);
      if (p && p.chain.length > 1) setTreemapRoot(p.chain[p.chain.length - 2].id);
    };
    addEventListener("keydown", onKey);
    return () => removeEventListener("keydown", onKey);
  }, [root]);
}
