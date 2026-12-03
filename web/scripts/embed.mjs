// 把 dist/ 下的前端产物 gzip 后生成 Windows RCDATA 资源与索引，供 Fathom.exe 内嵌
import { mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, relative, extname } from "node:path";
import { fileURLToPath } from "node:url";
import { gzipSync } from "node:zlib";

const web = join(dirname(fileURLToPath(import.meta.url)), "..");
const dist = join(web, "dist");
const gen = join(web, "..", "build", "generated");
const gzDir = join(gen, "gz");
rmSync(gzDir, { recursive: true, force: true });
mkdirSync(gzDir, { recursive: true });

const MIME = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
  ".ico": "image/x-icon",
  ".wasm": "application/wasm",
  ".json": "application/json",
  ".woff2": "font/woff2",
  ".txt": "text/plain; charset=utf-8",
};

const files = [];
(function walk(d) {
  for (const n of readdirSync(d)) {
    const p = join(d, n);
    if (statSync(p).isDirectory()) walk(p);
    else files.push(p);
  }
})(dist);

let id = 1000, rc = "", idx = "", raw = 0, packed = 0;
for (const f of files.sort()) {
  const url = "/" + relative(dist, f).split("\\").join("/");
  const data = readFileSync(f);
  const gz = gzipSync(data, { level: 9 });
  const out = join(gzDir, `${id}.gz`);
  writeFileSync(out, gz);
  raw += data.length;
  packed += gz.length;
  rc += `${id} RCDATA "${out.split("\\").join("/")}"\n`;
  const mime = MIME[extname(f).toLowerCase()] ?? "application/octet-stream";
  const immutable = url.startsWith("/assets/");
  idx += `    {"${url}", "${mime}", ${id}, ${immutable}},\n`;
  id++;
}
writeFileSync(join(gen, "assets.rc"), rc);
writeFileSync(join(gen, "assets_index.inc"), idx);
console.log(`embedded ${files.length} files: ${(raw / 1048576).toFixed(2)} MB → ${(packed / 1048576).toFixed(2)} MB gzip`);
