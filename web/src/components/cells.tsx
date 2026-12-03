// 公共小组件：文件/目录图标、用途标签、属性标记
import { FLAG_COMPRESSED, FLAG_LINK, FLAG_META, FLAG_REPARSE, FLAG_SPARSE } from "../api";
import { catColor, catDef, extColor, type Mode } from "../theme/tokens";

export function FolderIcon() {
  return (
    <svg className="ficon" viewBox="0 0 16 16" aria-hidden>
      <path d="M1.5 4.2c0-.7.5-1.2 1.2-1.2h3.4l1.4 1.5h5.8c.7 0 1.2.5 1.2 1.2v6.6c0 .7-.5 1.2-1.2 1.2H2.7c-.7 0-1.2-.5-1.2-1.2z" fill="#E8B54A" />
    </svg>
  );
}
export function FileIcon({ color }: { color: string }) {
  return (
    <svg className="ficon" viewBox="0 0 16 16" aria-hidden>
      <path d="M3.5 1.5h6l3 3v10h-9z" fill={color} opacity=".9" />
      <path d="M9.5 1.5v3h3" fill="none" stroke="#fff" strokeOpacity=".6" />
    </svg>
  );
}
export function NodeIcon({ dir, ext, mode }: { dir: boolean; ext?: string; mode: Mode }) {
  return dir ? <FolderIcon /> : <FileIcon color={extColor(ext || "", mode)} />;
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
