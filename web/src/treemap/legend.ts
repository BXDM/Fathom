// Treemap 图例：桌面与手机共用。颜色与 Treemap 一致（同样降饱和）。
import { useEffect, useState } from "react";
import { api } from "../api";
import { KINDS, kindOf, type FileKind } from "../icons/fileTypes";
import { useStore } from "../state/store";
import { AGES, catColor, catDef, formatBytes } from "../theme/tokens";
import { dirHue, mute } from "./colors";

export interface LegendItem { key: string; label: string; color: string; value?: string; title?: string }

export function useLegend(root: number): LegendItem[] {
  const cm = useStore((s) => s.colorMode);
  const mode = useStore((s) => s.mode);
  const scanGen = useStore((s) => s.scanGen);
  const clsGen = useStore((s) => s.clsGen);
  const [items, setItems] = useState<LegendItem[]>([]);
  useEffect(() => {
    const ac = new AbortController();
    const m = (c: string) => mute(c, mode);
    if (cm === "age") {
      setItems(AGES.map((a) => ({ key: a.label, label: a.label, color: m(a[mode]) })));
    } else if (cm === "category") {
      api.analysis(root, ac.signal).then((an) =>
        setItems(an.cats.filter((c) => c.alloc > 0).sort((a, b) => b.alloc - a.alloc).map((c) => ({
          key: c.cat, label: catDef(c.cat).label, color: m(catColor(c.cat, mode)), value: formatBytes(c.alloc), title: catDef(c.cat).desc,
        }))),
      ).catch(() => {});
    } else if (cm === "ext") {
      // 按类型汇总当前目录下各扩展名的占用，只列出现过的类型
      api.types(root, 5000, ac.signal).then((r) => {
        const sum = new Map<FileKind, number>();
        for (const t of r.items) {
          const k = kindOf(t.ext).key;
          sum.set(k, (sum.get(k) ?? 0) + t.alloc);
        }
        setItems(KINDS.filter((k) => (sum.get(k.key) ?? 0) > 0).sort((a, b) => sum.get(b.key)! - sum.get(a.key)!).map((k) => ({
          key: k.key, label: k.label, color: m(k[mode]), value: formatBytes(sum.get(k.key)),
        })));
      }).catch(() => {});
    } else {
      api.children(root, 0, 10, ac.signal).then((r) =>
        setItems(r.items.map((n, i) => ({ key: String(n.id), label: n.name, color: m(dirHue(i)), value: formatBytes(n.alloc) }))),
      ).catch(() => {});
    }
    return () => ac.abort();
  }, [root, cm, mode, scanGen, clsGen]);
  return items;
}
