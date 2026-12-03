// 公共小组件：文件/目录图标、用途标签、属性标记
import { FLAG_COMPRESSED, FLAG_LINK, FLAG_META, FLAG_REPARSE, FLAG_SPARSE } from "../api";
import { folderIconUrl, nodeIconUrl } from "../icons/fileIcons";
import { catColor, catDef, type Mode } from "../theme/tokens";

export function FolderIcon({ name }: { name?: string }) {
  return <img className="ficon" src={folderIconUrl(name)} alt="" draggable={false} />;
}
export function NodeIcon({ dir, ext, name }: { dir: boolean; ext?: string; name?: string; mode?: Mode }) {
  return <img className="ficon" src={nodeIconUrl(dir, ext, name)} alt="" draggable={false} />;
}

export function CatChip({ cat, mode }: { cat?: string; mode: Mode }) {
  if (!cat) return null;
  return (
    <span className="chip" title={catDef(cat).desc}>
      <span className="dot" style={{ background: catColor(cat, mode) }} />
      <span className="ell">{catDef(cat).label}</span>
    </span>
  );
}

export function flagTags(flags?: number): string[] {
  if (!flags) return [];
  const t: string[] = [];
  if (flags & FLAG_LINK) t.push("硬链接");
  if (flags & FLAG_REPARSE) t.push("重解析点");
  if (flags & FLAG_COMPRESSED) t.push("压缩");
  if (flags & FLAG_SPARSE) t.push("稀疏");
  if (flags & FLAG_META) t.push("系统元文件");
  return t;
}
export function Flags({ flags }: { flags?: number }) {
  const tags = flagTags(flags);
  if (!tags.length) return null;
  return (
    <>
      {tags.map((t) => (
        <span key={t} className="flag" title={t === "硬链接" ? "容量只在首个链接处计算一次" : undefined}>{t}</span>
      ))}
    </>
  );
}
