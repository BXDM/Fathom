// 统一设计令牌（来源：design/prototype.html）。antd 主题、CSS 变量、SciChart 主题、Treemap、表格都从这里取值。
export type Mode = "light" | "dark";

export const FONT_UI = '"Segoe UI Variable Text", "Segoe UI", "Microsoft YaHei UI", "PingFang SC", system-ui, sans-serif';
export const FONT_MONO = '"Cascadia Mono", "Cascadia Code", Consolas, "Microsoft YaHei UI", monospace';

export interface Palette {
  mode: Mode;
  bg: string;
  surface: string;      // 主工作区
  surface2: string;     // 侧栏、表头
  surface3: string;     // 输入框、分段控件底
  line: string;         // 1px 分隔线
  line2: string;
  text: string;
  text2: string;
  text3: string;
  accent: string;
  accentSoft: string;
  accentLine: string;
  hover: string;
  tmGap: string;        // Treemap 块间缝隙
  ok: string;
  warn: string;
  danger: string;
  tmDirText: string;
  tmDirSub: string;
  dirLeaf: string;      // Treemap：未展开目录（扩展名模式）
  other: string;        // Treemap：“其他 N 项”
}

export const PALETTES: Record<Mode, Palette> = {
  light: {
    mode: "light",
    bg: "#F6F7F9", surface: "#FFFFFF", surface2: "#F9FAFB", surface3: "#F1F3F6",
    line: "#E7E9EE", line2: "#D6DAE2",
    text: "#151821", text2: "#5B6375", text3: "#8E95A4",
    accent: "#3657F0", accentSoft: "rgba(54,87,240,0.09)", accentLine: "rgba(54,87,240,0.35)",
    hover: "rgba(21,24,33,0.04)", tmGap: "#FFFFFF",
    ok: "#12A26B", warn: "#D99400", danger: "#E5484D",
    tmDirText: "rgba(21,24,33,0.86)", tmDirSub: "rgba(91,99,117,0.9)",
    dirLeaf: "#A9B1C0", other: "#C9CED8",
  },
  dark: {
    mode: "dark",
    bg: "#0C0E12", surface: "#111318", surface2: "#14171D", surface3: "#1A1E26",
    line: "#22262F", line2: "#2E3440",
    text: "#E8EBF1", text2: "#A2AABA", text3: "#697184",
    accent: "#7189FF", accentSoft: "rgba(113,137,255,0.14)", accentLine: "rgba(113,137,255,0.45)",
    hover: "rgba(255,255,255,0.045)", tmGap: "#111318",
    ok: "#2BC487", warn: "#F0B53A", danger: "#F2555A",
    tmDirText: "rgba(232,235,241,0.92)", tmDirSub: "rgba(162,170,186,0.9)",
    dirLeaf: "#4A5263", other: "#363C4A",
  },
};

// ---------- 用途 ----------
export type CatKey = "personal" | "devdeps" | "build" | "apps" | "system" | "cache" | "ai" | "vdisk" | "other" | "none";
export interface CatDef { key: CatKey; label: string; light: string; dark: string; desc: string }
export const CATS: CatDef[] = [
  { key: "personal", label: "个人数据", light: "#3B82F6", dark: "#5B9BFF", desc: "文档、图片、视频、下载等个人文件夹" },
  { key: "devdeps", label: "开发依赖", light: "#8B5CF6", dark: "#A285FF", desc: "node_modules、虚拟环境、包管理器缓存" },
  { key: "build", label: "构建产物", light: "#C026D3", dark: "#D45AE6", desc: "build/dist/target、编译中间文件" },
  { key: "apps", label: "应用程序", light: "#0FA898", dark: "#2CC4B2", desc: "Program Files、用户安装的程序、游戏库" },
  { key: "system", label: "系统", light: "#64748B", dark: "#7C8AA3", desc: "Windows 目录、页面文件、系统卷信息" },
  { key: "cache", label: "缓存/临时", light: "#E39B0B", dark: "#F2B437", desc: "应用缓存、临时目录与临时文件" },
  { key: "ai", label: "AI 模型", light: "#E8435E", dark: "#FF6680", desc: "模型权重与模型缓存" },
  { key: "vdisk", label: "虚拟磁盘/镜像", light: "#6FAE16", dark: "#8CCB33", desc: "VHD/VMDK、ISO、WSL/Docker 数据" },
  { key: "other", label: "其他数据", light: "#0EA5E9", dark: "#38BDF8", desc: "回收站、版本库数据等" },
  { key: "none", label: "未分类", light: "#B4B9C4", dark: "#4B5160", desc: "没有规则命中；不代表可以删除" },
];
export const catDef = (k: string | undefined) => CATS.find((c) => c.key === k) ?? CATS[CATS.length - 1];
export const catColor = (k: string | undefined, mode: Mode) => catDef(k)[mode];

// ---------- 文件年龄（顺序色阶：新 → 旧，由浅到深） ----------
export const AGES = [
  { label: "30 天内", light: "#9ADBC9", dark: "#2E8C7E" },
  { label: "30–90 天", light: "#5EC4B0", dark: "#3BA796" },
  { label: "90 天–1 年", light: "#2FA3A0", dark: "#4CBFB6" },
  { label: "1–2 年", light: "#2D7F9C", dark: "#5D9FD0" },
  { label: "2–5 年", light: "#3A5B93", dark: "#7D8CE6" },
  { label: "5 年以上", light: "#3B3D74", dark: "#A79BF5" },
];
export const ageColor = (i: number | undefined, mode: Mode) => AGES[Math.min(Math.max(i ?? 5, 0), 5)][mode];
export const SIZE_LABELS = ["<4 KB", "4–64 KB", "64 KB–1 MB", "1–16 MB", "16–128 MB", "128 MB–1 GB", "1–4 GB", ">4 GB"];

// ---------- 扩展名（按类别取色，同类别内按哈希做明度微调） ----------
export interface ExtGroup { key: string; label: string; light: string; dark: string }
export const EXT_GROUPS: ExtGroup[] = [
  { key: "video", label: "视频", light: "#F2711C", dark: "#FF8A3D" },
  { key: "image", label: "图片", light: "#E8A90E", dark: "#F5BE3A" },
  { key: "audio", label: "音频", light: "#D9488B", dark: "#EE66A6" },
  { key: "archive", label: "压缩包", light: "#9B4DCA", dark: "#B46EE6" },
  { key: "binary", label: "程序/库", light: "#4361EE", dark: "#6B85FF" },
  { key: "document", label: "文档", light: "#13A98B", dark: "#2CC7A6" },
  { key: "code", label: "代码", light: "#1D8FD8", dark: "#3BA9F0" },
  { key: "data", label: "数据/模型", light: "#6BA81E", dark: "#8CC63F" },
  { key: "disk", label: "镜像", light: "#6E4EDB", dark: "#8D72F2" },
  { key: "system", label: "系统/临时", light: "#7D8799", dark: "#8C96A8" },
  { key: "other", label: "其他", light: "#9AA3B5", dark: "#6F7890" },
];
const EXT_GROUP: Record<string, string> = {};
const reg = (g: string, exts: string) => exts.split(" ").forEach((e) => (EXT_GROUP[e] = g));
reg("video", "mp4 mkv avi mov wmv flv webm m4v ts mts m2ts mpg mpeg 3gp rmvb vob");
reg("image", "jpg jpeg png gif bmp webp tif tiff heic heif raw cr2 cr3 nef arw dng psd ico svg avif jxl exr hdr tga");
reg("audio", "mp3 flac wav aac m4a ogg opus wma ape alac aiff mid");
reg("archive", "zip rar 7z tar gz tgz bz2 xz zst lz4 cab jar war apk nupkg whl zipx");
reg("binary", "exe dll sys msi so dylib pyd lib a o obj node ocx drv mui efi pdb ilk exp winmd");
reg("document", "pdf doc docx xls xlsx ppt pptx txt md rtf odt ods odp epub mobi chm one");
reg("code", "c cc cpp cxx h hh hpp hxx js mjs cjs ts tsx jsx py pyc java class cs go rs rb php swift kt json xml html htm css scss less yaml yml toml ini cfg conf sh bat cmd ps1 lua sql vue svelte map");
reg("data", "db sqlite sqlite3 mdb accdb dat bin pak cache log csv tsv parquet npy npz pt pth ckpt safetensors gguf onnx h5 hdf5 pkl idx ldb mdf ndf bak blob");
reg("disk", "iso img vhd vhdx vmdk vdi qcow2 wim esd dmg");
reg("system", "tmp temp etl evtx msp manifest cat pf dmp mdmp regtrans-ms blf lnk");
export const extGroupOf = (ext: string | undefined) => EXT_GROUPS.find((g) => g.key === ((ext && EXT_GROUP[ext]) || "other"))!;

function hash(s: string) {
  let h = 2166136261;
  for (let i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619);
  return h >>> 0;
}
function hexToRgb(hex: string): [number, number, number] {
  const v = parseInt(hex.slice(1), 16);
  return [(v >> 16) & 255, (v >> 8) & 255, v & 255];
}
export function shade(hex: string, amt: number) {
  const [r, g, b] = hexToRgb(hex);
  const t = amt < 0 ? 0 : 255, p = Math.abs(amt);
  return "#" + [r + (t - r) * p, g + (t - g) * p, b + (t - b) * p].map((x) => Math.round(Math.min(255, Math.max(0, x))).toString(16).padStart(2, "0")).join("");
}
export function withAlpha(hex: string, a: number) {
  const [r, g, b] = hexToRgb(hex);
  return `rgba(${r},${g},${b},${a})`;
}
export function luminance(hex: string) {
  const [r, g, b] = hexToRgb(hex);
  return (r * 0.299 + g * 0.587 + b * 0.114) / 255;
}
const extCache: Record<Mode, Map<string, string>> = { light: new Map(), dark: new Map() };
export function extColor(ext: string | undefined, mode: Mode): string {
  const key = ext ?? "";
  let c = extCache[mode].get(key);
  if (!c) {
    const base = extGroupOf(ext)[mode];
    c = ext ? shade(base, ((hash(ext) % 1000) / 1000 - 0.5) * 0.26) : base;
    extCache[mode].set(key, c);
  }
  return c;
}

// ---------- 格式化（全应用统一） ----------
const UNITS = ["B", "KB", "MB", "GB", "TB", "PB"];
export function formatBytes(n: number | undefined, digits = 1): string {
  if (n == null || !isFinite(n)) return "—";
  if (n < 1024) return `${Math.round(n)} B`;
  let i = 0, v = n;
  while (v >= 1024 && i < UNITS.length - 1) { v /= 1024; i++; }
  const d = v >= 100 ? 0 : v >= 10 ? Math.min(digits, 1) : digits + (i >= 3 ? 1 : 0);
  return `${v.toFixed(d)} ${UNITS[i]}`;
}
export const formatCount = (n: number | undefined) => (n == null ? "—" : n.toLocaleString("zh-CN"));
export function formatCompact(n: number): string {
  if (n >= 1e8) return (n / 1e8).toFixed(n >= 1e9 ? 0 : 1) + " 亿";
  if (n >= 1e4) return (n / 1e4).toFixed(n >= 1e5 ? 0 : 1) + " 万";
  return String(Math.round(n));
}
export function formatPercent(part: number, whole: number, digits = 1): string {
  if (!whole) return "0%";
  const p = (part / whole) * 100;
  if (p > 0 && p < 0.1) return "<0.1%";
  return `${p.toFixed(p >= 10 ? 0 : digits)}%`;
}
export function formatDuration(ms: number | undefined): string {
  if (ms == null) return "—";
  if (ms < 1000) return `${Math.round(ms)} ms`;
  if (ms < 60000) return `${(ms / 1000).toFixed(2)} s`;
  return `${Math.floor(ms / 60000)} 分 ${Math.round((ms % 60000) / 1000)} 秒`;
}
export function formatDate(ms: number | undefined): string {
  if (!ms) return "—";
  const d = new Date(ms), p = (x: number) => String(x).padStart(2, "0");
  return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())}`;
}
export function formatTime(ms: number | undefined): string {
  if (!ms) return "—";
  const d = new Date(ms), p = (x: number) => String(x).padStart(2, "0");
  return `${formatDate(ms)} ${p(d.getHours())}:${p(d.getMinutes())}`;
}
export function extLabel(ext: string | undefined) {
  if (!ext || ext === "(none)") return "无扩展名";
  return "." + ext;
}
export const KIND_LABEL: Record<string, string> = { dirName: "目录名", pathPrefix: "路径前缀", ext: "扩展名", nameGlob: "文件名通配" };
