var request = require("./request");

var KEY = "settings";
var DEFAULTS = {
  confirm: false,
  buttons: [0, 1, 2],
  quick: [254, 254, 254, 1, 254, 254, 1, 1]
};

function validList(list, length, extra) {
  return Array.isArray(list) && list.length === length && list.every(function (dest) {
    return dest === request.NONE || dest === extra ||
      (dest === Math.floor(dest) && dest >= 0 && dest < request.DESTINATION_NAMES.length);
  });
}

function normalize(value) {
  var settings = value || {};
  return {
    confirm: settings.confirm === true,
    buttons: validList(settings.buttons, DEFAULTS.buttons.length) ? settings.buttons.slice() : DEFAULTS.buttons.slice(),
    quick: validList(settings.quick, DEFAULTS.quick.length, request.INHERIT) ? settings.quick.slice() : DEFAULTS.quick.slice()
  };
}

function load(storage) {
  try {
    return normalize(JSON.parse(storage.getItem(KEY)));
  } catch (e) {
    return normalize(null);
  }
}

function save(storage, changes) {
  var next = normalize(Object.assign(load(storage), changes));
  storage.setItem(KEY, JSON.stringify(next));
  return next;
}

module.exports = { load: load, save: save };
