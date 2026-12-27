var TRAILING_PERIOD = /[\s。．.｡]+$/;
var TIMEOUT_MS = 10000;
var TIME_FIELD = "date_time_human";

var DESTINATIONS = [
  {
    name: "Reminders",
    plugin: "00000000-0000-0000-0002-000000000004",
    action: "create_reminder",
    field: "message",
    withTime: true,
    stripPeriod: true,
    args: {}
  },
  {
    name: "Notes to self",
    plugin: "00000000-0000-0000-0002-000000000003",
    action: "create_note",
    field: "text",
    stripPeriod: false,
    args: {}
  },
  {
    name: "Shopping list",
    plugin: "00000000-0000-0000-0002-000000000005",
    action: "create_list_item",
    field: "message",
    stripPeriod: true,
    args: { list_name: "shopping" }
  }
];

var ERROR_TEXTS = {
  PLUGIN_UNAVAILABLE: "Turn on Index in the Pebble app",
  PERMISSION_DENIED: "Allow Pindex01 in the Pebble app"
};

function buildRequest(dest, text) {
  var destination = DESTINATIONS[dest];
  if (!destination || typeof text !== "string") return null;
  var value = destination.stripPeriod ? text.replace(TRAILING_PERIOD, "").trim() : text.trim();
  if (!value) return null;
  var args = Object.assign({}, destination.args);
  args[destination.field] = value;
  if (destination.withTime) args[TIME_FIELD] = value;
  return { plugin: destination.plugin, action: destination.action, args: args, timeoutMs: TIMEOUT_MS };
}

// The Pebble app finds the time inside the whole sentence, but rejects the call with INVALID_ARGS when there is none.
// Only INVALID_ARGS comes before anything is saved; UNKNOWN can follow a save, so retrying it could duplicate the reminder.
function retryWithoutTime(call, result) {
  if (!result || result.ok || result.code !== "INVALID_ARGS" || !(TIME_FIELD in call.args)) return null;
  var args = Object.assign({}, call.args);
  delete args[TIME_FIELD];
  return Object.assign({}, call, { args: args });
}

function describe(result) {
  if (result && result.ok) return result.text || "Saved";
  var code = (result && result.code) || "UNKNOWN";
  return ERROR_TEXTS[code] || code;
}

var DESTINATION_NAMES = DESTINATIONS.map(function (destination) { return destination.name; });

var NONE = 255;
var INHERIT = 254;

module.exports = {
  DESTINATION_NAMES: DESTINATION_NAMES,
  NONE: NONE,
  INHERIT: INHERIT,
  buildRequest: buildRequest,
  retryWithoutTime: retryWithoutTime,
  describe: describe
};
