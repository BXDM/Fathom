// 生成 src/res/app.ico 与 web/public/favicon.svg：圆角底 + 矩形树图色块。
// 用法：node tools/make-icon.mjs
import { writeFileSync } from "node:fs";
import { deflateSync } from "node:zlib";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");

// 64 单位网格上的图形（与 favicon.svg 一致）
const BG = [22, 27, 45];
const rects = [
  // x, y, w, h, color
  [10, 10, 26, 44, [76, 110, 245]],
  [39, 10, 15, 22, [32, 201, 151]],
  [39, 35, 15, 9, [250, 176, 5]],
  [39, 47, 7, 7, [240, 101, 149]],
  [49, 47, 5, 7, [151, 117, 250]],
];

function render(size) {
  const ss = 4, n = size * ss, s = n / 64;
  const acc = new Float64Array(size * size * 4);
  const inRound = (x, y, x0, y0, w, h, r) => {
    if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h) return false;
    const cx = Math.min(Math.max(x, x0 + r), x0 + w - r), cy = Math.min(Math.max(y, y0 + r), y0 + h - r);
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r;
  };
  for (let py = 0; py < n; py++)
    for (let px = 0; px < n; px++) {
      const x = (px + 0.5) / s, y = (py + 0.5) / s;
      let c = null;
      if (inRound(x, y, 2, 2, 60, 60, 13)) {
        c = BG;
        for (const [rx, ry, rw, rh, col] of rects) if (inRound(x, y, rx, ry, rw, rh, 2.2)) c = col;
      }
      if (!c) continue;
      const o = (Math.floor(py / ss) * size + Math.floor(px / ss)) * 4;
      acc[o] += c[0]; acc[o + 1] += c[1]; acc[o + 2] += c[2]; acc[o + 3] += 255;
    }
  const px = Buffer.alloc(size * size * 4);
  for (let i = 0; i < size * size; i++) {
    const a = acc[i * 4 + 3] / (ss * ss);
    const k = acc[i * 4 + 3] ? 255 / acc[i * 4 + 3] : 0;
    px[i * 4] = Math.round(acc[i * 4] * k);
    px[i * 4 + 1] = Math.round(acc[i * 4 + 1] * k);
    px[i * 4 + 2] = Math.round(acc[i * 4 + 2] * k);
    px[i * 4 + 3] = Math.round(a);
  }
  return px;
}

const crcTable = Array.from({ length: 256 }, (_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
const crc32 = (buf) => {
  let c = 0xffffffff;
  for (const b of buf) c = crcTable[(c ^ b) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
};
function png(size, rgba) {
  const chunk = (type, data) => {
    const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
    const td = Buffer.concat([Buffer.from(type), data]);
    const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
    return Buffer.concat([len, td, crc]);
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(size, 0); ihdr.writeUInt32BE(size, 4);
  ihdr[8] = 8; ihdr[9] = 6;
  const raw = Buffer.alloc(size * (size * 4 + 1));
  for (let y = 0; y < size; y++) rgba.copy(raw, y * (size * 4 + 1) + 1, y * size * 4, (y + 1) * size * 4);
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr),
    chunk("IDAT", deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}

const sizes = [16, 24, 32, 48, 64, 128, 256];
const images = sizes.map((s) => png(s, render(s)));
const head = Buffer.alloc(6 + 16 * sizes.length);
head.writeUInt16LE(0, 0); head.writeUInt16LE(1, 2); head.writeUInt16LE(sizes.length, 4);
let off = head.length;
sizes.forEach((s, i) => {
  const e = 6 + i * 16;
  head[e] = s === 256 ? 0 : s; head[e + 1] = s === 256 ? 0 : s;
  head.writeUInt16LE(1, e + 4); head.writeUInt16LE(32, e + 6);
  head.writeUInt32LE(images[i].length, e + 8); head.writeUInt32LE(off, e + 12);
  off += images[i].length;
});
writeFileSync(join(root, "src/res/app.ico"), Buffer.concat([head, ...images]));

const hex = (c) => "#" + c.map((v) => v.toString(16).padStart(2, "0")).join("");
const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect x="2" y="2" width="60" height="60" rx="13" fill="${hex(BG)}"/>${rects
  .map(([x, y, w, h, c]) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="2.2" fill="${hex(c)}"/>`).join("")}</svg>\n`;
writeFileSync(join(root, "web/public/favicon.svg"), svg);
console.log("wrote src/res/app.ico, web/public/favicon.svg");
