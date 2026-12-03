// 极简全局状态（useSyncExternalStore），避免额外依赖。
import { useSyncExternalStore } from "react";
import type { PathInfo, Progress, Summary } from "../api";
import type { Mode } from "../theme/tokens";

export type ThemePref = "system" | "light" | "dark";
export type View = "browse" | "analysis" | "changes";
export type ColorMode = "category" | "ext" | "dir" | "age";
export type ListTab = "contents" | "largest" | "search";

export interface Sample {
  t: number;    // 秒
  rate: number; // 条/秒
  mbps: number; // MB/秒
}

// 分析视图的筛选条件（单击图表的某一项）
export type AnalysisFilter = { kind: "cat"; value: string } | { kind: "age"; value: number } | { kind: "size"; value: number };

export interface State {
  themePref: ThemePref;
  mode: Mode;
  view: View;
  colorMode: ColorMode;
  summary?: Summary;
  progress?: Progress;
  samples: Sample[];
  scanGen: number;     // 每次扫描完成 +1
  clsGen: number;      // 每次重新分类 +1
  selected?: number;
  selectedPath?: PathInfo;
  selectSource?: "tree" | "treemap" | "list" | "inspector" | "analysis";
  treemapRoot?: number;
  listTab: ListTab;
  analysisFilter?: AnalysisFilter;
  rulesOpen: boolean;
  rulesDraft?: { kind: "dirName" | "pathPrefix" | "ext" | "nameGlob"; pattern: string }; // 从检查器“调整规则”带入
  volume?: { path: string; total: number; free: number };
}

const prefersDark = () => matchMedia("(prefers-color-scheme: dark)").matches;
const initialPref = (localStorage.getItem("ds.theme") as ThemePref) || "system";
const initialColor = (localStorage.getItem("ds.color") as ColorMode) || "category";

let state: State = {
  themePref: initialPref,
  mode: initialPref === "dark" || (initialPref === "system" && prefersDark()) ? "dark" : "light",
  view: "browse",
  colorMode: initialColor,
  samples: [],
  scanGen: 0,
  clsGen: 0,
  listTab: "contents",
  rulesOpen: false,
};

const listeners = new Set<() => void>();
export const getState = () => state;
export function setState(patch: Partial<State> | ((s: State) => Partial<State>)) {
  const p = typeof patch === "function" ? patch(state) : patch;
  state = { ...state, ...p };
  listeners.forEach((l) => l());
}
function subscribe(l: () => void) {
  listeners.add(l);
  return () => listeners.delete(l);
}
export function useStore<T>(sel: (s: State) => T): T {
  return useSyncExternalStore(subscribe, () => sel(state));
}

export function setThemePref(p: ThemePref) {
  localStorage.setItem("ds.theme", p);
  const mode: Mode = p === "dark" || (p === "system" && prefersDark()) ? "dark" : "light";
  document.documentElement.dataset.theme = mode;
  setState({ themePref: p, mode });
}
export function setColorMode(c: ColorMode) {
  localStorage.setItem("ds.color", c);
  setState({ colorMode: c });
}
matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => {
  if (state.themePref === "system") setThemePref("system");
});
