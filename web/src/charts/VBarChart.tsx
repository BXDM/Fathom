// 纵向柱状图（SciChart）：文件年龄与大小分布共用。
// 柱、数值标签、可选折线（第二 Y 轴）由 SciChart 绘制；X 轴分类标签为 HTML（中文），按等分列与柱对齐。
import { useEffect, useRef, useState } from "react";
import {
  EAutoRange, EAxisAlignment, EFillPaletteMode, EllipsePointMarker, EStrokePaletteMode, FastColumnRenderableSeries,
  FastLineRenderableSeries, NumberRange, NumericAxis, SciChartSurface, Thickness, XyDataSeries,
  type DataLabelProvider, type DataLabelState, type IFillPaletteProvider, type IPointMetadata, type IStrokePaletteProvider,
} from "scichart";
import { ChartTooltip, type TooltipData } from "../components/ChartTooltip";
import { useStore } from "../state/store";
import { PALETTES } from "../theme/tokens";
import { sciTheme, toArgb } from "./sci";
import { useSurface } from "./useSurface";

export interface VBarItem {
  key: string;
  label: string;
  value: number;
  color: string;
  line?: number;
  tooltip: Omit<TooltipData, "x" | "y">;
}

interface Ctx {
  surface: SciChartSurface;
  xAxis: NumericAxis;
  bars: XyDataSeries;
  line?: XyDataSeries;
  delete(): void;
}

export default function VBarChart({
  items, format, selectedKey, onPick, withLine = false,
}: {
  items: VBarItem[];
  format: (v: number) => string;
  selectedKey?: string;
  onPick?: (it: VBarItem) => void;
  withLine?: boolean;
}) {
  const mode = useStore((s) => s.mode);
  const [tip, setTip] = useState<TooltipData | null>(null);
  const [hover, setHover] = useState(-1);
  const formatRef = useRef(format);
  formatRef.current = format;
  const itemsRef = useRef(items);
  itemsRef.current = items;

  const [ref, ctx] = useSurface<Ctx>("vbar", async (el) => {
    const p = PALETTES[mode];
    const { sciChartSurface: surface, wasmContext } = await SciChartSurface.create(el, {
      theme: sciTheme(p),
      padding: new Thickness(16, 0, 0, 0),
    });
    const hidden = { isVisible: false, drawMinorGridLines: false, drawMajorBands: false, drawMajorTickLines: false, drawMinorTickLines: false };
    const xAxis = new NumericAxis(wasmContext, { ...hidden, autoRange: EAutoRange.Never, drawMajorGridLines: false });
    const yAxis = new NumericAxis(wasmContext, { ...hidden, autoRange: EAutoRange.Always, growBy: new NumberRange(0, 0.16), axisAlignment: EAxisAlignment.Left, drawMajorGridLines: true, maxAutoTicks: 4 });
    surface.xAxes.add(xAxis);
    surface.yAxes.add(yAxis);
    const bars = new XyDataSeries(wasmContext, { isSorted: true, containsNaN: false });
    const pp: IFillPaletteProvider & IStrokePaletteProvider = {
      fillPaletteMode: EFillPaletteMode.SOLID,
      strokePaletteMode: EStrokePaletteMode.SOLID,
      onAttached: () => {},
      onDetached: () => {},
      overrideFillArgb: (_x, _y, _i, _o, md) => toArgb((md as IPointMetadata & { color: string }).color),
      overrideStrokeArgb: (_x, _y, _i, _o, md) => toArgb((md as IPointMetadata & { color: string }).color),
    };
    const col = new FastColumnRenderableSeries(wasmContext, {
      dataSeries: bars, dataPointWidth: 0.62, strokeThickness: 0, cornerRadius: 2, paletteProvider: pp,
      dataLabels: { style: { fontSize: 10.5, fontFamily: "Arial" }, color: p.text2 },
    });
    (col.dataLabelProvider as DataLabelProvider).getText = (st: DataLabelState) => (st.yVal() > 0 ? formatRef.current(st.yVal()) : "");
    surface.renderableSeries.add(col);
    let line: XyDataSeries | undefined;
    if (withLine) {
      const y2 = new NumericAxis(wasmContext, { ...hidden, id: "y2", autoRange: EAutoRange.Always, growBy: new NumberRange(0.05, 0.2), axisAlignment: EAxisAlignment.Right, drawMajorGridLines: false });
      surface.yAxes.add(y2);
      line = new XyDataSeries(wasmContext, { isSorted: true, containsNaN: false });
      surface.renderableSeries.add(new FastLineRenderableSeries(wasmContext, {
        dataSeries: line, yAxisId: "y2", stroke: p.text2, strokeThickness: 1.5,
        pointMarker: new EllipsePointMarker(wasmContext, { width: 6, height: 6, fill: p.surface, stroke: p.text2, strokeThickness: 1.5 }),
      }));
    }
    return { surface, xAxis, bars, line, delete: () => surface.delete() };
  }, [mode, withLine]);

  useEffect(() => {
    if (!ctx) return;
    ctx.bars.clear();
    ctx.bars.appendRange(items.map((_, i) => i), items.map((it) => it.value), items.map((it) => ({ isSelected: it.key === selectedKey, color: it.color })));
    if (ctx.line) {
      ctx.line.clear();
      ctx.line.appendRange(items.map((_, i) => i), items.map((it) => it.line ?? 0));
    }
    ctx.xAxis.visibleRange = new NumberRange(-0.5, Math.max(items.length, 1) - 0.5);
    ctx.surface.invalidateElement();
  }, [ctx, items, selectedKey]);

  const n = Math.max(items.length, 1);
  const colAt = (e: React.MouseEvent) => {
    const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    const i = Math.floor(((e.clientX - r.left) / r.width) * n);
    return i >= 0 && i < itemsRef.current.length ? i : -1;
  };
  const sel = items.findIndex((it) => it.key === selectedKey);
  return (
    <div className="vbar">
      <div
        className="vbar-plot"
        style={{ cursor: onPick ? "pointer" : "default" }}
        onMouseMove={(e) => {
          const i = colAt(e);
          setHover(i);
          const it = itemsRef.current[i];
          setTip(it ? { ...it.tooltip, x: e.clientX, y: e.clientY } : null);
        }}
        onMouseLeave={() => { setHover(-1); setTip(null); }}
        onClick={(e) => { const i = colAt(e); if (i >= 0 && onPick) onPick(itemsRef.current[i]); }}
      >
        {sel >= 0 && <div className="vbar-sel" style={{ left: `${(sel / n) * 100}%`, width: `${100 / n}%` }} />}
        {hover >= 0 && <div className="vbar-hover" style={{ left: `${(hover / n) * 100}%`, width: `${100 / n}%` }} />}
        <div ref={ref} style={{ position: "absolute", inset: 0 }} />
      </div>
      <div className="vbar-labels" style={{ gridTemplateColumns: `repeat(${n}, 1fr)` }}>
        {items.map((it) => <span key={it.key} className={it.key === selectedKey ? "sel" : ""} title={it.label}>{it.label}</span>)}
      </div>
      <ChartTooltip data={tip} />
    </div>
  );
}
