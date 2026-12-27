# pindex01 実装計画

Pebble のウォッチで話した言葉を、Pebble アプリの Index（Notes to self / Reminders / Shopping list）に保存する。

## 方針

- ウォッチアプリ（C）と PebbleKit JS だけで作る。スマホのアプリ、サーバ、API キー、インターネットの権限は使わない
- 音声認識はウォッチの `dictation_session_*`。文字起こしは Pebble アプリが行う
- 保存は PebbleKit JS の `Pebble.invokeAction` で、Pebble アプリ内蔵の Index プラグインを呼ぶ
- 保存先はボタンで選ぶ。Index の LLM による振り分けは通らないので、話す言語を問わない

## 構成

```
Pebble (C)                         Pebble アプリ (PebbleKit JS)
┌──────────────────┐  DEST, TEXT  ┌──────────────────────────────┐
│ ボタンで保存先   │ ───────────▶ │ Pebble.invokeAction          │
│ dictation        │              │  Notes / Reminders / Lists   │
│ 結果を表示       │ ◀─────────── │  （Index 内蔵プラグイン）    │
│ 結果をバイブ     │  OK, RESULT  └──────────────────────────────┘
└──────────────────┘
```

| 保存先 | plugin | action | 引数 | 権限 |
|---|---|---|---|---|
| Reminders | `00000000-0000-0000-0002-000000000004` | `create_reminder` | `message` | `WriteIndexReminders` |
| Notes to self | `00000000-0000-0000-0002-000000000003` | `create_note` | `text` | `WriteIndexNotes` |
| Shopping list | `00000000-0000-0000-0002-000000000005` | `create_list_item` | `list_name: "shopping"`, `message` | `WriteIndexReminders` |

- 保存先は Pebble アプリの Index の設定に従う（Google Tasks などを選んでいればそちらに入る）
- `package.json` の `usesPermissions` に2つの権限を `required: true` で書く。SDK 4.44 は既定で `manifestVersion: 2` にする

## PoC の結果（2026-12-11、Pebble Round 2 / Pebble アプリ 2.1.1.3 / Pixel 9 Pro）

| 確かめたこと | 結果 |
|---|---|
| 権限の許可 | インストールすると Pebble アプリが通知と「アプリ」タブのカードで許可を求める。アプリのページで許可できる |
| 日本語の dictation | 「こんにちは。お肉をいっぱい買う。」のように句読点つきで文字になる |
| `create_note` | `{"ok":true,"text":"Saved"}`。Notes to self に入る |
| `create_reminder` | `{"ok":true,"text":"Reminder created"}`。Reminders に入る |
| `create_list_item` | `{"ok":true,"text":"Added to Shopping list"}`。Shopping list に入る |

- Index の画面は、保存してすぐには古い表示のままのことがある。開き直すと出る

## 類似アプリ

同じコンセプトの専用アプリは見つからなかった。

- [Bucky](https://github.com/blacklava2002/Bucky): 同じ `invokeAction` で Index に保存できる多機能アシスタント。保存先は英語の言い回し（"take a note"、"remind me"）で振り分ける
- Brain Dump、Tiny Agent、Simple Notes など: Index には保存しない

## MVP

対象は emery / gabbro。実機で確かめるのは Round 2。

### ウォッチ（`src/c`）

- 基本の使い方はクイックランチ。ウォッチの Quick Launch のどの枠（長押し・短押し・同時押し）から開かれたかを `launch_get_quick_launch_action()` と `launch_button()` で知り、設定ページでその枠に選んだモードで録音を始め、保存したら閉じる。枠を「アプリを開くだけ」にもできる
- ホーム（アプリ一覧から開いたとき）: 右端のボタンの横に、割り当てた保存先（既定は上 = Reminder、真ん中 = Note、下 = Shopping）を出す。ボタンを押すとすぐ録音を始める。クイックランチの設定とは別
- 録音は `dictation_session_*`。録音を止めるのは真ん中だけ（PebbleOS の画面で、アプリからは変えられない）
- 確認画面は既定では出さない。設定で Confirm をオンにすると、PebbleOS 標準の確認画面（`dictation_session_enable_confirmation`）を出す。真ん中で保存、戻るで言い直し、もう一度戻るで取り消し
- 保存中は「Saving」。結果を受け取ったら、成功は短いバイブで、失敗は2回のバイブと文字で知らせる。成功したら 2 秒でホームに戻る

### PebbleKit JS（`src/pkjs`）

- `DEST` と `TEXT` を受け取って `invokeAction` を呼び、`OK` と `RESULT` を返す
- Reminder と Shopping は、末尾の句点（「。」「．」「.」）を取る。Note は話したまま残す
- エラーの出し分け
  - `PLUGIN_UNAVAILABLE`: 「Turn on Index in the Pebble app」
  - `PERMISSION_DENIED`: 「Allow Pindex01 in the Pebble app」
  - それ以外: `code` をそのまま出す

### 設定（`config.html`）

- `configPage` で pbw に同梱する。Clay やインターネットは使わない
- Quick Launch: ウォッチの Quick Launch の8つの枠ごとに、モードか「アプリを開くだけ」を選ぶ。上・真ん中・下の枠は既定で Inherit（アプリ内の同じボタンに合わせる）
- Buttons in Pindex01: ホームの上・真ん中・下のそれぞれに保存先か None（何もしない）を割り当てる
- Confirm before saving: 既定はオフ
- ページから `Pebble.sendMessage("pkjs", ...)` で PebbleKit JS に送り、`localStorage` に保存してウォッチに `CONFIRM`・`BUTTONS`・`QUICK` を送る。ウォッチは `persist` に保存する

### アイコン

- Index 01 の指輪をモチーフにする。ウォッチのメニューアイコン（25x25）とストア用（80x80、144x144）

## 後回し

- 履歴の画面
- Shopping 以外のリスト
- basalt / chalk / diorite / flint への対応

## 公開

- スマホのアプリが要らないので、`.pbw` をそのまま Pebble のストアに出せる
- 説明文に、Pebble アプリで Index を有効にすることと、権限の許可が要ることを書く

## 出典

- [coredevices/mobileapp `1117046d`](https://github.com/coredevices/mobileapp/tree/1117046d58e078081b0a15fc8b9e436806b69549): Index プラグイン（`NoteServlet.kt`、`ReminderServlet.kt`、`ListServlet.kt`）、`Pebble.invokeAction`（`libpebble3/src/androidMain/assets/startup.js`）
- [Plugins ガイド](https://developer.repebble.com/guides/plugins/preview/): `usesPermissions`、`invokeAction`
