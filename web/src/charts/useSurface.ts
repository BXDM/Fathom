// 图表实例生命周期：挂载时创建（共享 WebGL 上下文），卸载或 deps（如主题）变化时 delete() 释放 wasm 资源后重建。
// - SciChart v6 对带坐标轴的 surface 调用 applyTheme 会抛异常，所以主题切换走重建。
// - 每次创建都使用独立的宿主子元素：StrictMode 的“挂载-卸载-挂载”或快速重建时，两次 create 可能并发，
//   若共用同一个 div，先完成的旧实例 delete() 会连带清掉新实例的画布。
import { useEffect, useRef, useState } from "react";
import { DEBUG_NO_SCI, DEBUG_OFF } from "../debugFlags";
import { initSci } from "./sci";

let hostSeq = 0;
export const liveSurfaces = { count: 0, created: 0 }; // 泄漏检查（控制台：window.__dsSurfaces）
(window as unknown as { __dsSurfaces: typeof liveSurfaces }).__dsSurfaces = liveSurfaces;

export function useSurface<S extends { delete(): void }>(name: string, create: (el: HTMLDivElement) => Promise<S>, deps: unknown[] = []) {
  const ref = useRef<HTMLDivElement>(null);
  const [surface, setSurface] = useState<S | null>(null);
  useEffect(() => {
    let disposed = false;
    let inst: S | null = null;
    const box = ref.current;
    if (!box || DEBUG_NO_SCI || DEBUG_OFF.includes(name)) return;
    if (getComputedStyle(box).position === "static") box.style.position = "relative";
    const host = document.createElement("div");
    // SciChart 以容器 id 识别 surface：同一 id 上创建新 surface 会自动删除旧的，所以每个容器都要有唯一 id
    host.id = `ds-chart-${++hostSeq}`;
    host.style.cssText = "position:absolute;inset:0";
    box.appendChild(host);
    initSci();
    create(host).then(
      (s) => {
        liveSurfaces.count++;
        liveSurfaces.created++;
        if (disposed) {
          s.delete();
          host.remove();
          liveSurfaces.count--;
          return;
        }
        inst = s;
        if (import.meta.env.DEV) ((window as unknown as { __dsList: Record<string, unknown> }).__dsList ??= {})[`${name}:${liveSurfaces.created}`] = s;
        setSurface(s);
      },
      (e) => {
        host.remove();
        console.error("[Fathom] chart init failed", e);
      },
    );
    return () => {
      disposed = true;
      if (inst) {
        inst.delete();
        host.remove();
        liveSurfaces.count--;
      }
      setSurface(null);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, deps);
  return [ref, surface] as const;
}
