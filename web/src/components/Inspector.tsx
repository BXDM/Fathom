// 检查器（右栏）：选中项的容量、属性，以及“用途与分类依据”（规则、命中位置）和常用操作。
import { AppstoreOutlined, CopyOutlined, DownloadOutlined, FolderOpenOutlined } from "@ant-design/icons";
import { useEffect, useState } from "react";
import { api, type Explain, type NodeInfo } from "../api";
import { copyPath, exportCsv, reveal, selectNode, setTreemapRoot } from "../state/actions";
import { setState, useStore } from "../state/store";
import { catColor, catDef, extLabel, formatBytes, formatCount, formatPercent, formatTime, KIND_LABEL } from "../theme/tokens";
import { flagTags, NodeIcon } from "./cells";

type Detail = NodeInfo & { path: string; parent: number };

export function Inspector() {
  const selected = useStore((s) => s.selected);
  const treemapRoot = useStore((s) => s.treemapRoot);
  const result = useStore((s) => s.summary?.result);
  const canReveal = useStore((s) => s.summary?.platform !== "linux");
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const mode = useStore((s) => s.mode);
  const id = selected ?? treemapRoot ?? result?.rootId;
  const [d, setD] = useState<{ n: Detail; parent?: NodeInfo; ex?: Explain; total: number } | null>(null);

  useEffect(() => {
    if (id === undefined || !result) return setD(null);
    const ac = new AbortController();
    (async () => {
      try {
        const n = await api.node(id);
        const [parent, ex, root] = await Promise.all([
          n.parent >= 0 ? api.node(n.parent) : Promise.resolve(undefined),
          api.explain(id, ac.signal),
          api.node(result.rootId),
        ]);
        if (!ac.signal.aborted) setD({ n, parent, ex, total: root.alloc });
      } catch { /* 节点已不存在 */ }
    })();
    return () => ac.abort();
  }, [id, result, scanGen, clsGen]);

  if (!result) return (
    <aside className="pane insp">
      <div className="pane-head"><span className="pane-title">检查器</span></div>
      <div className="insp-empty">扫描后，单击目录树、Treemap 或列表中的任意一项，这里会显示它的容量、用途以及<b>为什么被归为这个用途</b>。</div>
    </aside>
  );
  if (!d) return <aside className="pane insp"><div className="pane-head"><span className="pane-title">检查器</span></div></aside>;

  const { n, parent, ex, total } = d;
  const cat = catDef(ex?.cat ?? n.cat);
  const color = catColor(cat.key, mode);
  const share = parent ? n.alloc / Math.max(parent.alloc, 1) : 1;
  const tags = flagTags(n.flags);
  const adjust = () => {
    // 带着当前对象的名称/扩展名打开规则抽屉，便于新增覆盖规则
    const draft = n.dir ? { kind: "dirName" as const, pattern: n.name } : n.ext ? { kind: "ext" as const, pattern: n.ext } : { kind: "nameGlob" as const, pattern: n.name };
    setState({ rulesOpen: true, rulesDraft: draft });
  };

  return (
    <aside className="pane insp">
      <div className="pane-head"><span className="pane-title">检查器</span><span className="pane-sub">{n.dir ? "目录" : "文件"}</span></div>
      <div className="insp-body">
        <div>
          <div className="insp-name"><NodeIcon dir={n.dir} ext={n.ext} name={n.name} mode={mode} /><span>{n.name}</span></div>
          <div className="insp-path">{n.path}</div>
        </div>
        <div>
          <div className="big num">{formatBytes(n.alloc)}</div>
          <div className="t3 num" style={{ fontSize: 12 }}>
            实际占用{parent ? ` · 占上级目录 ${formatPercent(n.alloc, parent.alloc)}` : ""} · 占扫描范围 {formatPercent(n.alloc, total)}
          </div>
          <div className="share-bar"><i style={{ width: `${Math.max(1, share * 100)}%`, background: color }} /></div>
        </div>
        <dl className="kv num">
          <dt>逻辑大小</dt><dd>{formatBytes(n.size)}</dd>
          {n.dir ? (<><dt>包含</dt><dd>{formatCount(n.files)} 个文件 · {formatCount(n.dirs)} 个目录</dd></>) : (<><dt>类型</dt><dd>{extLabel(n.ext)}</dd></>)}
          <dt>修改时间</dt><dd>{formatTime(n.mtime)}</dd>
          {tags.length > 0 && (<><dt>属性</dt><dd className="t2">{tags.join(" · ")}</dd></>)}
        </dl>
        <div>
          <div className="sec-title"><span>用途与分类依据</span><button className="link" onClick={adjust}>调整规则</button></div>
          <div className="why" style={{ ["--cat" as string]: color }}>
            <div className="catline"><span className="dot" style={{ background: color }} />{cat.label}</div>
            {ex?.basis === "rule" && ex.rule && (
              <>
                <div className="rule">命中规则「{ex.rule.name}」<span className="t3">（{ex.rule.builtin ? "内置" : "自定义"} · {KIND_LABEL[ex.rule.kind]}）</span></div>
                <div className="rule">模式 <code>{ex.rule.pattern}</code></div>
                <div className="rule">
                  命中位置{" "}
                  {ex.atSelf ? <code>自身</code> : (
                    <code style={{ cursor: "pointer" }} title="定位到命中规则的目录" onClick={() => ex.atId !== undefined && selectNode(ex.atId, "inspector")}>{ex.atPath}</code>
                  )}
                </div>
              </>
            )}
            {ex?.basis === "inferred" && <div className="rule">目录本身没有规则命中，按其内容中占比最大的用途显示。</div>}
            {ex?.basis === "none" && <div className="rule">没有规则命中，归为未分类。未分类不代表可以删除。</div>}
          </div>
        </div>
        <div className="actions">
          {canReveal && <button className="action" onClick={() => reveal(n.id)}><FolderOpenOutlined />在资源管理器中显示</button>}
          <button className="action" onClick={() => copyPath(n.id)}><CopyOutlined />复制完整路径</button>
          {n.dir ? (
            <>
              <button className="action" onClick={() => setTreemapRoot(n.id)}><AppstoreOutlined />在 Treemap 中打开</button>
              <button className="action" onClick={() => exportCsv(n.id, "files")}><DownloadOutlined />导出此目录清单 (CSV)</button>
            </>
          ) : (
            parent && <button className="action" onClick={() => setTreemapRoot(parent.id)}><AppstoreOutlined />在 Treemap 中打开所在目录</button>
          )}
        </div>
      </div>
    </aside>
  );
}
