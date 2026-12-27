var agent = require("./agent");
var request = require("./request");

// The watch inbox is 512 bytes; 100 characters stay under it even at 4 bytes each.
var RESULT_MAX_CHARS = 100;
var RETRY_MS = 1000;
// The watch inbox holds a 1024-byte reply and a 64-byte bot name.
var REPLY_MAX_BYTES = 1000;
var FROM_MAX_BYTES = 60;
var POLL_MS = 4000;
var WAIT_MS = 120000;

var CONFIRM_KEY = "confirm";

var lastId = null;

function send(message, retries) {
  Pebble.sendAppMessage(message, null, function () {
    if (retries > 0) setTimeout(function () { send(message, retries - 1); }, RETRY_MS);
  });
}

function confirmEnabled() {
  return localStorage.getItem(CONFIRM_KEY) === "true";
}

function sendConfirm() {
  send({ CONFIRM: confirmEnabled() ? 1 : 0 }, 1);
}

function reply(id, ok, text, wait, from) {
  var message = { ID: id, OK: ok ? 1 : 0, WAIT: wait ? 1 : 0, RESULT: Array.from(text).slice(0, RESULT_MAX_CHARS).join("") };
  if (from) message.FROM = request.fitBytes(from, FROM_MAX_BYTES);
  send(message, 2);
}

function readReply(chatId) {
  return Pebble.invokeAction(request.buildRead(agent, chatId)).then(request.readOf, function () { return null; });
}

// Reading is not sending, so checking again until the reply changes is safe.
function waitForReply(id, chatId, before, deadline) {
  if (Date.now() > deadline) return send({ ID: id, REPLY: "" }, 2);
  setTimeout(function () {
    readReply(chatId).then(function (read) {
      var text = read && read.text;
      if (text && text !== before) {
        return send({ ID: id, REPLY: request.fitBytes(text, REPLY_MAX_BYTES), FROM: request.fitBytes(read.bot, FROM_MAX_BYTES) }, 2);
      }
      waitForReply(id, chatId, before, deadline);
    });
  }, POLL_MS);
}

Pebble.addEventListener("appmessage", function (e) {
  var id = e.payload.ID;
  // The watch resends when its outbox fails; the first copy may have arrived anyway.
  if (id === lastId) return;
  lastId = id;
  var call = request.build(agent, e.payload.TEXT);
  if (!call) return reply(id, false, "Nothing to send");
  if (typeof Pebble.invokeAction !== "function") return reply(id, false, "Update the Pebble app");
  if (!request.installed(agent, Pebble.enumeratePlugins())) {
    return reply(id, false, "Install the " + agent.agent + " plugin in the Pebble app");
  }
  // Read the latest reply alongside sending, so a new one can be told from the one already there.
  var before = agent.read ? readReply() : null;
  Pebble.invokeAction(call).then(function (result) {
    if (!result.ok) {
      console.log("send_to_agent failed: " + JSON.stringify(result));
      return reply(id, false, request.describeError(agent, result));
    }
    var target = request.sentTo(result);
    reply(id, true, "", !!agent.read, agent.read && target && target.name);
    if (!before) return;
    before.then(function (first) {
      // The reply read before sending is the default bot's; a bot named in the message needs its own.
      var same = !target || (first && first.bot === target.name);
      var start = same ? Promise.resolve(first) : readReply(target.id);
      start.then(function (read) {
        waitForReply(id, target && target.id, read && read.text, Date.now() + WAIT_MS);
      });
    });
  });
});

Pebble.addEventListener("ready", sendConfirm);

Pebble.addEventListener("configmessage", function (e) {
  var message = e.data || {};
  if (message.type === "set") {
    localStorage.setItem(CONFIRM_KEY, String(message.confirm === true));
    sendConfirm();
  }
  e.respond({ app: agent.app, color: agent.color, confirm: confirmEnabled() });
});
