import test from "node:test";
import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { iconPng, MARKS } from "../tools/icons.mjs";
import { loadAgent, packageJson } from "../tools/variant.mjs";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const BASE = JSON.parse(readFileSync(join(ROOT, "watch", "package.json"), "utf8"));
const KEYS = readdirSync(join(ROOT, "agents")).filter((file) => file.endsWith(".json")).map((file) => file.slice(0, -5));

test("every agent is valid, has its own app name and uuid, and has its menu icon", () => {
  const agents = KEYS.map(loadAgent);
  for (const key of KEYS) {
    assert.ok(MARKS[key], `tools/icons.mjs: add a mark for ${key}`);
    assert.ok(existsSync(join(ROOT, "agents", `${key}.png`)), `agents/${key}.png: run task icons AGENT=${key}`);
  }
  assert.equal(new Set(agents.map((a) => a.app)).size, agents.length);
  assert.equal(new Set(agents.map((a) => a.uuid)).size, agents.length);
});

test("an app may only invoke its own agent's plugin", () => {
  const agent = loadAgent("muse");
  const pkg = packageJson(BASE, agent);
  assert.equal(pkg.name, "pebble2muse");
  assert.equal(pkg.version, agent.version);
  assert.equal(pkg.pebble.displayName, "Pebble2Muse");
  assert.deepEqual(pkg.pebble.usesPermissions.map((p) => [p.name, p.plugin]), [
    ["InvokeAction", "b8346592-cd59-4b83-9185-87d94e0734b0"],
  ]);
});

test("icons are square RGBA PNGs", () => {
  const png = iconPng(25, "AA55FF", MARKS.muse);
  assert.equal(png.subarray(1, 4).toString(), "PNG");
  assert.equal(png.readUInt32BE(16), 25);
  assert.equal(png.readUInt32BE(20), 25);
  assert.equal(png[25], 6);
});

test("agents send with send_to_agent unless they say otherwise", () => {
  assert.deepEqual(loadAgent("muse").send, {
    action: "send_to_agent", field: "message", stripPeriod: false, sending: "Sending to Muse...", sent: "Sent to Muse",
  });
  const tasks = loadAgent("googletasks").send;
  assert.equal(tasks.action, "create_reminder");
  assert.equal(tasks.sent, "Added to Tasks");
});
