var request = require("./request");
var settings = require("./settings");

// The watch inbox is 512 bytes; 60 characters stay under it even at 4 bytes each.
var RESULT_MAX_CHARS = 60;
var RETRY_MS = 1000;

function send(message, retries) {
  Pebble.sendAppMessage(message, null, function () {
    if (retries > 0) setTimeout(function () { send(message, retries - 1); }, RETRY_MS);
  });
}

function sendSettings(current) {
  send({ CONFIRM: current.confirm ? 1 : 0, BUTTONS: current.buttons, QUICK: current.quick }, 1);
}

function reply(ok, text) {
  send({ OK: ok ? 1 : 0, RESULT: Array.from(text).slice(0, RESULT_MAX_CHARS).join("") }, 2);
}

Pebble.addEventListener("ready", function () {
  sendSettings(settings.load(localStorage));
});

Pebble.addEventListener("appmessage", function (e) {
  var call = request.buildRequest(e.payload.DEST, e.payload.TEXT);
  if (!call) {
    reply(false, "Nothing to save");
    return;
  }
  if (typeof Pebble.invokeAction !== "function") {
    reply(false, "Update the Pebble app");
    return;
  }
  Pebble.invokeAction(call).then(function (result) {
    var retry = request.retryWithoutTime(call, result);
    return retry ? Pebble.invokeAction(retry) : result;
  }).then(function (result) {
    if (!result.ok) console.log(call.action + " failed: " + JSON.stringify(result));
    reply(result.ok, request.describe(result));
  });
});

Pebble.addEventListener("configmessage", function (e) {
  var message = e.data || {};
  if (message.type === "set") {
    var saved = settings.save(localStorage, message.settings || {});
    sendSettings(saved);
    e.respond(saved);
    return;
  }
  var current = settings.load(localStorage);
  current.destinations = request.DESTINATION_NAMES;
  current.none = request.NONE;
  current.inherit = request.INHERIT;
  e.respond(current);
});
