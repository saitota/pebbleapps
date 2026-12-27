# AGENTS.md

Pebble watchapps and tools for the Pebble Index 01 ring. Each directory is independent and there is no shared build. Every app does a single thing; keep it that way.

| Directory | What it is | Ships to |
|---|---|---|
| `pindex01/` | Saves what you say to Index in the Pebble app | Pebble store |
| `pebble2agent/` | Template for apps that send what you say to an AI agent or similar. One app per destination. | Pebble store |
| `pexel-camera/` | Shows the Pixel Camera viewfinder on the watch. A watchapp plus an Android app. | GitHub Releases |
| `pebble-index01-slackhook/` | Go function that posts Index 01 voice notes to Slack and has Claude answer questions | Google Cloud |

## Commands

Run these in each project's directory. `task` lists everything.

```sh
task test                                    # In every directory
task build                                   # pebble2agent needs AGENT=<key>
task install                                 # Installs on a real watch through a phone connected over USB
task emulator PLATFORM=gabbro

node --test test/request.test.js             # A single file (pebble2agent/, pindex01/watch/)
./gradlew testDebugUnitTest --tests '*FramingTest'   # pexel-camera/android/
go test -run TestName ./...                  # pebble-index01-slackhook/
```

`build`, `install` and `emulator` are for the watchapps, which need pebble-tool and the Pebble SDK. `pexel-camera` also needs the Android SDK and JDK 17.

## How it works

- In `pindex01` and `pebble2agent`, C (`watch/src/c/main.c`) handles recording and display, and PebbleKit JS (`watch/src/pkjs/`) calls `Pebble.invokeAction`. Plugins in the Pebble app handle signing in and saving, so the apps hold no API keys.
- The watch and phone talk over AppMessage. The keys are `messageKeys` in `watch/package.json`.
- `tools/variant.mjs` generates `pebble2agent/build/<key>/` from `watch/` and `agents/<key>.json`. Edit `watch/` and `agents/`, never `build/`. `src/c/agent.h` and `src/pkjs/agent.js` are generated too.
- When it is unclear whether a message arrived, such as after a timeout, `pebble2agent` does not resend it, so nothing is sent twice.
- In `pexel-camera`, the `messageKeys` numbers must match `Protocol.kt`, which `ProtocolTest` checks. Pixel Camera's view IDs belong only in `CameraA11yService.kt`.
- `pebble-index01-slackhook` serializes writes to the shared Claude session with an in-process lock, which relies on `--max-instances=1`.

## Releasing to the Pebble store (pindex01, pebble2agent)

1. Bump `version`: in `watch/package.json` for `pindex01`, in `agents/<key>.json` for `pebble2agent`. Make sure `task test` and `task build` pass.
2. Check that `pebble login --status` says `Developer link: linked`. If not, run `pebble login`, which needs a sign-in in the browser.
3. Publish, with release notes in English.
   - In `pindex01/watch`: `pebble publish --non-interactive --is-published --no-gif-all-platforms --release-notes "<notes>"`. Add `--screenshots <png>... --replace-screenshots` only when replacing the screenshots.
   - In `pebble2agent`: `task publish AGENT=<key> NOTES="<notes>"`
4. Check with the store API that the version went up and that the number of screenshots and `source` did not change. `<id>` is the end of the store URL, and `t` avoids the CDN cache.

   ```sh
   curl -s "https://appstore-api.repebble.com/api/v1/apps/id/<id>?hardware=gabbro&t=$RANDOM" | python3 -c "import json,sys; a=json.load(sys.stdin)['data'][0]; print(a['title'], a['latest_release']['version'], len(a.get('screenshot_images') or []), repr(a.get('source')))"
   ```

- Without `--non-interactive`, the command stops at a prompt.
- After the first release, `pebble publish` can only send the version, release notes, visibility and replacement screenshots.
- A new app also needs `--name`, `--category`, `--description`, `--screenshots` and `--source`.

## Updating a store description

A release does not change the description. After editing `description.txt` under `store/`, send it with `pebble app-update` (pebble-tool 5.5.0 or later). No version bump is needed.

1. Save the current listing and check that `title` is the app you mean to change.

   ```sh
   pebble app-update --app-id <id> > listing-before.json
   ```

2. Update it.

   ```sh
   pebble app-update --app-id <id> --description "$(cat <description.txt>)"
   ```

3. Run the curl above, printing `a['description']` as well. Check that the new text is there and nothing else changed.

- Only the fields you pass change. `--name`, `--website`, `--source`, `--category`, `--icon-small` and `--icon-large` work too.
- If `app-update` is missing or returns 401, upgrade pebble-tool and run `pebble login` again.

## Releasing Pexel Camera

Work in `pexel-camera/`.

1. Bump `version` in `watch/package.json` and push to main. The APK's `versionName` and `versionCode` come from it.
2. Run `task publish NOTES="<notes>"`. It runs the tests, then attaches the signed APK and the pbw to a GitHub release named `pexel-camera-v<version>`.

The signing key lives in `~/.config/pexel-camera/`. Create it once with `task keystore`. An APK signed with a different key can't update an installed app.

## Conventions

- READMEs, `AGENTS.md` and store text are in English. `PLAN.md` is in Japanese.
