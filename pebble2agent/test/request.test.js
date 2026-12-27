const test = require("node:test");
const assert = require("node:assert/strict");
const { build, buildRead, sentTo, readOf, fitBytes, installed, describeError } = require("../watch/src/pkjs/request");

const MUSE = {
  app: "Pebble2Muse", agent: "Muse", plugin: "b8346592-cd59-4b83-9185-87d94e0734b0",
  send: { action: "send_to_agent", field: "message", stripPeriod: false },
};
const TASKS = {
  app: "Pebble2GoogleTasks", agent: "Google Tasks", plugin: "a7c6e4b2-874a-4f08-9d7f-0a98e53c6b41",
  send: { action: "create_reminder", field: "title", stripPeriod: true },
};

test("sends the transcription as is, to the plugin's default chat", () => {
  assert.deepEqual(build(MUSE, " 明日の予定を教えて。 "), {
    plugin: MUSE.plugin,
    action: "send_to_agent",
    args: { message: "明日の予定を教えて。" },
    timeoutMs: 20000,
  });
});

test("a plugin other than an agent gets its own action and field, without the trailing period", () => {
  assert.deepEqual(build(TASKS, "牛乳を買う。"), {
    plugin: TASKS.plugin,
    action: "create_reminder",
    args: { title: "牛乳を買う" },
    timeoutMs: 20000,
  });
  assert.deepEqual(build(TASKS, "Buy milk.").args, { title: "Buy milk" });
  assert.equal(build(TASKS, "。"), null);
});

test("nothing to send", () => {
  assert.equal(build(MUSE, "  "), null);
  assert.equal(build(MUSE, undefined), null);
});

test("knows whether the agent's plugin is installed", () => {
  assert.equal(installed(MUSE, [{ uuid: "other" }, { uuid: MUSE.plugin }]), true);
  assert.equal(installed(MUSE, [{ uuid: "other" }]), false);
  assert.equal(installed(MUSE, undefined), false);
});

test("errors", () => {
  assert.equal(describeError(MUSE, { ok: false, code: "PERMISSION_DENIED", message: "x" }), "Allow Pebble2Muse to use Muse in the Pebble app");
  assert.equal(describeError(MUSE, { ok: false, code: "TIMEOUT" }), "Muse didn't answer. Check Muse before sending again");
  assert.equal(describeError(MUSE, { ok: false, code: "AUTH_REQUIRED", message: "Sign in to Muse in plugin settings." }),
    "Sign in to Muse in plugin settings.");
  assert.equal(describeError(MUSE, { ok: false, code: "RATE_LIMITED" }), "RATE_LIMITED");
});

test("reads the latest reply for agents that can", () => {
  const GROK = { plugin: "80ee6780-856f-411f-954b-4553ba7f2af8", read: "read_grok_bot" };
  assert.deepEqual(buildRead(GROK), { plugin: GROK.plugin, action: "read_grok_bot", args: { limit: 1 }, timeoutMs: 20000 });
  assert.deepEqual(buildRead(GROK, "bot-7").args, { limit: 1, chat_id: "bot-7" });
  assert.deepEqual(readOf({ ok: true, text: "Work bot: Done: booked for 10am" }), { bot: "Work bot", text: "Done: booked for 10am" });
  assert.deepEqual(readOf({ ok: true, text: "Work bot has no replies yet." }), { bot: "Work bot", text: "" });
  assert.equal(readOf({ ok: false, code: "TIMEOUT" }), null);
});

test("knows which bot a message went to", () => {
  const semanticResult = JSON.stringify({ type: "MESSAGE_SENT", recipientName: "Work bot", text: "hi ⌚", contactId: "bot-7" });
  assert.deepEqual(sentTo({ ok: true, text: "Message sent to Work bot.", semanticResult }), { id: "bot-7", name: "Work bot" });
  assert.equal(sentTo({ ok: true, text: "Sent" }), null);
  assert.equal(sentTo({ ok: true, semanticResult: "{" }), null);
});

test("a reply is cut to fit the watch, counting UTF-8 bytes", () => {
  assert.equal(fitBytes("短い返事", 1000), "短い返事");
  const cut = fitBytes("あ".repeat(400), 1000);
  assert.ok(Buffer.byteLength(cut) <= 1000);
  assert.ok(cut.endsWith("…"));
});
