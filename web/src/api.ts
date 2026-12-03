// 后端 API：令牌在启动时从 URL 移到 sessionStorage（URL 不再带令牌，避免出现在历史记录或第三方脚本读取的地址里）
export interface Volume {
  path: string;
  letter: string;
  label: string;
  fs: string;
  type: "fixed" | "removable" | "remote";
  total: number;
  free: number;
}

export interface ScanResult {
  rootId: number;
  rootPath: string;
  engine: string;
  scanMs: number;
  files: number;
  dirs: number;
  size: number;
  alloc: number;
  nodes: number;
  classifyMs?: number;
}

export interface Summary {
  version: string;
  elevated: boolean;
  platform?: "windows" | "linux";
  state: "idle" | "scanning" | "done" | "error" | "cancelled";
  target: string;
  engine: string;
  fs: string;
  error: string;
  notice: string;
  total: number;
  free: number;
  used: number;
  elapsedMs?: number;
  result?: ScanResult;
}

export interface Progress {
  phase: "scan" | "build";
  items: number;
  total: number;
  bytes: number;
  elapsedMs: number;
  engine: string;
}

export interface NodeInfo {
  id: number;
  name: string;
  dir: boolean;
  size: number;
  alloc: number;
  mtime: number;
  files?: number;
  dirs?: number;
  kids?: number;
  ext?: string;
  flags?: number;
  dirPath?: string;
  cat?: string;
}

export interface TreemapNode {
  id: number;
  name: string;
  alloc: number;
  size?: number;
  dir?: boolean;
  ext?: string;
  files?: number;
  kids?: TreemapNode[];
  more?: boolean;
  other?: number;
  cat?: string;
  age?: number;
}

export interface TypeStat {
  ext: string;
  size: number;
  alloc: number;
  count: number;
  kinds?: number;
}

export interface PathInfo {
  path: string;
  chain: { id: number; name: string; dir: boolean }[];
}

export interface Bucket { alloc: number; size: number; count: number }
export interface Analysis {
  root: number;
  files: number;
  alloc: number;
  cats: (Bucket & { cat: string })[];
  ages: Bucket[];
  sizes: Bucket[];
  topDirs: NodeInfo[];
  topFiles: NodeInfo[];
}

export type RuleKind = "dirName" | "pathPrefix" | "ext" | "nameGlob";
export interface RuleDef {
  id: string;
  name: string;
  kind: RuleKind;
  pattern: string;
  category: string;
  builtin: boolean;
  alloc?: number;
  files?: number;
  dirs?: number;
}
export interface Explain {
  id: number;
  cat: string;
  basis: "rule" | "inferred" | "none";
  rule?: RuleDef;
  atId?: number;
  atSelf?: boolean;
  atPath?: string;
}

export const FLAG_LINK = 2, FLAG_REPARSE = 4, FLAG_COMPRESSED = 8, FLAG_SPARSE = 16, FLAG_META = 32;

function initToken(): string {
  const u = new URL(location.href);
  const t = u.searchParams.get("t");
  if (t) {
    sessionStorage.setItem("ds.token", t);
    u.searchParams.delete("t");
    history.replaceState(null, "", u.pathname + u.search + u.hash);
    return t;
  }
  return sessionStorage.getItem("ds.token") ?? (import.meta.env.DEV ? "dev" : "");
}
export const token = initToken();

export class ApiError extends Error {
  constructor(public status: number, message: string) {
    super(message);
  }
}

async function call<T>(method: "GET" | "POST" | "PUT", path: string, params?: Record<string, string | number | boolean | undefined>, signal?: AbortSignal, body?: string): Promise<T> {
  const q = new URLSearchParams();
  if (params) for (const [k, v] of Object.entries(params)) if (v !== undefined && v !== "") q.set(k, String(v));
  const qs = q.toString();
  // 相对地址：Fathom 可能挂在反向代理的子路径下（例如 MKit 的 /fathom/）
  const res = await fetch(`api/${path}${qs ? "?" + qs : ""}`, {
    method,
    headers: { "X-Fathom-Token": token, ...(body ? { "Content-Type": "application/json" } : {}) },
    signal,
    body,
  });
  const out = await res.json().catch(() => ({}));
  if (!res.ok) throw new ApiError(res.status, out?.error ?? res.statusText);
  return out as T;
}

export const api = {
  summary: () => call<Summary>("GET", "summary"),
  volumes: () => call<Volume[]>("GET", "volumes"),
  scan: (path: string) => call<{ ok: boolean }>("POST", "scan", { path }),
  cancel: () => call<{ ok: boolean }>("POST", "cancel"),
  children: (id: number, offset = 0, limit = 500, signal?: AbortSignal) =>
    call<{ total: number; items: NodeInfo[] }>("GET", "children", { id, offset, limit }, signal),
  treemap: (root: number, maxNodes: number, signal?: AbortSignal) =>
    call<TreemapNode>("GET", "treemap", { root, maxNodes }, signal),
  files: (
    p: { root?: number; sort?: string; order?: "asc" | "desc"; ext?: string; minSize?: number; q?: string; kind?: "files" | "dirs"; cat?: string; age?: number; sizeBucket?: number; offset?: number; limit?: number },
    signal?: AbortSignal,
  ) => call<{ total: number; items: NodeInfo[] }>("GET", "files", p, signal),
  types: (root: number, limit = 200, signal?: AbortSignal) => call<{ total: number; items: TypeStat[] }>("GET", "types", { root, limit }, signal),
  path: (id: number) => call<PathInfo>("GET", "path", { id }),
  node: (id: number) => call<NodeInfo & { path: string; parent: number }>("GET", "node", { id }),
  analysis: (root: number, signal?: AbortSignal) => call<Analysis>("GET", "analysis", { root }, signal),
  explain: (id: number, signal?: AbortSignal) => call<Explain>("GET", "explain", { id }, signal),
  rules: () => call<{ ms: number; rules: RuleDef[] }>("GET", "rules"),
  saveRules: (custom: Omit<RuleDef, "builtin">[]) => call<{ ms: number; rules: RuleDef[] }>("PUT", "rules", undefined, undefined, JSON.stringify(custom)),
  previewRule: (r: Omit<RuleDef, "id" | "builtin">) =>
    call<{ alloc: number; files: number; dirs: number; ms: number }>("POST", "rules/preview", undefined, undefined, JSON.stringify(r)),
  reveal: (id: number) => call<{ ok: boolean }>("POST", "reveal", { id }),
  exportUrl: (root: number, kind: "files" | "dirs") =>
    `api/export.csv?${new URLSearchParams({ root: String(root), kind, t: token })}`,
  eventsUrl: () => `api/events?${new URLSearchParams({ t: token })}`,
};
