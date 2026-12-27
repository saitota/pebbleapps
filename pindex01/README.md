# Pindex01

The simplest, fastest way to take a note on a Pebble. Say something to your watch and it is saved to Index in the Pebble app: Reminders, Notes to self, or your Shopping list.

There is no phone app, server or API key. Speech recognition and saving both happen inside the Pebble app.

Store: https://apps.repebble.com/f66204c41f574cf3a227c462

## Usage

1. Turn on Index in the Pebble app.
2. Install Pindex01. The Pebble app asks for permission to save Index notes and to add Index reminders and list items. Allow both.
3. On the watch, open Settings > Quick Launch and assign Pindex01 to the slots you want, such as holding or pressing Up.
4. To change what a slot does, pick a mode on the Pindex01 settings page. By default, the Up, Select and Down slots use the same mode as those buttons inside the app.
5. Use the shortcut on your watchface and recording starts right away. Press Select to stop. Once saved, the watch vibrates, shows where it went and what you said for 3 seconds, then closes the app. With the confirmation screen on, it shows only where it went.

| Quick Launch slot | Default mode |
|---|---|
| Hold or press Up | Inherit: same as the Up button in the app (Reminders) |
| Hold Select | Inherit: same as the Select button in the app (Notes to self) |
| Hold or press Down | Inherit: same as the Down button in the app (Shopping list) |
| Hold Back, or a button combination | Notes to self |

- Items go wherever Index is set to send them in the Pebble app, such as Google Tasks.
- Reminders and Shopping list items are saved without a trailing period ("." or "。").
- If a reminder contains a date or time in English ("tomorrow at 9am", "in 2 hours"), it is set for then. The date stays in the text as well. If no date can be read, the reminder is saved without one.

## Settings

Open the Pindex01 settings in the Pebble app.

- **Quick Launch**: the mode each Quick Launch slot starts recording in. "Just open Pindex01" opens the app without recording. "Inherit", the default for the Up, Select and Down slots, follows the same button inside the app.
- **Buttons in Pindex01**: the mode of the Up, Select and Down buttons when you open Pindex01 from the app menu. The defaults are Reminders, Notes to self and Shopping list. A button set to None does nothing.
- **Confirm before saving**: shows what you said before saving it, on the standard PebbleOS confirmation screen. Select saves, Back lets you say it again, and Back once more cancels.

## Files

| File | Role |
|---|---|
| `watch/src/c/main.c` | Home screen, recording (`dictation_session_*`) and results |
| `watch/src/pkjs/request.js` | The `Pebble.invokeAction` call for each destination, and error messages |
| `watch/src/pkjs/settings.js` | Reads and writes the settings |
| `watch/src/pkjs/index.js` | AppMessage with the watch, and messages with the settings page |
| `watch/config.html` | Settings page, bundled in the pbw |
| `tools/icons.py` | Draws the icon PNGs |

## Commands

```sh
task test      # Unit tests for PebbleKit JS
task build     # Build the pbw
task install   # Install on the watch through the phone (adb)
task emulator  # Run in the emulator (PLATFORM=gabbro etc.)
task icons     # Redraw the icons
```

## Limitations

- Runs on Pebble Time 2 (emery) and Pebble Round 2 (gabbro). Only Round 2 has been tested on a real watch.
- Only Select stops a recording. The recording screen belongs to PebbleOS and apps can't change it.
- Reminder dates work in English only, because the Pebble app reads only English dates.
- Needs Pebble app 2.0.0 or later, for `invokeAction` in Plugins.

See [`PLAN.md`](./PLAN.md) (in Japanese) for the design.
