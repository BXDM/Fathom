// 横向条形图（SciChart）：FileTypeChart 与 DirectoryRankChart 共用。
// 柱子与数值标签由 SciChart（WebGL）绘制；分类标签是 HTML 列（WebGL 原生文字不含中文字形），
// 两者按相同的等分行高对齐。颜色来自统一映射，选中项统一用选中色描边，悬停用共享 Tooltip。
import { useEffect, useMemo, useRef, useState } from "react";
import {
  EAxisAlignment,
  EAutoRange,
  EFillPaletteMode,
  EStrokePaletteMode,
  FastColumnRenderableSeries,
  NumberRange,
  NumericAxis,
  SciChartSurface,
  Thickness,
  XyDataSeries,
  type DataLabelProvider,
  type DataLabelState,
  type IFillPaletteProvider,
  type IPointMetadata,
  type IStrokePaletteProvider,
} from "scichart";
import { ChartTooltip, type TooltipData } from "../components/ChartTooltip";
import { useStore } from "../state/store";
import { formatBytes, PALETTES } from "../theme/tokens";
import { sciTheme, toArgb } from "./sci";
import { useSurface } from "./useSurface";

export interface BarItem {
  key: string;
  label: string;
  value: number;
  color: string;
  tooltip: Omit<TooltipData, "x" | "y">;
  extra?: string; // 右侧附加列（如百分比）
}

interface Meta extends IPointMetadata {
  isSelected: boolean;
  color: string;
}

interface Ctx {
  surface: SciChartSurface;
  xAxis: NumericAxis;
  series: FastColumnRenderableSeries;
  data: XyDataSeries;
  palette: { selectColor: number };
  delete(): void;
}

export default function HBarChart({
  items,
  selectedKey,
  onPick,
  height,
  labelWidth = 116,
  extraWidth = 0,
  valueLabels = true,
}: {
  items: BarItem[];
  selectedKey?: string;
  onPick?: (item: BarItem) => void;
  height: number;
  labelWidth?: number;
  extraWidth?: number;
  valueLabels?: boolean;
}) {
  const mode = useStore((s) => s.mode);
  const [tip, setTip] = useState<TooltipData | null>(null);
  const [hover, setHover] = useState(-1);
  const itemsRef = useRef(items);
  itemsRef.current = items;

  const [ref, ctx] = useSurface<Ctx>("bar", async (el) => {
    const p = PALETTES[mode];
    const { sciChartSurface: surface, wasmContext } = await SciChartSurface.create(el, {
      theme: sciTheme(p),
      padding: new Thickness(0, 4, 0, 0),
    });
    // 竖向分类轴（隐藏，标签由 HTML 列绘制）
    const xAxis = new NumericAxis(wasmContext, {
      axisAlignment: EAxisAlignment.Left,
      isVisible: false,
      autoRange: EAutoRange.Never,
      drawMajorGridLines: false,
      drawMinorGridLines: false,
      drawMajorBands: false,
    });
    const yAxis = new NumericAxis(wasmContext, {
      axisAlignment: EAxisAlignment.Bottom,
      flippedCoordinates: true,
      isVisible: false,
      autoRange: EAutoRange.Always,
      growBy: new NumberRange(0, 0.28), // 右侧留出数值标签空间
      drawMajorGridLines: false,
      drawMinorGridLines: false,
      drawMajorBands: false,
    });
    surface.xAxes.add(xAxis);
    surface.yAxes.add(yAxis);
    const data = new XyDataSeries(wasmContext, { containsNaN: false, isSorted: true });
    const palette = { selectColor: toArgb(p.text) };
    const pp: IFillPaletteProvider & IStrokePaletteProvider = {
      fillPaletteMode: EFillPaletteMode.SOLID,
      strokePaletteMode: EStrokePaletteMode.SOLID,
      onAttached: () => {},
      onDetached: () => {},
      overrideFillArgb: (_x, _y, _i, _o, md) => toArgb((md as Meta).color),
      overrideStrokeArgb: (_x, _y, _i, _o, md) =>
        (md as Meta).isSelected ? palette.selectColor : toArgb((md as Meta).color),
    };
    const series = new FastColumnRenderableSeries(wasmContext, {
      dataSeries: data,
      dataPointWidth: 0.66,
      strokeThickness: 0,
      paletteProvider: pp,
      cornerRadius: 2,
      ...(valueLabels ? { dataLabels: { style: { fontSize: 10.5, fontFamily: "Arial" }, color: p.text2 } } : {}),
    });
    if (valueLabels) (series.dataLabelProvider as DataLabelProvider).getText = (st: DataLabelState) => formatBytes(st.yVal(), 1);
    surface.renderableSeries.add(series);
    return { surface, xAxis, series, data, palette, delete: () => surface.delete() };
  }, [mode]);

  // 数据与选中态
  useEffect(() => {
    if (!ctx) return;
    ctx.data.clear();
    ctx.data.appendRange(
      items.map((_, i) => i),
      items.map((it) => it.value),
      items.map((it) => ({ isSelected: it.key === selectedKey, color: it.color }) as Meta),
    );
    ctx.xAxis.visibleRange = new NumberRange(-0.5, Math.max(items.length, 1) - 0.5);
    ctx.surface.invalidateElement();
  }, [ctx, items, selectedKey]);

  const rowH = height / Math.max(items.length, 1);
  const rowAt = (e: React.MouseEvent) => {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    const i = Math.floor((e.clientY - r.top) / rowH);
    return i >= 0 && i < itemsRef.current.length ? i : -1;
  };
  const style = useMemo(() => ({ height, gridTemplateColumns: `${labelWidth}px 1fr${extraWidth ? ` ${extraWidth}px` : ""}` }), [height, labelWidth, extraWidth]);

  return (
    <div
      className={`hbar ${onPick ? "clickable" : ""}`}
      style={style}
      onMouseMove={(e) => {
        const i = rowAt(e);
        setHover(i);
        const it = itemsRef.current[i];
        setTip(it ? { ...it.tooltip, x: e.clientX, y: e.clientY } : null);
      }}
      onMouseLeave={() => {
        setHover(-1);
        setTip(null);
      }}
      onClick={(e) => {
        const i = rowAt(e);
        if (i >= 0 && onPick) onPick(itemsRef.current[i]);
      }}
    >
      <div className="hbar-labels">
        {items.map((it, i) => (
          <div
            key={it.key}
            className={`hbar-label ${it.key === selectedKey ? "selected" : ""} ${i === hover ? "hover" : ""}`}
            style={{ height: rowH }}
            title={it.label}
          >
            <span className="dot" style={{ background: it.color }} />
            <span className="ell">{it.label}</span>
          </div>
        ))}
      </div>
      <div className="hbar-plot">
        {items.findIndex((it) => it.key === selectedKey) >= 0 && (
          <div className="hbar-sel" style={{ top: items.findIndex((it) => it.key === selectedKey) * rowH, height: rowH }} />
        )}
        {hover >= 0 && <div className="hbar-hover" style={{ top: hover * rowH, height: rowH }} />}
        <div ref={ref} style={{ width: "100%", height }} />
      </div>
      {extraWidth > 0 && (
        <div className="hbar-pct num">
          {items.map((it) => <span key={it.key} style={{ height: rowH }}>{it.extra}</span>)}
        </div>
      )}
      <ChartTooltip data={tip} />
    </div>
  );
}
