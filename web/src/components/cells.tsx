// 公共小组件：文件/目录图标、用途标签、属性标记
import { FLAG_COMPRESSED, FLAG_LINK, FLAG_META, FLAG_REPARSE, FLAG_SPARSE } from "../api";
import { kindOf, tagOf } from "../icons/fileTypes";
import { useStore } from "../state/store";
import { catColor, catDef, type Mode } from "../theme/tokens";

// 文件图标：纸张 + 折角 + 类型图形 + 彩色后缀标签（真实后缀，≤4 字符）。同系列文件夹图标层级更“实”。
const PAPER = {
  light: { paper: "#FFFFFF", fold: "#E6EAF0", line: "#CDD3DD" },
  dark: { paper: "#2A2F3A", fold: "#373D4A", line: "#434A59" },
};
export function FileTypeIcon({ ext, mode }: { ext?: string; mode?: Mode }) {
  const sm = useStore((s) => s.mode);
  const m = mode ?? sm;
  const k = kindOf(ext), c = k[m], pp = PAPER[m], tag = tagOf(ext);
  return (
    <svg className="ficon" viewBox="0 0 32 40" aria-hidden>
      <path d="M5 1.5h15.5L29 10v26.5a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-33a2 2 0 0 1 2-2z" fill={pp.paper} stroke={pp.line} />
      <path d="M20.5 1.5V8a2 2 0 0 0 2 2H29" fill={pp.fold} stroke={pp.line} strokeLinejoin="round" />
      {k.glyph && <path d={k.glyph} fill={c} fillRule="evenodd" transform="translate(6.5 3) scale(.8)" />}
      <rect x="0.5" y="23.5" width="25" height="11" rx="2" fill={c} />
      <text x="13" y="31.6" textAnchor="middle" fontSize={tag.length > 3 ? 6.2 : 7.4} fontWeight="700" fill="#fff" fontFamily="system-ui, sans-serif" letterSpacing=".2">
        {tag}
      </text>
    </svg>
  );
}
export function FolderIcon({ mode }: { name?: string; mode?: Mode }) {
  const sm = useStore((s) => s.mode);
  const m = mode ?? sm;
  return (
    <svg className="ficon" viewBox="0 0 32 40" aria-hidden>
      <path d="M2 11.5A2.5 2.5 0 0 1 4.5 9h8.2l3 3h11.8a2.5 2.5 0 0 1 2.5 2.5v17a2.5 2.5 0 0 1-2.5 2.5h-23A2.5 2.5 0 0 1 2 31.5z" fill={m === "dark" ? "#B7832A" : "#E3A332"} />
      <path d="M2 17a2.5 2.5 0 0 1 2.5-2.5h23A2.5 2.5 0 0 1 30 17v14.5a2.5 2.5 0 0 1-2.5 2.5h-23A2.5 2.5 0 0 1 2 31.5z" fill={m === "dark" ? "#D9A646" : "#F5C451"} />
    </svg>
  );
}
export function NodeIcon({ dir, ext, mode }: { dir: boolean; ext?: string; name?: string; mode?: Mode }) {
  return dir ? <FolderIcon mode={mode} /> : <FileTypeIcon ext={ext} mode={mode} />;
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
