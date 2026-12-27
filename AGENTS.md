# AGENTS.md

Pebble のウォッチアプリと、Pebble Index 01（指輪）まわりのツールを集めたリポジトリ。ディレクトリごとに独立していて、共通のビルドは無い。どれも1つのことだけをするアプリにする。

| ディレクトリ | 中身 | 出し先 |
|---|---|---|
| `pindex01/` | 話した言葉を Pebble アプリの Index に保存する | Pebble ストア |
| `pebble2agent/` | 話した言葉を AI エージェントなどに送るアプリの雛形。1つの送り先に1アプリ | Pebble ストア |
| `pexel-camera/` | Pixel カメラのファインダーをウォッチに出す。ウォッチアプリと Android アプリの組 | GitHub Releases |
| `pebble-index01-slackhook/` | Index 01 の音声メモを Slack に流し、質問には Claude が答える Go の関数 | Google Cloud |

## コマンド

各ディレクトリで実行する。`task` で一覧が出る。

```sh
task test                                    # どのディレクトリにもある
task build                                   # pebble2agent は AGENT=<key> を付ける
task install                                 # USB でつないだスマホ経由で実機に入れる
task emulator PLATFORM=gabbro

node --test test/request.test.js             # 1ファイルだけ（pebble2agent/、pindex01/watch/）
./gradlew testDebugUnitTest --tests '*FramingTest'   # pexel-camera/android/
go test -run TestName ./...                  # pebble-index01-slackhook/
```

ウォッチアプリには pebble-tool と Pebble SDK、`pexel-camera` には Android SDK と JDK 17 も要る。

## 仕組み

- ウォッチアプリは C（`watch/src/c/main.c`）で録音と表示、PebbleKit JS（`watch/src/pkjs/`）で `Pebble.invokeAction` を呼ぶ。サインインや保存は Pebble アプリのプラグインが受け持ち、アプリは API キーを持たない
- ウォッチとスマホは AppMessage でつながる。キーは `watch/package.json` の `messageKeys`
- `pebble2agent` の `build/<key>/` は、`tools/variant.mjs` が `watch/` と `agents/<key>.json` から作る。直すのは `watch/` と `agents/` で、`build/` は直さない。`src/c/agent.h` と `src/pkjs/agent.js` も生成物
- 送信は届いたか分からないとき（時間切れなど）に送り直さない。二重に送らないため
- `pexel-camera` の `messageKeys` の番号は `Protocol.kt` と揃える（`ProtocolTest` が確かめる）。Pixel カメラの部品の ID は `CameraA11yService.kt` だけに置く
- `pebble-index01-slackhook` は、同じ Claude セッションへの書き込みをプロセス内のロックで直列にしている。`--max-instances=1` が前提

## ストアに出す（pindex01、pebble2agent）

1. 版を上げる。`pindex01` は `watch/package.json`、`pebble2agent` は `agents/<key>.json` の `version`。`task test` と `task build` を通す
2. `pebble login --status` が `Developer link: linked` か確かめる。違えば `pebble login`（ブラウザでのサインインが要る）
3. 出す。リリースノートは英語
   - `pindex01/watch` で `pebble publish --non-interactive --is-published --no-gif-all-platforms --release-notes "<notes>"`。スクリーンショットを替えるときだけ `--screenshots <png>... --replace-screenshots` を足す
   - `pebble2agent` で `task publish AGENT=<key> NOTES="<notes>"`
4. ストアの API で、版が上がり、スクリーンショットの枚数と `source` が変わっていないことを確かめる。`<id>` はストアの URL の末尾で、CDN のキャッシュを避けるために `t` を付ける

   ```sh
   curl -s "https://appstore-api.repebble.com/api/v1/apps/id/<id>?hardware=gabbro&t=$RANDOM" | python3 -c "import json,sys; a=json.load(sys.stdin)['data'][0]; print(a['title'], a['latest_release']['version'], len(a.get('screenshot_images') or []), repr(a.get('source')))"
   ```

- `--non-interactive` を付けないと対話で止まる
- 2回目以降の `pebble publish` で送れるのは、版・リリースノート・公開するか・スクリーンショットの置き換えだけ
- 初めて出すアプリには `--name` `--category` `--description` `--screenshots` `--source` も付ける

## ストアの説明文を書き換える

説明文はリリースでは変わらない。`store/` の `description.txt` を直したら、`pebble app-update`（pebble-tool 5.5.0 以上）で送る。版は上げなくてよい。

1. 今の掲載を保存し、`title` が対象のアプリか確かめる

   ```sh
   pebble app-update --app-id <id> > listing-before.json
   ```

2. 書き換える

   ```sh
   pebble app-update --app-id <id> --description "$(cat <description.txt>)"
   ```

3. 上の curl で `a['description']` も出し、新しい文が入ったことと、ほかの項目が変わっていないことを確かめる

- 渡した項目だけが変わる。`--name` `--website` `--source` `--category` `--icon-small` `--icon-large` も使える
- `app-update` が無い・401 になるときは `uv tool upgrade pebble-tool` と `pebble login` をやり直す

## Pexel Camera を出す

`pexel-camera/` で行う。

1. `watch/package.json` の `version` を上げて main に push する。APK の `versionName` と `versionCode` もここから決まる
2. `task publish NOTES="<notes>"`。テストのあと、署名した APK と pbw を `pexel-camera-v<version>` の GitHub Release に付ける

署名鍵は `~/.config/pexel-camera/` に置く（`task keystore` で最初に1回だけ作る）。別の鍵で署名した APK では、入れてあるアプリを更新できない。

## 規約

- README とストアの文章は英語、`AGENTS.md` と `PLAN.md` は日本語
