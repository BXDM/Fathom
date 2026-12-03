// Treemap 配色工具：Treemap 与图例共用（单独成模块，图例不必加载整个 Treemap）

// 目录着色：当前视图第一层的每个目录取一个色相，子孙沿用（越深越淡）
const DIR_HUES = ["#5B8DEF", "#3FB68B", "#E3A33B", "#D9677A", "#8E7CE0", "#3AA7C9", "#C98A4B", "#7FA650", "#C06BB3", "#6F86A6"];
export const dirHue = (i: number) => DIR_HUES[i % DIR_HUES.length];

// 降饱和：向同亮度的灰靠拢，避免大面积高亮蓝紫；图例与 Treemap 共用
const muted = new Map<string, string>();
export function mute(hex: string, mode: "light" | "dark"): string {
  const key = mode + hex;
  let out = muted.get(key);
  if (out) return out;
  const v = parseInt(hex.slice(1), 16);
  const rgb = [(v >> 16) & 255, (v >> 8) & 255, v & 255];
  const y = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
  const k = 0.36, dim = mode === "dark" ? 0.84 : 1;
  out = "#" + rgb.map((c) => Math.round(Math.min(255, (c + (y - c) * k) * dim)).toString(16).padStart(2, "0")).join("");
  muted.set(key, out);
  return out;
}
