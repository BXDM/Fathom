// 所有图表共用的悬停提示：同一套排版、颜色块、单位格式。
import { useLayoutEffect, useRef, useState } from "react";

export interface TooltipData {
  x: number; // clientX
  y: number; // clientY
  title: string;
  subtitle?: string;
  color?: string;
  rows: { label: string; value: string; strong?: boolean }[];
  hint?: string;
}

export function ChartTooltip({ data }: { data: TooltipData | null }) {
  const ref = useRef<HTMLDivElement>(null);
  const [pos, setPos] = useState<{ left: number; top: number } | null>(null);
  useLayoutEffect(() => {
    if (!data || !ref.current) return setPos(null);
    const r = ref.current.getBoundingClientRect();
    const pad = 14;
    let left = data.x + pad, top = data.y + pad;
    if (left + r.width > innerWidth - 8) left = data.x - r.width - pad;
    if (top + r.height > innerHeight - 8) top = data.y - r.height - pad;
    setPos({ left: Math.max(8, left), top: Math.max(8, top) });
  }, [data]);
  if (!data) return null;
  return (
    <div ref={ref} className="ds-tooltip" style={pos ? { left: pos.left, top: pos.top } : { left: -9999, top: -9999 }}>
      <div className="ds-tooltip-title">
        {data.color && <span className="ds-swatch" style={{ background: data.color }} />}
        <span className="ell">{data.title}</span>
      </div>
      {data.subtitle && <div className="ds-tooltip-sub">{data.subtitle}</div>}
      <div className="ds-tooltip-rows">
        {data.rows.map((r) => (
          <div key={r.label} className="ds-tooltip-row">
            <span>{r.label}</span>
            <span className={r.strong ? "num strong" : "num"}>{r.value}</span>
          </div>
        ))}
      </div>
      {data.hint && <div className="ds-tooltip-hint">{data.hint}</div>}
    </div>
  );
}
