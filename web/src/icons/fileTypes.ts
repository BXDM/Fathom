// 文件类型：约 17 类，每类一个主色和一个 24×24 图形（SVG path，Canvas 用 Path2D 复用）。
// 列表里画成“纸张 + 折角 + 彩色后缀标签”的文件图标（FileTypeIcon），Treemap 大块上只画图形、融入色块。
import type { Mode } from "../theme/tokens";

export type FileKind =
  | "video" | "image" | "audio" | "archive" | "pdf" | "doc" | "sheet" | "slide" | "text"
  | "code" | "exec" | "disk" | "model" | "data" | "font" | "partial" | "other";

export interface KindDef {
  key: FileKind;
  label: string;   // 图例 / 无后缀时标签上的字
  tag: string;     // 无后缀或后缀过长时标签上的字
  light: string;
  dark: string;
  glyph?: string;  // 24×24，fill-rule evenodd
}

export const KINDS: KindDef[] = [
  { key: "video", label: "视频", tag: "VID", light: "#7B5CD6", dark: "#9A82EE", glyph: "M9 7.2v9.6l7.6-4.8z" },
  { key: "image", label: "图片", tag: "IMG", light: "#2E9E6A", dark: "#4CBF88", glyph: "M4.5 17.5 9.2 11l3.4 4.4 2.5-3 4.4 5.1zM17.6 8.4a1.9 1.9 0 1 1-3.8 0 1.9 1.9 0 0 1 3.8 0z" },
  { key: "audio", label: "音频", tag: "AUD", light: "#D2558A", dark: "#E878A6", glyph: "M16.5 5v9.3a2.4 2.4 0 1 1-1.6-2.27V8.2l-5.8 1.1v6.6a2.4 2.4 0 1 1-1.6-2.27V6.6z" },
  { key: "archive", label: "压缩包", tag: "ZIP", light: "#C98A1E", dark: "#E0A640", glyph: "M11 3.5h2v2h-2zM13 5.5h2v2h-2zM11 7.5h2v2h-2zM13 9.5h2v2h-2zM10.2 12.2h3.6v4.6h-3.6zM11.2 14v1.8h1.6V14z" },
  { key: "pdf", label: "PDF", tag: "PDF", light: "#D64545", dark: "#EE6A6A", glyph: "M7 6.5h10v1.6H7zM7 9.7h10v1.6H7zM7 12.9h10v1.6H7zM7 16.1h6v1.6H7z" },
  { key: "doc", label: "文档", tag: "DOC", light: "#2F6FD6", dark: "#5B93F0", glyph: "M7 6.5h10v1.6H7zM7 9.7h10v1.6H7zM7 12.9h10v1.6H7zM7 16.1h6v1.6H7z" },
  { key: "sheet", label: "表格", tag: "XLS", light: "#1F8A5B", dark: "#3DB07D", glyph: "M5.5 6.5h13v11h-13zM7 8v2.2h4.2V8zm5.8 0v2.2H17V8zM7 11.6v2.2h4.2v-2.2zm5.8 0v2.2H17v-2.2zM7 15.2v.8h4.2v-.8zm5.8 0v.8H17v-.8z" },
  { key: "slide", label: "演示", tag: "PPT", light: "#D9682B", dark: "#F0894F", glyph: "M6 16.5h2.8v-4H6zM10.6 16.5h2.8V7.5h-2.8zM15.2 16.5H18v-6.5h-2.8z" },
  { key: "text", label: "文本", tag: "TXT", light: "#6B7383", dark: "#9AA2B1", glyph: "M7 7h10v1.5H7zM7 10.2h10v1.5H7zM7 13.4h10v1.5H7zM7 16.6h6v1.5H7z" },
  { key: "code", label: "代码", tag: "</>", light: "#3E5BD8", dark: "#6F88F5", glyph: "M9.6 7.4 5 12l4.6 4.6 1.2-1.2L7.4 12l3.4-3.4zM14.4 7.4l-1.2 1.2 3.4 3.4-3.4 3.4 1.2 1.2L19 12z" },
  { key: "exec", label: "程序/库", tag: "EXE", light: "#4A5568", dark: "#8792A6", glyph: "M5 6.5h14v11H5zM6.6 9.6v6.3h10.8V9.6zM8 11.2l2.4 1.6L8 14.4zM11.4 14h3.4v1.2h-3.4z" },
  { key: "disk", label: "镜像", tag: "ISO", light: "#6650C8", dark: "#8C78E8", glyph: "M12 5a7 7 0 1 0 0 14 7 7 0 0 0 0-14zm0 5.3a1.7 1.7 0 1 1 0 3.4 1.7 1.7 0 0 1 0-3.4z" },
  { key: "model", label: "模型", tag: "AI", light: "#0F8C8C", dark: "#2FB3B3", glyph: "M12 4.5 18.5 8v8L12 19.5 5.5 16V8zm0 1.9L7.6 8.8 12 11.2l4.4-2.4zm-4.9 3.8v4.9l4.1 2.2v-4.9zm9.8 0-4.1 2.2v4.9l4.1-2.2z" },
  { key: "data", label: "数据库", tag: "DB", light: "#2B8FB3", dark: "#4FB3D6", glyph: "M12 5c-3.6 0-6.2 1.2-6.2 2.7v8.6C5.8 17.8 8.4 19 12 19s6.2-1.2 6.2-2.7V7.7C18.2 6.2 15.6 5 12 5zm0 1.6c2.9 0 4.6.8 4.6 1.1S14.9 8.8 12 8.8s-4.6-.8-4.6-1.1S9.1 6.6 12 6.6z" },
  { key: "font", label: "字体", tag: "FNT", light: "#8A5A3C", dark: "#B8835F", glyph: "M11 5.5h2l5 13h-2.1l-1.2-3.3H9.3l-1.2 3.3H6zm1 2.8-2.1 5.4h4.2z" },
  { key: "partial", label: "未完成", tag: "TMP", light: "#8C93A1", dark: "#7E8696", glyph: "M11.1 5h1.8v7.4l2.7-2.7 1.3 1.3-4.9 4.9-4.9-4.9 1.3-1.3 2.7 2.7zM6 17h12v1.8H6z" },
  { key: "other", label: "其他", tag: "FILE", light: "#9AA2B1", dark: "#6F7890" },
];
const BY_KEY = Object.fromEntries(KINDS.map((k) => [k.key, k])) as Record<FileKind, KindDef>;

const BY_EXT: Record<string, FileKind> = {};
const reg = (k: FileKind, exts: string) => exts.split(" ").forEach((e) => (BY_EXT[e] = k));
reg("video", "mp4 mkv avi mov wmv flv webm m4v mts m2ts mpg mpeg 3gp rmvb rm vob f4v ts");
reg("image", "jpg jpeg png gif bmp webp tif tiff heic heif raw cr2 cr3 nef arw dng psd ico svg avif jxl exr hdr tga xcf");
reg("audio", "mp3 flac wav aac m4a ogg opus wma ape alac aiff mid midi");
reg("archive", "zip zipx 7z rar tar gz tgz bz2 xz zst lz4 lzma cab whl nupkg jar war apk xapk aab deb rpm");
reg("pdf", "pdf");
reg("doc", "doc docx odt rtf wps pages epub mobi azw azw3");
reg("sheet", "xls xlsx xlsm ods csv tsv numbers");
reg("slide", "ppt pptx odp key");
reg("text", "txt log md markdown rst nfo srt ass ssa vtt");
reg("code", "py pyw pyi ipynb js mjs cjs jsx tsx c h cpp cc cxx hpp hh hxx inl go rs java class kt kts scala html htm vue svelte css scss sass less json jsonl xml yaml yml toml ini cfg conf sh bash zsh bat cmd ps1 lua rb php pl r swift cs sql map ts");
reg("exec", "exe msi com dll so dylib pyd lib a o obj node sys appimage run elf bin");
reg("disk", "iso img dmg wim esd vdi qcow2 vmdk vhd vhdx avhdx");
reg("model", "safetensors gguf ggml onnx pt pth ckpt h5 hdf5 npy npz pkl tflite mlmodel engine");
reg("data", "db sqlite sqlite3 mdb accdb ldb parquet dat");
reg("font", "ttf otf ttc woff woff2");
reg("partial", "part crdownload xltd download tmp temp");

export const kindOf = (ext?: string): KindDef => BY_KEY[(ext && BY_EXT[ext.toLowerCase()]) || "other"];
export const kindColor = (k: KindDef, mode: Mode) => k[mode];

// 标签上的字：真实后缀（≤4 个字符）优先，一眼看出是 MP4 还是 MKV
export function tagOf(ext?: string): string {
  const e = ext && ext !== "(none)" ? ext.toUpperCase() : "";
  return e && e.length <= 4 ? e : kindOf(ext).tag;
}

const paths = new Map<string, Path2D>();
export function glyphPath(k: KindDef): Path2D | undefined {
  if (!k.glyph) return undefined;
  let p = paths.get(k.key);
  if (!p) paths.set(k.key, (p = new Path2D(k.glyph)));
  return p;
}

// 文件夹图形（Treemap 未展开目录用）
export const FOLDER_GLYPH = "M3.5 6.8c0-.8.6-1.3 1.3-1.3h4.4l1.8 1.9h8.2c.8 0 1.3.6 1.3 1.3v8.5c0 .8-.6 1.3-1.3 1.3H4.8c-.8 0-1.3-.6-1.3-1.3z";
let folderPath: Path2D | undefined;
export const folderGlyphPath = () => (folderPath ??= new Path2D(FOLDER_GLYPH));
