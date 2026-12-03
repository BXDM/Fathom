// 文件 / 目录图标：Colloid 图标主题（vinceliuice，GPL-3.0，见 colloid/LICENSE.txt）的 places 与 mimetypes。
// 文件按扩展名、目录按常见名称（下载、文档、视频…）取图标；Treemap 也用同一套图（大块文件上画类型图标）。
const urls = import.meta.glob("./colloid/*.svg", { eager: true, query: "?url", import: "default" }) as Record<string, string>;
const icon = (n: string) => urls[`./colloid/${n}.svg`] ?? urls["./colloid/unknown.svg"];

const BY_EXT: Record<string, string> = {};
const reg = (n: string, exts: string) => exts.split(" ").forEach((e) => (BY_EXT[e] = n));
reg("video-x-generic", "mp4 mkv avi mov wmv flv webm m4v ts mts m2ts mpg mpeg 3gp rmvb rm vob f4v");
reg("image-x-generic", "jpg jpeg png gif bmp webp tif tiff heic heif raw cr2 cr3 nef arw dng psd ico svg avif jxl exr hdr tga xcf");
reg("audio-x-generic", "mp3 flac wav aac m4a ogg opus wma ape alac aiff mid midi");
reg("application-x-zip", "zip zipx 7z");
reg("application-x-rar", "rar");
reg("application-x-archive", "tar gz tgz bz2 xz zst lz4 lzma cab whl nupkg");
reg("application-x-java-archive", "jar war");
reg("application-apk", "apk xapk aab");
reg("application-x-deb", "deb");
reg("application-x-rpm", "rpm");
reg("application-x-cd-image", "iso img dmg wim esd");
reg("virtualbox-vdi", "vdi qcow2");
reg("virtualbox-vmdk", "vmdk");
reg("virtualbox-vhd", "vhd vhdx avhdx");
reg("application-pdf", "pdf");
reg("x-office-document", "doc docx odt rtf wps pages");
reg("x-office-spreadsheet", "xls xlsx xlsm ods csv tsv numbers");
reg("x-office-presentation", "ppt pptx odp key");
reg("application-epub+zip", "epub mobi azw azw3 fb2");
reg("text-x-generic", "txt log text nfo");
reg("text-markdown", "md markdown rst");
reg("text-x-python", "py pyw pyi ipynb");
reg("text-x-javascript", "js mjs cjs jsx");
reg("text-x-typescript", "ts tsx");
reg("text-x-c", "c h");
reg("text-x-cpp", "cpp cc cxx hpp hh hxx inl");
reg("text-x-go", "go");
reg("text-rust", "rs");
reg("text-x-java", "java class kt kts scala");
reg("text-html", "html htm vue svelte");
reg("text-css", "css scss sass less");
reg("application-json", "json jsonl map");
reg("application-x-yaml", "yaml yml toml ini cfg conf");
reg("text-xml", "xml plist");
reg("application-x-shellscript", "sh bash zsh fish bat cmd ps1");
reg("text-x-script", "lua rb php pl r swift cs");
reg("application-sql", "sql db sqlite sqlite3 mdb accdb ldb");
reg("application-x-sharedlib", "so dll dylib pyd lib a o obj node sys");
reg("application-x-ms-dos-executable", "exe msi com");
reg("application-x-executable", "appimage run bin elf");
reg("application-x-model", "safetensors gguf ggml onnx pt pth ckpt h5 hdf5 npy npz pkl tflite mlmodel engine");
reg("font-x-generic", "ttf otf ttc woff woff2");
reg("application-x-bittorrent", "torrent");
reg("application-x-partial-download", "part crdownload xltd download tmp temp");
reg("application-x-subrip", "srt ass ssa vtt sub");

// 目录：按名称（不区分大小写）
const BY_DIR: Record<string, string> = {};
const regDir = (n: string, names: string) => names.split("|").forEach((e) => (BY_DIR[e] = n));
regDir("folder-download", "downloads|download|下载|xunlei|迅雷下载");
regDir("folder-documents", "documents|docs|文档|我的文档");
regDir("folder-videos", "videos|movies|视频|影片|电影");
regDir("folder-music", "music|音乐");
regDir("folder-images", "pictures|photos|images|wallpaper|wallpapers|图片|照片|相册");
regDir("folder-git", ".git");
regDir("folder-code", "src|code|projects|pycharmprojects|repos|workspace|source");

export function fileIconUrl(ext?: string): string {
  return icon((ext && BY_EXT[ext.toLowerCase()]) || "unknown");
}

export function folderIconUrl(name?: string): string {
  if (!name) return icon("folder");
  const n = name.toLowerCase();
  // 扫描根是家目录（/home/xxx、C:\Users\xxx）
  if (/^\/home\/[^/]+$|^\/root$|^[a-z]:\\users\\[^\\]+$/.test(n)) return icon("user-home");
  return icon(BY_DIR[n] ?? "folder");
}

export function nodeIconUrl(dir: boolean, ext?: string, name?: string): string {
  return dir ? folderIconUrl(name) : fileIconUrl(ext);
}

// Treemap 用：已加载的 <img>，没加载完返回 undefined，加载完回调一次以便重绘
const imgs = new Map<string, HTMLImageElement>();
export function iconImage(url: string, onLoad: () => void): HTMLImageElement | undefined {
  let im = imgs.get(url);
  if (!im) {
    im = new Image();
    im.src = url;
    imgs.set(url, im);
  }
  if (im.complete && im.naturalWidth > 0) return im;
  im.addEventListener("load", onLoad, { once: true });
  return undefined;
}
