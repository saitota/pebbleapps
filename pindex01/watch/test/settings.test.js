const test = require("node:test");
const assert = require("node:assert/strict");
const { load, save } = require("../src/pkjs/settings");

const DEFAULTS = { confirm: false, buttons: [0, 1, 2], quick: [254, 254, 254, 1, 254, 254, 1, 1] };

function storage(initial) {
  const items = { ...initial };
  return {
    getItem: (key) => (key in items ? items[key] : null),
    setItem: (key, value) => { items[key] = value; },
  };
}

test("defaults: no confirm, UP reminder, SELECT note, DOWN shopping; Quick Launch on Up, Select and Down inherits them", () => {
  assert.deepEqual(load(storage()), DEFAULTS);
});

test("broken or out-of-range values fall back to the defaults", () => {
  assert.deepEqual(load(storage({ settings: "{" })), DEFAULTS);
  assert.deepEqual(load(storage({ settings: '{"buttons":[0,3,1]}' })).buttons, [0, 1, 2]);
  assert.deepEqual(load(storage({ settings: '{"buttons":[1,1]}' })).buttons, [0, 1, 2]);
  assert.deepEqual(load(storage({ settings: '{"buttons":[254,1,2]}' })).buttons, [0, 1, 2]);
  assert.deepEqual(load(storage({ settings: '{"quick":[0,1,2,1,1,1,1,3]}' })).quick, DEFAULTS.quick);
});

test("a button in the app can be left unassigned", () => {
  assert.deepEqual(save(storage(), { buttons: [255, 1, 255] }).buttons, [255, 1, 255]);
});

test("each Quick Launch slot keeps its own mode, or just opens the app", () => {
  assert.deepEqual(save(storage(), { quick: [1, 1, 1, 1, 2, 0, 255, 1] }).quick, [1, 1, 1, 1, 2, 0, 255, 1]);
});

test("save merges one change into what is stored", () => {
  const store = storage();
  save(store, { buttons: [1, 1, 2] });
  assert.deepEqual(save(store, { confirm: true }), { confirm: true, buttons: [1, 1, 2], quick: DEFAULTS.quick });
  assert.deepEqual(load(store).buttons, [1, 1, 2]);
});
