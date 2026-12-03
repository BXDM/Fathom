// 右键菜单：资源管理器定位、复制路径、设为矩形树图根、导出 CSV。所有视图共用。
import { Dropdown, type MenuProps } from "antd";
import { createContext, useCallback, useContext, useState, type ReactNode } from "react";
import { api } from "../api";
import { copyPath, exportCsv, reveal, selectNode, setTreemapRoot } from "../state/actions";
import { useStore } from "../state/store";

export interface MenuTarget {
  id: number;
  dir: boolean;
  parent?: number;
}

type Open = (e: { clientX: number; clientY: number; preventDefault(): void }, t: MenuTarget) => void;
const Ctx = createContext<Open>(() => {});
export const useNodeMenu = () => useContext(Ctx);

export function NodeMenuProvider({ children }: { children: ReactNode }) {
  const [state, setState] = useState<{ x: number; y: number; t: MenuTarget } | null>(null);
  const canReveal = useStore((s) => s.summary?.platform !== "linux");
  const open = useCallback<Open>((e, t) => {
    e.preventDefault();
    setState({ x: e.clientX, y: e.clientY, t });
  }, []);

  const items: MenuProps["items"] = state
    ? [
        ...(canReveal ? [{ key: "reveal", label: "在资源管理器中显示" }] : []),
        { key: "copy", label: "复制完整路径" },
        { type: "divider" },
        ...(state.t.dir
          ? [
              { key: "root", label: "在矩形树图中打开" },
              { key: "csv-files", label: "导出该目录文件清单 (CSV)" },
              { key: "csv-dirs", label: "导出该目录子目录汇总 (CSV)" },
            ]
          : [{ key: "parent", label: "在矩形树图中打开所在目录" }]),
      ]
    : [];

  const onClick: MenuProps["onClick"] = async ({ key }) => {
    if (!state) return;
    const { id } = state.t;
    let parent = state.t.parent;
    if (key === "parent" && parent === undefined) parent = (await api.node(id).catch(() => null))?.parent;
    setState(null);
    if (key === "reveal") reveal(id);
    else if (key === "copy") copyPath(id);
    else if (key === "root") { setTreemapRoot(id); selectNode(id, "tree"); }
    else if (key === "parent" && parent !== undefined) { setTreemapRoot(parent); selectNode(id, "tree"); }
    else if (key === "csv-files") exportCsv(id, "files");
    else if (key === "csv-dirs") exportCsv(id, "dirs");
  };

  return (
    <Ctx.Provider value={open}>
      {children}
      <Dropdown
        open={!!state}
        onOpenChange={(o) => !o && setState(null)}
        menu={{ items, onClick }}
        trigger={["contextMenu"]}
        destroyOnHidden
      >
        <div style={{ position: "fixed", left: state?.x ?? 0, top: state?.y ?? 0, width: 1, height: 1, pointerEvents: "none" }} />
      </Dropdown>
    </Ctx.Provider>
  );
}
