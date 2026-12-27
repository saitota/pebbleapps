# pexel-camera 実装計画

Pebble のウォッチアプリから、Pixel 純正カメラのファインダーを見てシャッターを押す。

## 方針

- 撮影は Pixel 純正カメラが行う。自前のアプリはカメラを持たず、純正カメラの画面を読み取り、シャッターボタンを押すだけ
- Android 側は、1つのアクセシビリティサービスで次の3つを行う
  - カメラを開く（標準の Intent）
  - 画面を撮る（`AccessibilityService.takeScreenshot`）
  - シャッターを押す（`AccessibilityNodeInfo.ACTION_CLICK`）
- Android 側で使わないもの: MediaProjection、フォアグラウンドサービス、独自カメラ
- 通信は PebbleKit Android 2。`sendDataToPebble` の ACK を待って順に送り、流量制御は書かない
- ウォッチ側は C SDK の `BitmapLayer` に `GBitmap` を1枚貼るだけ。圧縮も独自の画像形式も使わない

## 構成

```
Pebble Round 2 (C)                      Pixel (Kotlin)
┌───────────────┐  HELLO(幅,高さ,行バイト,断片) ┌─────────────────────────────┐
│ BitmapLayer   │ ─────────────────────────────▶ │ WatchListenerService        │
│ (2bit グレー) │ ◀── FRAME(offset, bytes) ───── │  (BasePebbleListenerService) │
│ SELECT = 撮影 │ ─── SHUTTER ─────────────────▶ │            │                │
│ 結果をバイブ  │ ◀── STATUS ────────────────── │ CameraA11yService           │
└───────────────┘                                 │  カメラを開く・撮る・押す   │
                                                  └─────────────┬───────────────┘
                                                                │ ACTION_CLICK / 画面撮影
                                                          Pixel Camera（純正）
```

1. ウォッチアプリが開くと、スマホは Pixel Camera を前に出す（`onAppOpened`）。ウォッチは `HELLO` を送る。中身は画面サイズ、`GBitmap` の行バイト数、1通で送れる画素のバイト数（inbox から辞書の大きさを引いた値）
2. Android は `HELLO` を受けたらループを始める。版が合わなければ `STATUS` 3、アクセシビリティが無効なら `STATUS` 4 を返す
3. ループの中身
   1. 画面を撮る
   2. 画像を変換する。ファインダー部分を写真全体か画面いっぱいで並べ、縮めてグレーにし、Bayer ディザで 2bit（白黒機は 1bit）に詰める
   3. `HELLO` の断片の大きさで分け、`FRAME` で順に送る。一時的な失敗ならそのフレームを捨てて次へ進み、ウォッチの切断や別アプリへの切り替えでループを止める
4. ウォッチは `FRAME` を受け取るたびに `GBitmap` の該当行へコピーする。最後の断片を受け取ったら `layer_mark_dirty` で描き直す
5. SELECT ボタンを押すと `SHUTTER` を送る。Android がシャッターを押し、`STATUS` を返す。ウォッチは結果をバイブで知らせる
6. ループ中に Pixel Camera が画面から消えて約1秒たったら、`STATUS` 6 を送る。届かなければ送り直す。Pixel Camera は自動では開き直さない（写真アプリや着信を隠すため）
7. ウォッチは `STATUS` 6 を受けたら1回バイブし、前の画像を消して「閉じた」と出す。表示中の SELECT は `SHUTTER` の代わりに `OPEN_CAMERA` を送る
8. ウォッチアプリが閉じたら（`onAppClosed`）ループを止める

## 画像の形式

Pebble SDK 4.33 の changelog によると、Gabbro と Emery のアプリの RAM は 64 KiB まで。260x260 の 8bit カラーは 67,600 B あり、収まらない。

| 形式 | 1フレームの大きさ | 表示 | 判断 |
|---|---|---|---|
| 8bit カラー 260x260 | 67,600 B | `GBitmapFormat8Bit` | RAM に収まらないので不可 |
| 4bit 16色 260x260 | 33,800 B | `GBitmapFormat4BitPalette` | Phase 0 の結果で余裕があれば |
| 2bit 4階調グレー 260x260 | 16,900 B | `GBitmapFormat2BitPalette` | 既定 |
| 1bit 白黒 260x260 | 8,450 B | `GBitmapFormat1Bit` | 転送が遅すぎた場合 |

- 丸い画面の四隅（約2割）も送る
- 2bit のパレットは黒・濃い灰・薄い灰・白に固定する

## Phase 0: フィジビリティ

Phase 1 で使うコードを最小限書いて、実機（Pixel と Pebble Round 2）で確かめる。

| # | 確かめること | 合格の基準 | だめなときの代わり |
|---|---|---|---|
| F1 | Pixel Camera のシャッターを `ACTION_CLICK` で押せるか。ID は Nacashu の `com.google.android.GoogleCamera:id/shutter_button` を使う。押せる子要素がそれを包んでいる | 写真が保存される | 要素の中心を `dispatchGesture` でタップする |
| F2 | `takeScreenshot` でファインダーが写るか（黒くならないか）。何秒おきに撮れるか。ファインダー要素の ID と範囲を、アクセシビリティツリーをダンプして調べる | ファインダーが写る | MediaProjection を使う。ただしセッションごとにユーザーの許可が要る |
| F3 | Round 2 で `app_message_inbox_size_maximum()` が返す値、16,900 B の `GBitmap` を確保した後の `heap_bytes_free()`、PebbleKit2 で送るときの実測のフレームレート | 0.5 fps 以上 | 1bit にする。または切り出す範囲を狭める |
| F4 | フレームを送っている最中に、ウォッチから `SHUTTER` が届いて処理されるか | 1秒以内にシャッターが切れる | フレームとフレームの間でだけ `SHUTTER` を受け付ける |
| F5 | Pixel Camera のズームボタン（`zoom_toggle_*`）を押せるか | 段が切り替わる | ピンチのジェスチャー |

### 結果（2026-12-10、Pixel 9 Pro / Android 17 / Pixel Camera 11.3、Pebble Round 2 / SDK 4.44）

| # | 結果 |
|---|---|
| F1 | 合格。`shutter_button` の中の押せる子要素（`ComposeShutter`）を `ACTION_CLICK` |
| F2 | 合格。ファインダーは `viewfinder_ui`（960x1280）。`takeScreenshot` は 50〜150ms で返り、1秒間隔の制限には当たらなかった |
| F3 | 合格。inbox 8200 B、ヒープ空き 約102 KB、1フレーム 16,900 B を3通で約0.45秒（約1.8 fps）。後の計測では送信1.8〜3.4秒の回もあった |
| F4 | 合格。シャッターから ACK まで 237ms |
| F5 | 合格。ズームボタンは押せない要素なので、中心を `dispatchGesture` でタップする |

- SDK 4.44 のビルド結果では gabbro のヒープは 128 KB。上の「RAM 64 KiB」は当てはまらなかった
- 2bit パレットの画素は、1バイトの上位ビットが左の画素。1bit は下位ビットが左の画素で 1 が白（どちらもエミュレータで確認）
- HELLO は outbox 64 B に収まらず、後ろの項目が落ちた。outbox は `dict_calc_buffer_size` で HELLO の大きさから決める

## Phase 1: MVP

対象はいま売っている emery / flint / gabbro。実機で確かめるのは Round 2（gabbro）。スマホはロックを解除して、縦向きで使う前提にする。

### `android/`（Kotlin、minSdk 30）

- `CameraA11yService`: `openCamera()`、`captureViewfinder()`、`pressShutter()`、`stepZoom()`。設定 XML で `canRetrieveWindowContent`、`canPerformGestures`、`canTakeScreenshot` を宣言する
- `WatchListenerService`: `HELLO` を受けたらループを始め、`SHUTTER` を受けたらシャッターを押して `STATUS` を返し、`onAppClosed` でループを止める
- `FrameEncoder`: `Bitmap` を受け取り、2bit に詰めたバイト列を返す純粋な関数。単体テストで確かめる
- `MainActivity`: 画面は持たない。アクセシビリティが無効なら設定を開き、有効なら準備ができたとトーストで出して閉じる。使い方はウォッチの起動時に出す
- `INTERNET` 権限は付けない。画面の画像はウォッチにしか送らない

### `watch/`（C）

- 全画面の `BitmapLayer` を1つ置く
- 受け取った `FRAME` を行ごとに `memcpy` する
- SELECT で `SHUTTER`、UP / DOWN で `ZOOM`（+1 / -1）を送る。BACK で終了する
- SELECT 長押しで、写真全体を丸に収める表示（既定）と画面いっぱいの表示を切り替え、`persist` に保存して HELLO を送り直す
- アプリを開いている間は `light_enable(true)` でバックライトをつけておく
- `STATUS` を受け取ったら `vibes_short_pulse`。失敗したら文字で知らせる
- `package.json` の `companionApp.android` にパッケージ名を書く

### messageKeys

| キー | 向き | 中身 |
|---|---|---|
| `HELLO` | ウォッチ → スマホ | 幅、高さ、行バイト数、1通の画素のバイト数、丸い画面か、写真全体を収めるか、プロトコルの版、画素のビット数（カラー機 2、白黒機 1） |
| `FRAME_OFFSET` | スマホ → ウォッチ | 何バイト目からか |
| `FRAME_DATA` | スマホ → ウォッチ | 画素のバイト列 |
| `SHUTTER` | ウォッチ → スマホ | 1 |
| `STATUS` | スマホ → ウォッチ | 0=OK、1=カメラが開いていない、2=シャッターが見つからない、3=プロトコルの版が合わない、4=アクセシビリティが無効、5=ズームできない、6=Pixel Camera が画面から消えた |
| `ZOOM` | ウォッチ → スマホ | +1 / -1。Pixel Camera のズームボタンを1段ずつ切り替える |
| `OPEN_CAMERA` | ウォッチ → スマホ | 1。`STATUS` 6 の表示中に SELECT で送り、Pixel Camera を開き直す |

## Phase 2: 公開

- ウォッチアプリ
  - Pebble の Developer Dashboard に `.pbw` を上げる
  - 名前に「Pebble」は入れない（「… for Pebble」なら可）
  - アイコン、スクリーンショット、Android アプリが必要なことを説明文に書く
  - `companionApp.android.url` に Android アプリの配布ページを書く
- Android アプリ
  - GitHub Releases で署名済みの APK を配る
  - README に有効化の手順を書く: インストール → アクセシビリティを有効にしようとして一度ブロックされる → アプリ情報の「制限付き設定を許可」→ 有効化
  - Google Play は後回し。出すなら目立つ開示とアクセシビリティの申告を用意する（`isAccessibilityTool` は対象外）
- Round 2 以外の実機で確かめる（emery と flint はエミュレータで起動画面だけ確認済み）
- ウォッチのメニューアイコンと Android のアプリアイコンを用意する

## リスク

- Pixel Camera が更新されてシャッターの ID が変わる → ラベル（「シャッター」など）で探す。それもだめなら前回の位置をタップする
- PebbleKit Android 2 も Pebble アプリもまだ若く、API が変わるかもしれない → `io.rebble.pebblekit2:client` のバージョンを固定する
- ロック画面から開いたカメラは対象外。`takeScreenshot` がロック中に使えるかは確かめていない
- アクセシビリティを有効にしていると動かない銀行アプリがある → 後で、ウォッチアプリを閉じたら `disableSelf()` する設定を足すことを考える

## 開発環境

- そろっているもの: Android SDK、adb、gradle 9.9、Java 17、uv
- 入れる必要があるもの（入れる前に承認を取る）: `uv tool install pebble-tool` と `pebble sdk install latest`。前提として `brew install node libpng` が要る

## 出典

- [Pebble SDK 4.33 changelog](https://developer.repebble.com/sdk/changelogs/4.33/): Gabbro と Emery の RAM は 64 KiB
- [Hardware Information](https://developer.repebble.com/guides/tools-and-resources/hardware-information/)
- [AccessibilityService](https://developer.android.com/reference/android/accessibilityservice/AccessibilityService) / [TakeScreenshotCallback](https://developer.android.com/reference/android/accessibilityservice/AccessibilityService.TakeScreenshotCallback): API 30 から使える
- [PebbleKitAndroid2](https://github.com/pebble-dev/PebbleKitAndroid2): `PebbleSender.sendDataToPebble`、`TransmissionResult`
- [Nacashu](https://github.com/Staindk/nacashu): `ShutterAccessibilityService.kt`（Pixel Camera の ID、カメラをバックグラウンドから開く方法）
- [OW Camera Remote](https://github.com/jamsinclair/ow-camera-remote): AppMessage で画像を分けて送る例
- [制限付き設定](https://support.google.com/android/answer/12623953?hl=en)
- [Google Play の AccessibilityService ポリシー](https://support.google.com/googleplay/android-developer/answer/10964491)
