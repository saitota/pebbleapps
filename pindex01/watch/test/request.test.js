const test = require("node:test");
const assert = require("node:assert/strict");
const { buildRequest, retryWithoutTime, describe } = require("../src/pkjs/request");

test("reminder drops the trailing period and lets the Pebble app find the time in it", () => {
  assert.deepEqual(buildRequest(0, "Buy milk tomorrow at 9am."), {
    plugin: "00000000-0000-0000-0002-000000000004",
    action: "create_reminder",
    args: { message: "Buy milk tomorrow at 9am", date_time_human: "Buy milk tomorrow at 9am" },
    timeoutMs: 10000,
  });
  assert.equal(buildRequest(0, "会社に電話する。").args.message, "会社に電話する");
});

test("reminder without a time is sent again without one", () => {
  const call = buildRequest(0, "Call mom");
  const failed = { ok: false, code: "INVALID_ARGS", message: "Failed to parse time" };
  assert.deepEqual(retryWithoutTime(call, failed), {
    plugin: "00000000-0000-0000-0002-000000000004",
    action: "create_reminder",
    args: { message: "Call mom" },
    timeoutMs: 10000,
  });
  assert.equal("date_time_human" in call.args, true);
  assert.equal(retryWithoutTime(call, { ok: true, text: "Reminder created" }), null);
  assert.equal(retryWithoutTime(call, { ok: false, code: "UNKNOWN" }), null);
  assert.equal(retryWithoutTime(call, { ok: false, code: "TIMEOUT" }), null);
  assert.equal(retryWithoutTime(call, { ok: false, code: "PERMISSION_DENIED" }), null);
  assert.equal(retryWithoutTime(buildRequest(1, "Call mom"), failed), null);
});

test("note keeps the text as spoken", () => {
  assert.deepEqual(buildRequest(1, "生卵100個。 "), {
    plugin: "00000000-0000-0000-0002-000000000003",
    action: "create_note",
    args: { text: "生卵100個。" },
    timeoutMs: 10000,
  });
});

test("shopping goes to the shopping list without the period", () => {
  assert.deepEqual(buildRequest(2, "Milk."), {
    plugin: "00000000-0000-0000-0002-000000000005",
    action: "create_list_item",
    args: { list_name: "shopping", message: "Milk" },
    timeoutMs: 10000,
  });
  assert.equal(buildRequest(2, "長ネギ．").args.message, "長ネギ");
  assert.equal(buildRequest(2, " ﾈｷﾞ｡").args.message, "ﾈｷﾞ");
});

test("unknown destination or empty text is not sent", () => {
  assert.equal(buildRequest(3, "x"), null);
  assert.equal(buildRequest(1, "  "), null);
  assert.equal(buildRequest(1, undefined), null);
  assert.equal(buildRequest(0, "。"), null);
});

test("describe explains what to fix", () => {
  assert.equal(describe({ ok: true, text: "Reminder created" }), "Reminder created");
  assert.equal(describe({ ok: true }), "Saved");
  assert.equal(describe({ ok: false, code: "PLUGIN_UNAVAILABLE" }), "Turn on Index in the Pebble app");
  assert.equal(describe({ ok: false, code: "PERMISSION_DENIED" }), "Allow Pindex01 in the Pebble app");
  assert.equal(describe({ ok: false, code: "TIMEOUT" }), "TIMEOUT");
});
