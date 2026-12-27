import { execFileSync } from "node:child_process";
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { ROOT, loadAgent } from "./variant.mjs";

// A first release creates the store page from store/<agent>/; later ones add a release and replace the
// store screenshots with store/<agent>/, since an existing app otherwise gets them appended again.
const [key, notes] = process.argv.slice(2);
if (!key || !notes) {
  console.error('usage: node tools/publish.mjs <agent> "<release notes>"');
  process.exit(2);
}
const agent = loadAgent(key);
const store = join(ROOT, "store", key);
const screenshots = readdirSync(store).filter((f) => f.endsWith("_screenshot.png")).map((f) => join(store, f));
execFileSync("pebble", [
  "publish", "--non-interactive", "--no-gif-all-platforms", "--is-published", "--replace-screenshots",
  "--name", agent.app, "--category", "tools", "--source", "https://github.com/saitota/pebbleapps/tree/main/pebble2agent",
  "--description", readFileSync(join(store, "description.txt"), "utf8"),
  "--icon-small", join(store, "icon_80.png"), "--icon-large", join(store, "icon_144.png"),
  "--screenshots", ...screenshots,
  "--release-notes", notes,
], { cwd: join(ROOT, "build", key), stdio: "inherit" });
