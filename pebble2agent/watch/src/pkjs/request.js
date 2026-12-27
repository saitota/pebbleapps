// Stated here rather than left to the Pebble app's default, because the watch's reply timeout is set just above it.
var TIMEOUT_MS = 20000;
var TRAILING_PERIOD = /[\s。．.｡]+$/;

function build(agent, text) {
  if (typeof text !== "string") return null;
  var value = agent.send.stripPeriod ? text.replace(TRAILING_PERIOD, "").trim() : text.trim();
  if (!value) return null;
  var args = {};
  args[agent.send.field] = value;
  return { plugin: agent.plugin, action: agent.send.action, args: args, timeoutMs: TIMEOUT_MS };
}

// Only for agents whose plugin has an action that reads the agent's latest reply. Without chatId it
// reads the plugin's default bot.
function buildRead(agent, chatId) {
  var args = { limit: 1 };
  if (chatId) args.chat_id = chatId;
  return { plugin: agent.plugin, action: agent.read, args: args, timeoutMs: TIMEOUT_MS };
}

// The bot the plugin sent to, which differs from the default when the message names one ("tell work bot to …").
function sentTo(result) {
  try {
    var sent = JSON.parse(result.semanticResult);
    return sent && sent.contactId ? { id: String(sent.contactId), name: sent.recipientName || "" } : null;
  } catch (e) {
    return null;
  }
}

// read_grok_bot answers "<bot>: <reply>", or "<bot> has no replies yet.".
function readOf(result) {
  if (!result || !result.ok || typeof result.text !== "string") return null;
  var empty = / has no replies yet\.$/.exec(result.text);
  if (empty) return { bot: result.text.slice(0, empty.index), text: "" };
  var colon = result.text.indexOf(": ");
  return colon < 0 ? { bot: "", text: result.text } : { bot: result.text.slice(0, colon), text: result.text.slice(colon + 2) };
}

function fitBytes(text, maxBytes) {
  var chars = Array.from(text), bytes = 0, out = "";
  for (var i = 0; i < chars.length; i++) {
    var code = chars[i].codePointAt(0);
    var size = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
    if (bytes + size > maxBytes - 3) return out + "…";
    bytes += size;
    out += chars[i];
  }
  return out;
}

function installed(agent, plugins) {
  return Array.isArray(plugins) && plugins.some(function (plugin) { return plugin.uuid === agent.plugin; });
}

function describeError(agent, result) {
  var code = result.code || "UNKNOWN";
  if (code === "PERMISSION_DENIED") return "Allow " + agent.app + " to use " + agent.agent + " in the Pebble app";
  // The plugin may have sent it already, and its contract is to never resend automatically.
  if (code === "TIMEOUT") return agent.agent + " didn't answer. Check " + agent.agent + " before sending again";
  return result.message || code;
}

module.exports = {
  build: build, buildRead: buildRead, sentTo: sentTo, readOf: readOf, fitBytes: fitBytes, installed: installed,
  describeError: describeError
};
