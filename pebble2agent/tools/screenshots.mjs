import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { ROOT, generate } from "./variant.mjs";

// The emulators have no Japanese font, so the store shots use an English example.
const TEXT = "Remind me to book the dentist for Friday morning";

const key = process.argv[2];
if (!key) {
  console.error("usage: node tools/screenshots.mjs <agent>   (a file name in agents/, e.g. muse)");
  process.exit(2);
}
const out = generate(key, { screenshotText: TEXT });
const run = (...args) => execFileSync("pebble", args, { cwd: out, stdio: ["ignore", "ignore", "inherit"] });
run("build");
const platforms = JSON.parse(readFileSync(join(ROOT, "watch", "package.json"), "utf8")).pebble.targetPlatforms;
for (const platform of platforms) {
  run("install", "--emulator", platform);
  const file = join(ROOT, "store", key, `${platform}_screenshot.png`);
  run("screenshot", "--emulator", platform, "--no-open", file);
  run("kill");
  console.log(file);
}
