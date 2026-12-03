// SciChart 初始化：本地 wasm（禁用 CDN）、共享 WebGL 上下文（SciChartSurface.create）、统一主题。
// 只被懒加载的图表模块引用，不进入首屏包。
import {
  EUseWasm64,
  parseColorToUIntArgb,
  SciChartDefaults,
  SciChartJSLightTheme,
  SciChartJsNavyTheme,
  SciChartSurface,
  type IThemeProvider,
} from "scichart";
import { FONT_UI, type Palette } from "../theme/tokens";

let configured = false;
export function initSci() {
  if (configured) return;
  configured = true;
  SciChartSurface.configure({
    wasmUrl: "/scichart/scichart.wasm",
    wasmNoSimdUrl: "/scichart/scichart-nosimd.wasm",
  });
  // 个人非商业使用 Community 版：显式声明，跳过对本机 Licensing Wizard（localhost:24278）的探测
  SciChartSurface.UseCommunityLicense();
  SciChartDefaults.useWasm64 = EUseWasm64.Never;
  SciChartDefaults.performanceWarnings = false;
  SciChartDefaults.canvasFontFamily = FONT_UI;
}

export function sciTheme(p: Palette): IThemeProvider {
  const t: IThemeProvider = p.mode === "dark" ? new SciChartJsNavyTheme() : new SciChartJSLightTheme();
  Object.assign(t, {
    isLightBackground: p.mode === "light",
    sciChartBackground: "Transparent",
    loadingAnimationBackground: "Transparent",
    loadingAnimationForeground: p.accent,
    gridBackgroundBrush: "Transparent",
    gridBorderBrush: "Transparent",
    axisBandsFill: "Transparent",
    axisBorder: "Transparent",
    tickTextBrush: p.text2,
    majorGridLineBrush: p.line,
    minorGridLineBrush: "Transparent",
    labelForegroundBrush: p.text,
    labelBackgroundBrush: p.surface,
    labelBorderBrush: p.line,
    rolloverLineBrush: p.text3,
    cursorLineBrush: p.text3,
    legendBackgroundBrush: "Transparent",
    axisTitleColor: p.text2,
    chartTitleColor: p.text,
    mountainAreaBrush: p.accentSoft,
    mountainLineColor: p.accent,
    lineSeriesColor: p.accent,
    columnFillBrush: p.accent,
    columnLineColor: p.accent,
  });
  return t;
}

// 坐标轴文字：含中文的轴用 canvas 文字（WebGL 原生文字字体不含中文字形）
export function labelStyle(p: Palette, size = 11, canvasText = false) {
  return { fontSize: size, fontFamily: FONT_UI, color: p.text2, ...(canvasText ? { useNativeText: false } : {}) };
}

// 颜色字符串 → ARGB（带缓存，调色板回调每帧逐点调用）
const argbCache = new Map<string, number>();
export function toArgb(color: string): number {
  let v = argbCache.get(color);
  if (v === undefined) {
    let c = color;
    if (/^#[0-9a-f]{6}$/i.test(c)) {
      const n = parseInt(c.slice(1), 16);
      c = `rgba(${(n >> 16) & 255},${(n >> 8) & 255},${n & 255},1)`;
    }
    v = parseColorToUIntArgb(c);
    argbCache.set(color, v);
  }
  return v;
}
