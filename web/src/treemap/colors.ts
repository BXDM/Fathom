// Treemap 配色工具：Treemap 与图例共用（单独成模块，图例不必加载整个 Treemap）

// 目录着色：当前视图第一层的每个目录取一个色相，子孙沿用（越深越淡）
const DIR_HUES = ["#5B8DEF", "#3FB68B", "#E3A33B", "#D9677A", "#8E7CE0", "#3AA7C9", "#C98A4B", "#7FA650", "#C06BB3", "#6F86A6"];
export const dirHue = (i: number) => DIR_HUES[i % DIR_HUES.length];
