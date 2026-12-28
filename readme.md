# M5Tab5 スケジューラ表示システム

## 概要

M5Stack Tab5（ESP32-P4）上で、SDカードからCSV形式のスケジュールを読み込み、現在時刻・進行中・今後の予定を大画面に表示するシステムです。  
ネットワーク不要のスタンドアロンモードで動作でき、タッチパネルから直接時刻設定が可能です。Wi-Fi接続時はNTPサーバと自動時刻同期し、RTC（RX8130CE）に書き込むことで電源断後も正確な時刻を保持します。

![メイン画面](docs/screenshot_main.png)

---

## 特徴

- SDカードのCSVファイルでスケジュールを管理
- **起動時モード選択**（タッチ操作）
  - **Wi-Fiモード**: WiFiManager によるキャプティブポータル経由のWi-Fi設定・NTP同期
  - **スタンドアロンモード**: ネットワーク不要、RTC時刻でそのまま起動（5秒タイムアウトで自動選択）
- **タッチパネル操作**
  - 起動モード選択ボタン
  - 時刻設定画面（年/月/日/時/分/秒を +/− ボタンで入力し RTC に保存、長押しで連続増減、「戻る」で保存せずに終了）
  - 次の予定リストの ▲▼ スクロール
- **NTPサーバ（ntp.nict.jp）** との自動時刻同期（JST対応）
- Tab5内蔵のRTC（RX8130CE）で電源断後も時刻保持（Wire1/I2C1 を使用）
- 視認性重視のライトテーマ・カード型UI（現在時刻 → 進行中 → 次の予定 の優先順で大きく表示）
- 進行中の予定は最大3件（残り時間・進捗バー付き）、次の予定は2件ずつ表示（スクロールで全件確認可能）
- シリアル経由でのRTC時刻手動設定にも対応
- **時報と予定の音声読み上げ**（ネットワーク不要 → [読み上げ](#読み上げ)）
- **ちらつきのないスムーズな画面更新**
  - 描画はすべて全画面スプライト（オフスクリーンバッファ）に行い、変更した矩形だけをクリップして1回で転送
  - 毎秒の更新は秒表示の小領域のみ、時計と予定欄は分が変わったときのみ更新
  - ディスプレイへの直接描画は行わない（Tab5 は PSRAM 上の単一フレームバッファを DSI が常時読み出すため、細切れの直接描画は帯域を圧迫し画面全体が水色に化ける原因になる）

---

## 必要なハードウェア

- M5Stack Tab5、または Seeed SenseCAP Indicator D1（→ [SenseCAP Indicator D1 で使う](#sensecap-indicator-d1-で使う)）
- microSDカード（schedule.csv 配置用）

---

## 必要なライブラリ（PlatformIO 自動インストール）

| ライブラリ | バージョン | 用途 |
| --------- | --------- | --- |
| [M5Unified](https://github.com/m5stack/M5Unified) | >= 0.2.17 | 画面・タッチ・ハードウェア制御 |
| [M5GFX](https://github.com/m5stack/M5GFX) | >= 0.2.22 | グラフィックス・スプライト描画 |
| [WiFiManager](https://github.com/tzapu/WiFiManager) | ^2.0.17 | Wi-Fi設定ポータル |
| [CSV_Parser](https://github.com/michalmonday/CSV-Parser-for-Arduino/) | ^1.4.1 | CSVファイル解析 |
| [ArtronShop_RX8130CE](https://github.com/ArtronShop/ArtronShop_RX8130CE) | ^1.0.0 | RTC制御 |
| [Koyori-TTS Nano](https://github.com/yossy79/Koyori-TTS-Nano) | v2.0.3（コミット固定） | 音声合成 |

> **注意**: M5Tab5 のタッチスクリーン（GT911）には M5Unified >= 0.2.17 / M5GFX >= 0.2.22 が必要です。

---

## セットアップ手順

1. **SDカードにスケジュールCSVを配置**

　　`microsd/schedule.csv` のスケジュールは[Honda エコ マイレッジチャレンジ](https://global.honda/jp/emc/)の全国大会・鈴鹿大会のCNグループⅣを対象とする。

   ファイル名：`/schedule.csv`（SDカードのルート直下）

   ```csv
   start,stop,action
   2025/6/8 9:00,2025/6/8 10:00,会議
   2025/6/8 14:00,2025/6/8 15:00,プレゼン
   ```

   予定名を読み上げるには、`microsd/readings.csv` も同じ場所に置きます（→ [読み上げ](#読み上げ)）。

2. **ビルド・アップロード**

   Tab5 は読み上げの追加でアプリ領域を 6MB に広げたため、以前の版から更新するときは区画表も書き換わる方法（`pio run -t upload`）で書き込んでください。Wi-Fi の設定は残ります。

3. **起動時のモード選択（タッチ操作）**

   起動後に選択画面が表示されます（5秒でスタンドアロンへ自動移行）：

   | ボタン | 動作 |
   | ----- | ---- |
   | **Wi-Fi接続** | WiFiManager でWi-Fi設定→NTP同期→RTC更新 |
   | **スタンドアロン** | Wi-Fiをスキップ、RTC時刻でそのまま起動 |

4. **初回スタンドアロン起動時の時刻設定**

   RTC に有効な時刻（2020年以降）が未設定の場合、タッチ操作で時刻設定画面が自動表示されます。  
   年/月/日/時/分/秒を **−/＋** ボタンで調整し（長押しで連続増減）、**「確定して RTC に保存」** をタップ。

5. **Wi-Fi接続モードの初回Wi-Fi設定**

   - スマートフォン等で SSID **`M5Tab5_Setup`** に接続
   - ブラウザが自動起動するキャプティブポータルからWi-Fi認証情報を入力
   - 設定は不揮発メモリに保存され、次回以降は自動接続

---

## 動作フロー

```txt
起動
 ↓
RTC初期化（Wire1/I2C1: SDA=31, SCL=32）
 ↓
起動モード選択画面（5秒タイムアウト → スタンドアロン）
  ├─ Wi-Fi接続 → WiFiManager → NTP同期 → RTC更新
  └─ スタンドアロン → （RTC未設定なら）タッチ時刻設定画面
 ↓
SDカード初期化 → スケジュール読み込み
 ↓
メインループ（100ms周期で時刻取得・秒が変わったら更新、タッチ入力ポーリング）
```

---

## 画面表示

| 領域 | 内容 |
| --- | ---- |
| ヘッダー左 | タイトル |
| ヘッダー右 | RTC / SD / Wi-Fi / スケジュール件数のステータス、「時刻設定」ボタン |
| 上段（全幅） | 現在時刻（特大の HH:MM＋秒）と年・月日・曜日 |
| 下段左 | 進行中の予定（最大3件、残り時間・進捗バー付き） |
| 下段右 | 次の予定（2件ずつ、▲▼でスクロール、今日以外は日付付き） |

| 起動モード選択 | 起動完了 |
| --- | --- |
| ![起動モード選択画面](docs/screenshot_mode.png) | ![起動画面](docs/screenshot_boot.png) |
| **メイン画面** | **時刻設定** |
| ![メイン画面](docs/screenshot_main.png) | ![時刻設定画面](docs/screenshot_timeset.png) |

> 画像は `src/main.cpp` を PC 上で動かして描画した擬似スクリーンショットです（2026/10/24 13:50 時点、`microsd/schedule.csv` 使用）。

---

## 読み上げ

[Koyori-TTS Nano](https://github.com/yossy79/Koyori-TTS-Nano) で合成した声を、Tab5 は本体のスピーカー、D1 は内蔵ブザーから出します。

D1 のブザーは声を出すための部品ではないため、音質と音量は限られます。気付きやすいように、話し始める前に「ピンポン」とチャイムを鳴らします（続けて話すときは最初の1回だけ）。声はブザーで聞き取りやすいように加工しています（`src/board/d1_voice.h`）。

| 種類 | 時刻 | 例 |
| --- | --- | --- |
| 時報 | 6時〜22時の毎正時 | 「9時です」 |
| 予定の開始 | 開始時刻 | 「選手受付の時間です」 |
| 予定の予告 | 開始の5分前 | 「選手受付の5分前です」 |

- 同じ時刻に重なったときは、時報 → 開始 → 予告の順に読み上げます。
- 画面右上の「読み上げ ON / OFF」で切り替えます（D1 では時計の右上）。「NG」は、音を出す部分を初期化できなかったことを示します。設定は電源を切っても残ります。
- 時刻設定画面を開いている間に過ぎた分は、後から読み上げません。
- 時報の時間帯と予告の時間は `src/speech.h`、Tab5 の音量は `src/board/board_tab5.h` の `SPEAKER_VOLUME`（0〜255）で変えられます。D1 は振れ幅の上限で鳴らしているため、これ以上大きくできません。

### 読み仮名（readings.csv）

Koyori-TTS Nano は漢字を読めないため、SDカード直下の `/readings.csv` でかなに置き換えます。

```csv
word,reading
選手受付,せんしゅうけつけ
燃料供給,ねんりょうきょうきゅう
計測,けいそく
```

- 予定名の一部にも効きます（上の例で「燃料供給・計測」も読めます）。重なる語は長いほうを優先します。
- かな・カナ・英数字だけの予定名は登録不要です。
- 読めない漢字が残る予定や、長すぎる予定（無音を含めて64音素を超える文）は「予定の時間です」と読み上げます。

`schedule.csv` に新しい予定名を足したら、PC で読めるか確かめられます。音声は `tools/sim/build/speech_tab5/`（D1 は `speech_d1/`）に WAV で出力されます。

```sh
./tools/sim/build.sh speech
./tools/sim/build.sh speech d1   # D1（ブザー用の加工を通した音）
```

実機ではシリアルで `say 選手受付の、じかんです。` のように送ると、その場で読み上げます（`readings.csv` も適用されます）。

---

## スクリーンショットの作成

### PC で擬似的に作成（実機不要）

`src/main.cpp` を M5GFX の PC 向けビルド（SDL 版）でそのまま動かし、`setup()` → `loop()` を仮想時刻で進めながら各画面を `createPng()` で保存します。Wi-Fi・SD・RTC・タッチは `tools/sim/stubs/` のスタブで置き換えています。

```sh
brew install sdl2                 # 初回のみ（macOS）
./tools/sim/build.sh              # docs/screenshot_*.png を出力
./tools/sim/build.sh "2026/10/25 12:40:00"   # 表示する時刻を指定
./tools/sim/build.sh "2026/10/24 13:50:00" d1   # SenseCAP Indicator D1（docs/d1/ に出力）
```

M5GFX と KoyoriNano は PlatformIO が取得した `.pio/libdeps` のものを使うため、先に一度 `pio run` でビルドしておいてください。

### 実機の画面を保存

シリアルで `screenshot` を送ると、表示中の画面を PNG にして返します（M5GFX の `createPng()`）。

```sh
~/.platformio/penv/bin/python tools/screenshot.py /dev/cu.usbmodem101 docs/screenshot_main.png
# 再起動して起動モード選択画面を撮る
~/.platformio/penv/bin/python tools/screenshot.py /dev/cu.usbmodem101 docs/screenshot_mode.png \
    --reboot --wait-for "シリアルで時刻設定" --delay 1.0
```

---

## SenseCAP Indicator D1 で使う

| メイン画面 | 起動モード選択 | 時刻設定 |
| --- | --- | --- |
| ![D1 メイン画面](docs/d1/screenshot_main.png) | ![D1 起動モード選択画面](docs/d1/screenshot_mode.png) | ![D1 時刻設定画面](docs/d1/screenshot_timeset.png) |

### Tab5 との違い

| 項目 | Tab5 | D1 |
| --- | --- | --- |
| 画面 | 1280x720 | 480x480（進行中は最大2件、次の予定は1件ずつ） |
| 時計 | RTC（RX8130CE） | ESP32 の内部時計。**電源を切る・リセットすると時刻は消える**ため、Wi-Fi で同期するか起動時に手動で設定する |
| microSD | ESP32 に直結 | RP2040 に接続。RP2040 用ファームウェアが UART で ESP32 に送る |
| SD がないとき | エラー表示 | 前回読み込んだ予定と読み仮名（内蔵フラッシュに保存）を使う |
| Wi-Fi 設定の SSID | `M5Tab5_Setup` | `SenseCAP_Setup` |
| 読み上げ | スピーカー | 内蔵ブザー（チャイム＋音声）。RP2040 が鳴らす |

ヘッダーの「SD」は 緑 = SD から読み込み、橙 = 内蔵の保存データを使用、赤 = どちらも読めない。

### 書き込み

D1 は ESP32-S3 と RP2040 のそれぞれに書き込みます。**出荷時のファームウェアは上書きされます**（戻し方は後述）。
env を指定しない `pio run` は Tab5 が対象なので、必ず `-e` を付けてください。

```sh
# ESP32-S3（CH340 のポート）
pio run -e sensecap-d1 -t upload --upload-port /dev/cu.usbserial-110

# RP2040（usbmodem のポート）
pio run -e sensecap-d1-rp2040 -t upload --upload-port /dev/cu.usbmodem1201

# 任意: SD を使わず、microsd/ の内容（予定と読み仮名）を ESP32 の内蔵フラッシュへ書き込む
pio run -e sensecap-d1 -t uploadfs --upload-port /dev/cu.usbserial-110
```

### 出荷時のファームウェアへ戻す

書き込む前に ESP32 の 8MB を退避しておくと、完全に元へ戻せます（Wi-Fi のパスワードなどを含むため取り扱いに注意）。

```sh
esptool --port /dev/cu.usbserial-110 -b 230400 read-flash 0 0x800000 backup.bin    # 退避
esptool --port /dev/cu.usbserial-110 -b 460800 write-flash 0 backup.bin            # 復元
```

読み取りが途中で失敗する場合は、1MB ずつに分けて読み取ってください。
RP2040 は [Seeed の公式 uf2](https://github.com/Seeed-Solution/SenseCAP_Indicator_RP2040/releases) を BOOTSEL モードで書き込みます。

### コードの構成

| 場所 | 内容 |
| --- | --- |
| `src/main.cpp` | 共通の処理（画面遷移・予定・時刻） |
| `src/speech.h` | 時報と予定の読み上げ |
| `src/board/` | 機種依存部（画面・タッチ・時計・ストレージ・Wi-Fi） |
| `src/ui/` | 画面サイズごとのレイアウトと描画 |
| `src/rp2040/` | D1 の RP2040 用ファームウェア（microSD とブザー） |
| `include/d1_link.h` | D1 の ESP32 ⇔ RP2040 間の UART プロトコル |

---

## タッチ操作一覧

| タッチ位置 | 動作 |
| --------- | ---- |
| モード選択画面 — 左カード「Wi-Fi接続」 | Wi-Fiモードで起動 |
| モード選択画面 — 右カード「スタンドアロン」 | スタンドアロンで起動 |
| メイン画面 右上「時刻設定」 | 時刻設定画面を開く |
| メイン画面「読み上げ ON / OFF」（Tab5 は右上、D1 は時計の右上） | 時報と予定の読み上げを切り替える |
| メイン画面「次の予定」の「▲」 | 次の予定を上にスクロール |
| メイン画面「次の予定」の「▼」 | 次の予定を下にスクロール |
| 時刻設定画面 −/＋ ボタン | 各フィールドを増減（長押しで連続） |
| 時刻設定画面「確定して RTC に保存」 | 入力値をRTCに書き込んで終了 |
| 時刻設定画面「戻る」 | 保存せずに元の画面へ戻る |

---

## トラブルシューティング

| 症状 | 確認事項 |
| --- | ------- |
| RTC:NG 表示 | I2Cピン（Wire1: SDA=31, SCL=32）・モジュール接続を確認 |
| SDカード:NG 表示 | SDカードの挿入・FAT32フォーマット・接触を確認 |
| スケジュールが表示されない | `/schedule.csv` の存在とCSV形式を確認 |
| Wi-Fi:NG 表示 | 再起動して `M5Tab5_Setup` APに接続し再設定 |
| NTP同期失敗 | Wi-Fi接続後もインターネット疎通を確認 |
| タッチが反応しない | M5Unified >= 0.2.17 / M5GFX >= 0.2.22 が必要（platformio.iniを確認） |
| 画面が一瞬水色になる / ログに `underrun happens` | PSRAM 200MHz が必要。pioarduino 55.03.39 以降の `esp32-p4-evboard`（PSRAM 200MHz のビルド済みライブラリ）を使う。`custom_sdkconfig` を指定するとライブラリ再ビルドが走りビルドに失敗するため指定しない |
| 予定名を読まず「予定の時間です」と言う | `/readings.csv` に読み仮名を登録（シリアルに「読み上げ失敗」と理由が出る） |
| D1:「読み上げ NG」 | RP2040 に最新の `sensecap-d1-rp2040` を書き込む（ESP32 と RP2040 の両方の更新が必要） |
| D1:「RP2040応答なし」 | RP2040 に `sensecap-d1-rp2040` を書き込んだか確認（出荷時のファームウェアでは応答しない） |
| D1: タッチ位置を調べたい | `-DD1_TOUCH_LOG` を build_flags に足すと、押した座標がシリアルに出る |

---

## ライセンス

MIT License

`src/board/d1_st7701s.h` は Espressif / Seeed の BSP に由来し、Apache License 2.0 です。

読み上げには Koyori-TTS Nano（話者: Koyori、合成音声）を使用しています。コードは Apache License 2.0、話者モデルと生成音声には [Koyori Model License 2.0](https://github.com/yossy79/Koyori-TTS-Nano/blob/main/LICENSE-model.md) と [Koyori Voice Terms 1.0](https://github.com/yossy79/Koyori-TTS-Nano/blob/main/speakers/koyori/NOTICE.md) が適用されます。
ビルドしたファームウェアや書き込んだ機器を他の人に渡すときは、これらの規約と[第三者の表示](https://github.com/yossy79/Koyori-TTS-Nano/blob/main/THIRD_PARTY_NOTICES.md)を添えてください。生成した音声を素材として配布することは禁止されています。
