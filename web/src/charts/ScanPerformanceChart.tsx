// 实时扫描吞吐量（SciChart 面积图）：每 100ms 一个采样，数据来自 SSE 进度事件
import { useEffect, useRef } from "react";
import {
  EAutoRange,
  FastMountainRenderableSeries,
  NumberRange,
  NumericAxis,
  SciChartSurface,
  XyDataSeries,
  Thickness,
  EAxisAlignment,
} from "scichart";
import { useStore, type Sample } from "../state/store";
import { PALETTES, withAlpha } from "../theme/tokens";
import { sciTheme } from "./sci";
import { useSurface } from "./useSurface";

interface Ctx {
  surface: SciChartSurface;
  data: XyDataSeries;
  series: FastMountainRenderableSeries;
  delete(): void;
}

export default function ScanPerformanceChart({ samples, height }: { samples: Sample[]; height: number }) {
  const mode = useStore((s) => s.mode);
  const appended = useRef(0);

  const [ref, ctx] = useSurface<Ctx>("perf", async (el) => {
    const p = PALETTES[mode];
    const { sciChartSurface: surface, wasmContext } = await SciChartSurface.create(el, {
      theme: sciTheme(p),
      padding: new Thickness(2, 0, 0, 0),
    });
    const axisOpts = {
      isVisible: false,
      drawMajorGridLines: false,
      drawMinorGridLines: false,
      drawMajorBands: false,
    };
    surface.xAxes.add(new NumericAxis(wasmContext, { ...axisOpts, autoRange: EAutoRange.Always }));
    surface.yAxes.add(
      new NumericAxis(wasmContext, { ...axisOpts, autoRange: EAutoRange.Always, growBy: new NumberRange(0, 0.15), axisAlignment: EAxisAlignment.Right }),
    );
    const data = new XyDataSeries(wasmContext, { isSorted: true, containsNaN: false, fifoCapacity: 3000 });
    const series = new FastMountainRenderableSeries(wasmContext, {
      dataSeries: data,
      stroke: p.accent,
      strokeThickness: 1.5,
      fillLinearGradient: {
        startPoint: { x: 0, y: 0 } as never,
        endPoint: { x: 0, y: 1 } as never,
        gradientStops: [
          { color: withAlpha(p.accent, 0.42), offset: 0 },
          { color: withAlpha(p.accent, 0.02), offset: 1 },
        ],
      },
      zeroLineY: 0,
    } as never);
    surface.renderableSeries.add(series);
    appended.current = 0; // 新实例（含主题切换重建）从头追加
    return { surface, data, series, delete: () => surface.delete() };
  }, [mode]);

  // 增量追加；新扫描（采样被清空）时重置
  useEffect(() => {
    if (!ctx) return;
    if (samples.length < appended.current) {
      ctx.data.clear();
      appended.current = 0;
    }
    if (samples.length > appended.current) {
      const add = samples.slice(appended.current);
      ctx.data.appendRange(add.map((s) => s.t), add.map((s) => s.rate));
      appended.current = samples.length;
    }
  }, [ctx, samples]);

  return <div ref={ref} style={{ width: "100%", height }} />;
}
