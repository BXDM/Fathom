// 把 SciChart 的 2D wasm 复制到 public/scichart/，由本地服务提供（不使用 CDN）
import { copyFileSync, mkdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const web = join(dirname(fileURLToPath(import.meta.url)), "..");
const src = join(web, "node_modules/scichart/_wasm");
const dst = join(web, "public/scichart");
mkdirSync(dst, { recursive: true });
for (const f of ["scichart.wasm", "scichart-nosimd.wasm"]) copyFileSync(join(src, f), join(dst, f));
console.log("copied scichart wasm → public/scichart/");
