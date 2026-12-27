import { readFileSync, writeFileSync } from "node:fs";
import { inflateSync } from "node:zlib";

// Turns the dark, opaque part of an app icon (8-bit RGB or RGBA PNG) into a small mask for tools/icons.mjs.
// usage: node tools/trace.mjs <icon.png> <out.json> <left> <top> <right> <bottom> [size]

function decode(path) {
  const data = readFileSync(path);
  let width, height, channels, idat = [];
  for (let at = 8; at < data.length;) {
    const length = data.readUInt32BE(at), kind = data.toString("latin1", at + 4, at + 8), body = data.subarray(at + 8, at + 8 + length);
    if (kind === "IHDR") {
      width = body.readUInt32BE(0);
      height = body.readUInt32BE(4);
      if (body[8] !== 8 || body[12] !== 0 || (body[9] !== 2 && body[9] !== 6)) throw new Error("only 8-bit RGB/RGBA, non-interlaced");
      channels = body[9] === 6 ? 4 : 3;
    }
    if (kind === "IDAT") idat.push(body);
    at += 12 + length;
  }
  const raw = inflateSync(Buffer.concat(idat)), stride = width * channels, pixels = Buffer.alloc(stride * height);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    for (let x = 0; x < stride; x++) {
      const value = raw[y * (stride + 1) + 1 + x];
      const a = x >= channels ? pixels[y * stride + x - channels] : 0;
      const b = y > 0 ? pixels[(y - 1) * stride + x] : 0;
      const c = x >= channels && y > 0 ? pixels[(y - 1) * stride + x - channels] : 0;
      const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
      const predict = [0, a, b, (a + b) >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? b : c][filter];
      pixels[y * stride + x] = (value + predict) & 255;
    }
  }
  return { width, channels, pixels };
}

const [input, output, ...rest] = process.argv.slice(2);
const [left, top, right, bottom, size = 128] = rest.map(Number);
if (!input || !output || [left, top, right, bottom].some(Number.isNaN)) {
  console.error("usage: node tools/trace.mjs <icon.png> <out.json> <left> <top> <right> <bottom> [size]");
  process.exit(2);
}
const { width, channels, pixels } = decode(input);
const rows = [];
for (let y = 0; y < size; y++) {
  let row = "";
  for (let x = 0; x < size; x++) {
    let dark = 0, total = 0;
    for (let sy = Math.floor(top + (y * (bottom - top)) / size); sy < top + ((y + 1) * (bottom - top)) / size; sy++) {
      for (let sx = Math.floor(left + (x * (right - left)) / size); sx < left + ((x + 1) * (right - left)) / size; sx++) {
        const i = (sy * width + sx) * channels;
        const opaque = channels === 3 || pixels[i + 3] >= 128;
        if (opaque && 0.299 * pixels[i] + 0.587 * pixels[i + 1] + 0.114 * pixels[i + 2] < 128) dark++;
        total++;
      }
    }
    row += dark * 2 >= total ? "#" : ".";
  }
  rows.push(row);
}
writeFileSync(output, JSON.stringify({ rows }, null, 1) + "\n");
console.log(output);
