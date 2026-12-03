import { api, type Progress, type Summary } from "../api";
import { getState, setState, type State } from "./store";

type Notify = (kind: "info" | "warning" | "error" | "success", text: string) => void;
let notify: Notify = () => {};
export function setNotifier(n: Notify) {
  notify = n;
}

let lastSample: { t: number; items: number; bytes: number } | undefined;

function applySummary(s: Summary, extra: Partial<State> = {}) {
  setState((st) => {
    const patch: Partial<State> = { summary: s, ...extra };
    if (s.result && st.summary?.result?.rootId === undefined) patch.treemapRoot = s.result.rootId;
    return patch;
  });
}

export function connectEvents() {
  let es: EventSource | null = null;
  const open = () => {
    es = new EventSource(api.eventsUrl());
    es.addEventListener("state", (e) => {
      const s: Summary = JSON.parse((e as MessageEvent).data);
      const had = getState().summary?.result;
      applySummary(s);
      // 重连后结果有变化（例如页面刷新）：刷新所有视图
      if (s.result && (!had || had.nodes !== s.result.nodes || had.scanMs !== s.result.scanMs))
        setState((st) => ({ scanGen: st.scanGen + 1, treemapRoot: s.result!.rootId }));
    });
    es.addEventListener("scan-start", (e) => {
      const s: Summary = JSON.parse((e as MessageEvent).data);
      lastSample = undefined;
      setState({ summary: s, progress: undefined, samples: [] });
    });
    es.addEventListener("progress", (e) => {
      const p: Progress = JSON.parse((e as MessageEvent).data);
      const t = p.elapsedMs / 1000;
      setState((st) => {
        const samples = st.samples;
        let next = samples;
        if (p.phase === "scan") {
          if (lastSample && t - lastSample.t >= 0.09) {
            const dt = t - lastSample.t;
            next = [...samples, { t, rate: Math.max(0, (p.items - lastSample.items) / dt), mbps: Math.max(0, (p.bytes - lastSample.bytes) / dt / 1048576) }];
            lastSample = { t, items: p.items, bytes: p.bytes };
          } else if (!lastSample) {
            lastSample = { t, items: p.items, bytes: p.bytes };
            if (t > 0) next = [{ t: 0, rate: 0, mbps: 0 }, { t, rate: p.items / t, mbps: p.bytes / t / 1048576 }];
          }
        }
        return {
          progress: p,
          samples: next,
          summary: st.summary ? { ...st.summary, engine: p.engine || st.summary.engine, state: "scanning" } : st.summary,
        };
      });
    });
    es.addEventListener("done", (e) => {
      const s: Summary = JSON.parse((e as MessageEvent).data);
      setState((st) => ({
        summary: s,
        progress: undefined,
        scanGen: st.scanGen + 1,
        treemapRoot: s.result?.rootId,
        selected: undefined,
        selectedPath: undefined,
        analysisFilter: undefined,
      }));
      if (s.result) notify("success", `扫描完成：${s.result.files.toLocaleString()} 个文件，用时 ${(s.result.scanMs / 1000).toFixed(2)} 秒`);
    });
    es.addEventListener("scan-error", (e) => {
      const me = e as MessageEvent;
      if (!me.data) return; // 连接错误（EventSource 会自动重连）
      const d = JSON.parse(me.data);
      setState((st) => ({ progress: undefined, summary: st.summary ? { ...st.summary, state: d.cancelled ? "cancelled" : "error", error: d.message } : st.summary }));
      notify(d.cancelled ? "info" : "error", d.cancelled ? "扫描已取消" : `扫描失败：${d.message}`);
    });
    es.addEventListener("reclassified", () => setState((st) => ({ clsGen: st.clsGen + 1 })));
    es.addEventListener("notice", (e) => {
      const d = JSON.parse((e as MessageEvent).data);
      notify("warning", d.message);
    });
  };
  open();
  return () => es?.close();
}

export async function startScan(path: string) {
  try {
    await api.scan(path);
  } catch (e) {
    notify("error", (e as Error).message);
  }
}

export async function cancelScan() {
  await api.cancel().catch(() => {});
}

export async function selectNode(id: number | undefined, source: State["selectSource"]) {
  if (id === undefined || id < 0) {
    setState({ selected: undefined, selectedPath: undefined, selectSource: source });
    return;
  }
  setState({ selected: id, selectSource: source });
  try {
    const p = await api.path(id);
    if (getState().selected === id) setState({ selectedPath: p });
  } catch {
    /* 节点在新扫描中已不存在 */
  }
}

export function setTreemapRoot(id: number) {
  setState({ treemapRoot: id });
}

export function notifyMsg(kind: "info" | "warning" | "error" | "success", text: string) {
  notify(kind, text);
}

export async function reveal(id: number) {
  try {
    await api.reveal(id);
  } catch (e) {
    notify("error", (e as Error).message);
  }
}

export async function copyPath(id: number) {
  try {
    const p = await api.path(id);
    await navigator.clipboard.writeText(p.path);
    notify("success", "已复制路径");
  } catch (e) {
    notify("error", `复制失败：${(e as Error).message}`);
  }
}

export function exportCsv(root: number, kind: "files" | "dirs") {
  const a = document.createElement("a");
  a.href = api.exportUrl(root, kind);
  a.download = "";
  document.body.appendChild(a);
  a.click();
  a.remove();
}
