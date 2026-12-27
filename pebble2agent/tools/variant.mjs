import { copyFileSync, cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

export const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");

export function loadAgent(key) {
  const agent = JSON.parse(readFileSync(join(ROOT, "agents", `${key}.json`), "utf8"));
  for (const field of ["app", "agent", "version", "uuid", "plugin", "color"]) {
    if (typeof agent[field] !== "string" || !agent[field]) throw new Error(`agents/${key}.json: ${field} is missing`);
  }
  if (agent.read !== undefined && (typeof agent.read !== "string" || !agent.read)) throw new Error(`agents/${key}.json: read must be an action name`);
  // Pebble's 64-colour palette only has 00, 55, AA and FF per channel.
  if (!/^((00|55|AA|FF){3})$/.test(agent.color)) throw new Error(`agents/${key}.json: color must be a Pebble palette colour`);
  // The icons may use the service's exact colour; the watch's own drawing is limited to the palette.
  if (agent.iconColor !== undefined && !/^[0-9A-F]{6}$/.test(agent.iconColor)) throw new Error(`agents/${key}.json: iconColor must be 6 hex digits`);
  // How the words are sent; agents take them as send_to_agent's message, other plugins say otherwise in "send".
  agent.send = {
    action: "send_to_agent", field: "message", stripPeriod: false,
    sending: `Sending to ${agent.agent}...`, sent: `Sent to ${agent.agent}`, ...agent.send,
  };
  return agent;
}

export function packageJson(base, agent) {
  const pkg = structuredClone(base);
  pkg.name = agent.app.toLowerCase();
  pkg.version = agent.version;
  pkg.pebble.displayName = agent.app;
  pkg.pebble.uuid = agent.uuid;
  pkg.pebble.usesPermissions = [
    { name: "InvokeAction", plugin: agent.plugin, reason: `To send what you say to ${agent.agent}`, required: true },
  ];
  return pkg;
}

export function generate(key, { screenshotText } = {}) {
  const agent = loadAgent(key);
  const out = join(ROOT, "build", screenshotText ? `${key}-screenshot` : key);
  // waf's own output (build/, .lock-waf*) is kept so an unchanged project isn't rebuilt from scratch.
  if (existsSync(out)) {
    for (const name of readdirSync(out)) {
      if (name !== "build" && !name.startsWith(".lock-waf")) rmSync(join(out, name), { recursive: true });
    }
  }
  cpSync(join(ROOT, "watch"), out, { recursive: true });
  const base = JSON.parse(readFileSync(join(ROOT, "watch", "package.json"), "utf8"));
  writeFileSync(join(out, "package.json"), JSON.stringify(packageJson(base, agent), null, 2) + "\n");
  writeFileSync(join(out, "src", "c", "agent.h"),
    `#pragma once\n#define AGENT_NAME ${JSON.stringify(agent.agent)}\n#define AGENT_COLOR GColorFromHEX(0x${agent.color})\n` +
    `#define SENDING_TITLE ${JSON.stringify(agent.send.sending)}\n#define SENT_TITLE ${JSON.stringify(agent.send.sent)}\n` +
    (screenshotText ? `#define SCREENSHOT_TEXT ${JSON.stringify(screenshotText)}\n` : ""));
  writeFileSync(join(out, "src", "pkjs", "agent.js"),
    `module.exports = ${JSON.stringify({ app: agent.app, agent: agent.agent, plugin: agent.plugin, color: agent.color, send: agent.send, read: agent.read || null })};\n`);
  mkdirSync(join(out, "resources", "images"), { recursive: true });
  copyFileSync(join(ROOT, "agents", `${key}.png`), join(out, "resources", "images", "menu_icon.png"));
  console.log(out);
  return out;
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  if (!process.argv[2]) {
    console.error("usage: node tools/variant.mjs <agent>   (a file name in agents/, e.g. muse)");
    process.exit(2);
  }
  generate(process.argv[2]);
}
