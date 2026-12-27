# pebble2agent

A template for watchapps that send what you say to an AI agent or a task service in one go. Each app sends to exactly one place.

| App | Sends to | Official Pebble plugin it uses |
|---|---|---|
| [Pebble2Muse](https://apps.repebble.com/9b749c105e7848f8a7b813ce) | Muse | Muse (`b8346592-cd59-4b83-9185-87d94e0734b0`) |
| [Pebble2Claude](https://apps.repebble.com/ecb3f69cbc5e478d8796b61f) | Claude | Claude (`0d33014e-5d56-42ea-9665-3ebf182b4cfb`) |
| [Pebble2ChatGPT](https://apps.repebble.com/880bfbe837304dac89ab37f6) | ChatGPT | ChatGPT (`3f97d5c5-bc28-48ba-b4af-e7ad7f6000f0`) |
| [Pebble2GrokBot](https://apps.repebble.com/d9952e0ac26a4a85960234e7) | Grok Bot (replies are shown on the watch) | Grok Bot (`80ee6780-856f-411f-954b-4553ba7f2af8`) |
| [Pebble2GoogleTasks](https://apps.repebble.com/0f3dcd2b60ed4a5689a271fc) | Google Tasks (My Tasks, no due date, trailing period removed) | `create_reminder` of Google Tasks & Keep (`a7c6e4b2-874a-4f08-9d7f-0a98e53c6b41`) |

The apps call `send_to_agent` in the official Pebble plugins, unless the table says otherwise. The plugins also handle signing in, so the apps hold no credentials or API keys.

## Usage

This uses Pebble2Muse as the example. The other apps work the same way with a different agent.

1. Install the Muse plugin in the Pebble app and sign in to Muse in the plugin's settings. Choose which chat to send to there as well.
2. Install Pebble2Muse. The Pebble app asks for permission to send data to Muse. Allow it.
3. On the watch, open Settings > Quick Launch and assign Pebble2Muse to any slot.
4. Use the shortcut and recording starts right away. Press Select to stop. The watch shows your words while sending. Once sent, the heading switches to white text on the agent's color, the watch vibrates, and the app closes after 3 seconds.
5. If sending fails, the watch shows why. Press Select to record again or Back to close.

- There is no confirmation screen by default. Turn on "Confirm before sending" in the app's settings in the Pebble app to see the standard PebbleOS confirmation screen first. Select sends, and Back lets you say it again.
- The plugin's settings decide where messages go:
  - Muse: the chat chosen under "Hold to speak" (Main chat by default)
  - Claude: the "Hold to speak" setting. Claude Duet if you have it, otherwise a new chat each time. You can also pin a chat or a Claude Code session.
  - ChatGPT: the "Hold to speak" setting. Dot if you have it, otherwise a new chat each time. You can also pin a chat or a Codex session.
  - Grok Bot: the bot chosen under "Hold to speak"
  - Google Tasks: My Tasks. The plugin's only setting is the Google sign-in. The plugin can also save to Google Keep, but Pebble2GoogleTasks uses only Tasks.
- Replies are shown on the watch if the plugin has an action for reading them, which today means only Grok Bot:
  - After sending, the watch shows "Waiting for reply..." while the phone checks the latest reply every 4 seconds. When it differs from the one before sending, the watch vibrates and shows it.
  - The sent screen says "Sent to" and the bot it went to, and the reply is headed with the name of the bot that answered. If you name a bot ("Tell work chat to ..."), the reply is read from the bot the plugin sent to.
  - Up and Down scroll, and Back closes. After 2 minutes without a reply, the watch shows "No reply yet".
- Other agents' replies don't appear in the app, because their plugins only confirm that the message was received. Read them in the agent's own app.
- When it is unclear whether a message arrived, such as after a timeout, the app does not resend it. Check the agent's app before sending again.

## Adding an agent

1. Add `agents/<key>.json`.

   | Field | Value |
   |---|---|
   | `app` | App name, following the agent's own spelling |
   | `agent` | Agent name shown on the watch |
   | `version` | Store version, as `major.minor.0` |
   | `uuid` | A new one from `uuidgen` |
   | `plugin` | The plugin's uuid |
   | `color` | Color of the icon's mark, the app's heading and the settings page. One of Pebble's 64 colors in hex, where each channel is 00, 55, AA or FF. |
   | `iconColor` | Optional. The service's exact color, for the icons only. |
   | `read` | Optional. The plugin's action for reading replies (`read_grok_bot` for Grok Bot). |
   | `send` | Optional, for plugins that aren't agents, such as Google Tasks. The action to call, the argument that takes the words, whether to remove a trailing period, and the screen headings. |

2. Add a mark that traces the agent's app icon to `MARKS` in `tools/icons.mjs`: `strokeMark` for lines, `raysMark` for rays, `faceMark` for a circle with holes. If shapes can't draw it, trace the app icon's PNG into `tools/marks/<key>.json` with `node tools/trace.mjs` and use `maskMark`.
3. Draw the icons with `task icons AGENT=<key>`. They show the mark next to a watch. The watch menu icon goes to `agents/<key>.png` and the store icons to `store/<key>/`.
4. Write the store description in `store/<key>/description.txt`, in line with the other agents.
5. Run `task screenshots AGENT=<key>` to capture the sent screen in the emulator for all 6 platforms, into `store/<key>/`.
6. Try it on a watch with `task install AGENT=<key>`, then publish it with `task publish AGENT=<key> NOTES="First release"`.

## Files

| File | Role |
|---|---|
| `agents/*.json`, `agents/*.png` | Each agent's app name, uuid, plugin and color, and its watch menu icon |
| `watch/` | Template of the SDK project. `tools/variant.mjs` creates `src/c/agent.h` and `src/pkjs/agent.js`. |
| `watch/src/c/main.c` | Recording (`dictation_session_*`), results and the reply screen |
| `watch/src/pkjs/request.js` | Calls to `send_to_agent` and the action that reads replies, and error messages |
| `watch/src/pkjs/index.js` | AppMessage with the watch (never sends the same recording twice), and messages with the settings page |
| `watch/config.html` | Settings page, bundled in the pbw. Only has "Confirm before sending". |
| `tools/variant.mjs` | Creates the project in `build/<key>/`, with its icon and a `package.json` holding the app name, uuid and `InvokeAction` permission |
| `tools/icons.mjs` | Draws the icon PNGs |
| `tools/trace.mjs`, `tools/marks/` | Marks that shapes can't draw, traced from app icons |
| `tools/screenshots.mjs` | Captures store screenshots, using a build that opens on the sent screen |
| `tools/publish.mjs` | Publishes to the store with the description, icons and screenshots in `store/<key>/`. From the second time on, it adds a release and replaces the store's screenshots. The description is sent only the first time, so edit it later in the [Developer Dashboard](https://developer.repebble.com/dashboard). |

## Commands

```sh
task test                            # Unit tests
task build AGENT=muse                # Build the pbw (build/muse/build/muse.pbw)
task install AGENT=muse              # Install on the watch through the phone (adb)
task emulator AGENT=muse             # Run in the emulator (PLATFORM=gabbro etc.)
task icons AGENT=muse                # Redraw the icons
task screenshots AGENT=muse          # Capture store screenshots
task publish AGENT=muse NOTES="..."  # Publish to the store
```

## Limitations

- Runs on Pebbles with a microphone: basalt, chalk, diorite, emery, flint and gabbro.
- Only Select stops a recording. The recording screen belongs to PebbleOS and apps can't change it.
- Needs Pebble app 2.0.0 or later and the plugin for the service.
- The plugins use the services' private APIs, so a change on the service's side can stop messages from being sent.

## References

- [Using and Writing Plugins](https://developer.repebble.com/guides/plugins/preview/): the `agent` category, `InvokeAction`, `Pebble.invokeAction`, `Pebble.enumeratePlugins`
- [coredevices/pebble-apps `01f89af`](https://github.com/coredevices/pebble-apps/tree/01f89af): the Muse, Claude, ChatGPT and Grok Bot plugins
