import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { crc32, deflateSync } from "node:zlib";
import { loadAgent, ROOT } from "./variant.mjs";

const SAMPLES = 4;
const WATCH = { x: 0.21, y: 0.5, r: 0.16, stroke: 0.06, strap: 0.075 };
const WATCH_RGB = [0x55, 0x55, 0x55];

function onWatch(x, y) {
  const d = Math.hypot(x - WATCH.x, y - WATCH.y);
  if (Math.abs(d - WATCH.r) <= WATCH.stroke / 2) return true;
  // Straps above and below the case.
  return Math.abs(x - WATCH.x) <= WATCH.strap && Math.abs(y - WATCH.y) >= WATCH.r && Math.abs(y - WATCH.y) <= WATCH.r + 0.13;
}

function segment(px, py, ax, ay, bx, by) {
  const t = Math.max(0, Math.min(1, ((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2)));
  return Math.hypot(px - (ax + t * (bx - ax)), py - (ay + t * (by - ay)));
}

// Chaikin's corner cutting: rounds the turns so the stroke reads as handwriting, keeping both ends.
function smooth(points, rounds = 3) {
  for (let r = 0; r < rounds; r++) {
    const next = [points[0]];
    for (let i = 1; i < points.length; i++) {
      const [ax, ay] = points[i - 1], [bx, by] = points[i];
      next.push([ax * 0.75 + bx * 0.25, ay * 0.75 + by * 0.25], [ax * 0.25 + bx * 0.75, ay * 0.25 + by * 0.75]);
    }
    next.push(points[points.length - 1]);
    points = next;
  }
  return points;
}

function polyline(px, py, points) {
  let best = Infinity;
  for (let i = 1; i < points.length; i++) {
    best = Math.min(best, segment(px, py, ...points[i - 1], ...points[i]));
  }
  return best;
}

// One thick stroke with round ends along the points.
function strokeMark(points, stroke) {
  const xs = points.map((p) => p[0]), ys = points.map((p) => p[1]), pad = stroke / 2;
  return {
    box: [Math.min(...xs) - pad, Math.min(...ys) - pad, Math.max(...xs) + pad, Math.max(...ys) + pad],
    inside: (u, v) => polyline(u, v, points) <= pad,
  };
}

// Rays out of a centre, each [angle in degrees clockwise from 3 o'clock, length], narrowing toward the tip.
function raysMark(cx, cy, rays, width) {
  const vectors = rays.map(([angle, length]) => [Math.cos((angle * Math.PI) / 180), Math.sin((angle * Math.PI) / 180), length]);
  const reach = Math.max(...rays.map((r) => r[1])) + width / 2;
  return {
    box: [cx - reach, cy - reach, cx + reach, cy + reach],
    inside: (u, v) => {
      const dx = u - cx, dy = v - cy;
      if (Math.hypot(dx, dy) <= width) return true;
      return vectors.some(([ux, uy, length]) => {
        const t = dx * ux + dy * uy;
        return t >= 0 && t <= length && Math.abs(dx * uy - dy * ux) <= (width / 2) * (1 - (0.4 * t) / length);
      });
    },
  };
}

// A filled disc with ellipse-shaped holes, each [x, y, half width, half height, tilt in degrees].
function faceMark(cx, cy, r, holes) {
  return {
    box: [cx - r, cy - r, cx + r, cy + r],
    inside: (u, v) => Math.hypot(u - cx, v - cy) <= r && !holes.some(([hx, hy, w, h, tilt]) => {
      const a = (tilt * Math.PI) / 180, dx = u - hx, dy = v - hy;
      const x = dx * Math.cos(a) + dy * Math.sin(a), y = -dx * Math.sin(a) + dy * Math.cos(a);
      return (x / w) ** 2 + (y / h) ** 2 <= 1;
    }),
  };
}

// A mark too intricate for shapes, traced from the app icon or logo by tools/trace.mjs into tools/marks/<name>.json.
function maskMark(name) {
  const { rows } = JSON.parse(readFileSync(join(ROOT, "tools", "marks", `${name}.json`), "utf8"));
  const n = rows.length;
  return {
    box: [0, 0, 100, 100],
    inside: (u, v) => rows[Math.floor((v / 100) * n)]?.[Math.floor((u / 100) * n)] === "#",
  };
}

// Each agent's mark, traced from its app icon. Units are percent of that icon.
const MARKS = {
  // Muse: a hand-drawn zigzag m.
  muse: strokeMark(smooth([[14, 43], [33, 20], [22, 72], [55, 22], [46, 74], [71, 30], [74, 70], [85, 53]]), 11),
  // Claude: a starburst of twelve uneven rays.
  claude: raysMark(50, 50, [[12, 36], [42, 36], [57, 35], [93, 35], [123, 35], [147, 34], [183, 36], [216, 37], [246, 40],
    [279, 36], [310, 37], [351, 36]], 9),
  // ChatGPT: the knot.
  chatgpt: maskMark("chatgpt"),
  // Grok Bot: a round face with two slanted eyes.
  // Google Tasks: a ring with a check mark breaking out of it.
  googletasks: maskMark("googletasks"),
  grokbot: faceMark(50, 50, 44, [[45, 54, 8, 15, -32], [69, 42, 8, 15, -32]]),
};
const MARK_AREA = { left: 0.44, right: 0.98, top: 0.14, bottom: 0.86 };

function onMark(mark, x, y) {
  const [u0, v0, u1, v1] = mark.box;
  const scale = Math.min((MARK_AREA.right - MARK_AREA.left) / (u1 - u0), (MARK_AREA.bottom - MARK_AREA.top) / (v1 - v0));
  const left = (MARK_AREA.left + MARK_AREA.right) / 2 - ((u1 - u0) * scale) / 2;
  const top = 0.5 - ((v1 - v0) * scale) / 2;
  return mark.inside(u0 + (x - left) / scale, v0 + (y - top) / scale);
}

export { MARKS };

export function iconPng(size, color, mark) {
  const rgb = [...Buffer.from(color, "hex")];
  const rows = [];
  for (let py = 0; py < size; py++) {
    rows.push(0);
    for (let px = 0; px < size; px++) {
      let watch = 0, agent = 0;
      for (let sy = 0; sy < SAMPLES; sy++) {
        for (let sx = 0; sx < SAMPLES; sx++) {
          const x = (px + (sx + 0.5) / SAMPLES) / size, y = (py + (sy + 0.5) / SAMPLES) / size;
          if (onWatch(x, y)) watch++;
          else if (onMark(mark, x, y)) agent++;
        }
      }
      if ((watch + agent) * 2 < SAMPLES * SAMPLES) rows.push(0, 0, 0, 0);
      else rows.push(...(watch > agent ? WATCH_RGB : rgb), 255);
    }
  }
  const chunk = (kind, data) => {
    const body = Buffer.concat([Buffer.from(kind), data]);
    const length = Buffer.alloc(4);
    length.writeUInt32BE(data.length);
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(crc32(body));
    return Buffer.concat([length, body, crc]);
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(size, 0);
  header.writeUInt32BE(size, 4);
  header.set([8, 6, 0, 0, 0], 8);
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", header),
    chunk("IDAT", deflateSync(Buffer.from(rows), { level: 9 })),
    chunk("IEND", Buffer.alloc(0)),
  ]);
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const key = process.argv[2];
  if (!key) {
    console.error("usage: node tools/icons.mjs <agent>   (a file name in agents/, e.g. muse)");
    process.exit(2);
  }
  const agent = loadAgent(key);
  const mark = MARKS[key];
  if (!mark) throw new Error(`tools/icons.mjs: no mark for ${key}`);
  const store = join(ROOT, "store", key);
  mkdirSync(store, { recursive: true });
  const icons = { [join(ROOT, "agents", `${key}.png`)]: 25, [join(store, "icon_80.png")]: 80, [join(store, "icon_144.png")]: 144 };
  for (const [path, size] of Object.entries(icons)) {
    writeFileSync(path, iconPng(size, agent.iconColor || agent.color, mark));
    console.log(path);
  }
}
