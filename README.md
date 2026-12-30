# ESP32-S3-LCD2.8

2.8インチ SPI 液晶モジュール **MSP2807**（ILI9341 / 抵抗膜タッチ XPT2046 / microSD スロット付き）の裏に重ねて使う、ESP32-S3 ベースボード。

- 基板 Rev: **V0.1**（2026.12） / リポジトリタグ: `v0.4.0`
- 設計ツール: KiCad 10
- ファームウェア: PlatformIO（Arduino）+ LovyanGFX

---

## フォルダ構成

```
ESP32_LCD/
├── README.md
├── KiCAD/                          KiCad プロジェクト一式
│   ├── ESP32_LCD.kicad_pro
│   ├── ESP32_LCD.kicad_sch         回路図
│   ├── ESP32_LCD.kicad_pcb         基板
│   ├── ESP32_LCD.pretty/           プロジェクト専用フットプリント
│   ├── fp-lib-table                （${KIPRJMOD} 相対なので移動しても可）
│   ├── gerber/                     ガーバー・ドリル（JLCPCB 用）
│   │   └── ESP32_LCD_gerber_JLCPCB.zip  上記を zip にしたもの（そのまま入稿）
│   ├── ESP32_LCD_BOM_JLCPCB.csv    部品表（JLCPCB 書式）
│   └── ESP32_LCD_CPL_JLCPCB.csv    実装位置（JLCPCB 書式）
└── firmware/
    └── lcd_test/                   動作確認用ファームウェア（PlatformIO）
```

---

## 基板仕様

| 項目 | 内容 |
|---|---|
| 外形 | 50 × 86 mm、2 層、四隅 R2、アンテナ部切り欠き（6 × 20 mm、角 R1） |
| 取付穴 | M3 × 4（MSP2807 の穴位置に合わせる） |
| MCU | ESP32-S3-WROOM-1-**N16R8**（Flash 16 MB / Octal PSRAM 8 MB） |
| 電源 | USB Type-C（5 V）→ PTC ヒューズ 750 mA → ショットキー B5819W → +5V → LDO XC6220（3.3 V / 1 A） |
| USB | ESP32-S3 内蔵 USB（CDC / JTAG）、書き込みもこれで行う |
| 部品面 | 全部品 表面（LCD 側）。B 面はシルクのみ |
| スイッチ | RESET（EN）/ BOOT（IO0）：秋月 THAU13-AB-R（横押し） |
| 拡張 | Grove × 3（UART / I2C / ANALOG）、未使用 GPIO 手配線用パッド × 8 |
| LED | 電源 LED（緑） |

アンテナ部（x ≥ 144 mm、y 90〜138 mm の範囲）は表裏とも銅箔・配線・ビアなし。

---

## ピン割り当て

### LCD（J2：1×14 ピンソケット → MSP2807）

| J2 | MSP2807 | ESP32-S3 | 備考 |
|---|---|---|---|
| 1 | VCC | +5V | |
| 2 | GND | GND | |
| 3 | CS | IO10 | SPI2 (FSPI) |
| 4 | RESET | IO38 | |
| 5 | DC | IO39 | |
| 6 | SDI (MOSI) | IO11 | |
| 7 | SCK | IO12 | |
| 8 | LED | IO13 | バックライト（PWM）。SPI2 の既定 MISO と重なるので下記の注意を参照 |
| 9 | SDO (MISO) | – | 未接続（LCD 読み出しなし） |
| 10 | T_CLK | IO14 | タッチ SPI3 |
| 11 | T_CS | IO21 | |
| 12 | T_DIN | IO47 | |
| 13 | T_DO | IO48 | |
| 14 | T_IRQ | IO1 | |

> **注意：IO13（バックライト）は `lcd.init()` で消灯することがある**
>
> IO13 は ESP32-S3 の SPI2 (FSPI) の既定 MISO ピン。Arduino コア 2.x（2.0.17 で確認）は、MISO に `-1`（未使用）を指定しても IO13 を入力に切り替えるため、LovyanGFX の `lcd.init()` でバックライトの PWM が外れる。
> `lcd.init()` を呼んだ後は、毎回バックライトを初期化し直すこと。
>
> ```cpp
> lcd.init();
> lcd.light()->init(200);  // IO13 に PWM を割り当て直す（0〜255）
> ```
>
> `firmware/lcd_test` は対策済み。

### microSD（J3：1×4 ピンソケット → MSP2807 SD 端子）

| 信号 | ESP32-S3 |
|---|---|
| SD_CS (D3) | IO7 |
| SD_MOSI (CMD) | IO6 |
| SD_MISO (D0) | IO5 |
| SD_SCK (CLK) | IO4 |

### Grove

信号は 3.3 V レベル。VCC 端子は +5V。

| コネクタ | 1 番ピン | 2 番ピン | 備考 |
|---|---|---|---|
| J5 UART | RX ← IO16 | TX → IO15 | |
| J4 I2C | SCL IO18 | SDA IO17 | 4.7 kΩ プルアップ（3.3 V）付き |
| J6 ANALOG | A0 IO3 | A1 IO8 | ADC1 |

### その他

| 機能 | ESP32-S3 |
|---|---|
| RESET（SW1） | EN |
| BOOT（SW2） | IO0 |
| USB D− / D+ | IO19 / IO20 |

### 未使用 GPIO 手配線用パッド（φ1.5 mm / 穴 0.7 mm）

| パッド | TP1 | TP2 | TP3 | TP4 | TP5 | TP6 | TP7 | TP8 |
|---|---|---|---|---|---|---|---|---|
| GPIO | IO43 | IO44 | IO40 | IO41 | IO42 | IO46 | IO2 | IO9 |

- IO43 / IO44 は UART0（U0TXD / U0RXD）、IO40〜42 は JTAG（MTDO / MTDI / MTMS）とも兼用。
- IO46 はストラッピングピン。リセット時に High にしないこと。

### 使えないピン

- **IO35 / IO36 / IO37**：N16R8 では Octal PSRAM が使用（外に出していない）。
- **IO45**：ストラッピングピン（VDD_SPI 電圧選択）。リセット時に High にしないことが条件なので、この基板では未接続。

---

## 製造（JLCPCB）

1. **基板**：`KiCAD/gerber/ESP32_LCD_gerber_JLCPCB.zip` をアップロード（2 層 / 50 × 86 mm と認識される）。
2. **部品実装（PCBA）を頼む場合**：`ESP32_LCD_BOM_JLCPCB.csv` と `ESP32_LCD_CPL_JLCPCB.csv` を使う。
   - BOM の **LCSC Part # 列は空欄**。注文画面で部品を選ぶ。
   - 向きのある部品（D1、D2、U3、U1、J1）は、注文画面のプレビューで回転を確認する。
   - SW1 / SW2（THAU13-AB-R）は LCSC で扱いがない見込み。手はんだか「実装しない」にする。
   - J2〜J6（ピンソケット / Grove）は THT。JLCPCB で実装すると別料金。

ガーバーの再出力（KiCAD フォルダで）:

```sh
kicad-cli pcb export gerbers --check-zones --subtract-soldermask \
  -l F.Cu,B.Cu,F.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts \
  -o gerber/ ESP32_LCD.kicad_pcb
kicad-cli pcb export drill --format excellon --excellon-units mm \
  --excellon-separate-th \
  -o gerber/ ESP32_LCD.kicad_pcb
rm -f gerber/*.gbrjob
(cd gerber && rm -f ESP32_LCD_gerber_JLCPCB.zip && zip -q ESP32_LCD_gerber_JLCPCB.zip ESP32_LCD-*)
```

入稿に必要なのは 10 ファイル（銅箔・レジスト・シルク 各表裏、外形、表面ペースト、PTH / NPTH ドリル）。
裏面に SMD 部品がないので B.Paste は出さない。ドリルマップとジョブファイルは JLCPCB では使わない。

### 部品表（概要）

| 部品番号 | 値 | パッケージ |
|---|---|---|
| U1 | ESP32-S3-WROOM-1-N16R8 | モジュール |
| U3 | XC6220B331MR-G（3.3 V LDO） | SOT-23-5 |
| J1 | USB Type-C（HRO TYPE-C-31-M-12） | SMD |
| F1 | PTC 750 mA | 1206 |
| D1 | B5819W | SOD-123 |
| D2 | LED 緑（電源） | 0603 |
| C1, C4 | 10 µF | 0805 |
| C2 | 22 µF | 0805 |
| C3, C5 | 0.1 µF | 0603 |
| C6 | 1 µF（EN 遅延） | 0603 |
| R1, R2 | 5.1 kΩ（USB CC） | 0603 |
| R3 | 1 kΩ（LED） | 0603 |
| R4, R8, R10, R13 | 10 kΩ（EN / SD プルアップ） | 0603 |
| R11, R12 | 4.7 kΩ（I2C プルアップ） | 0603 |
| SW1, SW2 | THAU13-AB-R（秋月 114889） | 横押し |
| J2 | ピンソケット 1×14 2.54 mm | THT |
| J3 | ピンソケット 1×4 2.54 mm | THT |
| J4〜J6 | Grove 4P 90°（Seeed 純正） | THT |

---

## ファームウェア（firmware/lcd_test）

液晶とタッチパネルの動作確認、Grove（UART / I2C / ANALOG）の初期化確認、microSD の読み書きテストを行うテストプログラム。

### LCD の自動識別

起動時に LCD の ID を読み、ドライバ・画面配置・向き・タッチ補正値を自動で切り替える（`include/lcd_detect.hpp`）。

| LCD | ドライバ | 判別 |
|---|---|---|
| 2.8 インチ 320 × 240 | ILI9341 | 応答なし |
| 3.5 インチ 480 × 320 | ILI9488 | コマンド 04h → `54 80 66` |
| 4.0 インチ 480 × 320 | ST7796 | コマンド D3h → `00 77 96` |

- どれも J2 とピンの並びが同じで、タッチが XPT2046 のモジュール用。USB を抜いて差し替え、挿す前に VCC / GND の位置を確認する。
- LCD の SDO は未接続なので、SDI を双方向に切り替えて ID を読んでいる。ILI9341 はこの方法では応答しないため、応答がなければ 2.8 インチとみなす。
- 自動識別を使わず固定するときは、`firmware/lcd_test/platformio.ini` の先頭で `default_envs` を `esp32s3_lcd28` / `esp32s3_lcd35` / `esp32s3_lcd40` のどれかにする（既定は `esp32s3_auto`）。
- タッチの補正値は LCD ごとに別々に保存される。

### 書き込み

```sh
cd firmware/lcd_test
pio run -t upload        # USB Type-C で接続して書き込み
pio device monitor       # シリアルモニタ（115200 bps）
```

書き込めないとき、または USB ポートが PC に表示されないときは、BOOT を押したまま RESET を押して離し、ダウンロードモードにしてから書き込む。書き込み後に起動しなければ RESET を押す。

### 画面（横向き 320 × 240 / 480 × 320、上部タブで切り替え）

| タブ | 内容 |
|---|---|
| Touch | 指でなぞると線を描画、座標表示。Clear で消去 |
| Color | カラーバー、RGB グラデーション。FPS ボタンで PSRAM スプライトを使った 3 秒間の描画速度テスト |
| IO | UART / I2C / ADC / PSRAM / Flash / BOOT / SD の状態とバックライト調整。I2C 行をタップで再スキャン、SD 行をタップで読み書きテスト |
| Cal | タッチのキャリブレーションをやり直す |

- タッチのキャリブレーションは初回起動時に自動で始まり、NVS に保存される。
- やり直すときは、起動画面（約 1.5 秒）の間に BOOT を押し続ける（RESET を離してから押す）。

### Grove の確認内容

- **UART**：115200 bps。起動時に 1 行送信し、受信した文字はそのまま送り返す（受信数を表示）。
- **I2C**：100 kHz。接続デバイスをスキャンしてアドレスを表示。
- **ANALOG**：A0 / A1 の電圧を mV で表示（0.2 秒ごと）。

### microSD の確認内容

- 起動時はマウントして容量を読むだけで、書き込みはしない。
- IO タブの SD 行をタップするか、シリアルで `s` を送ると、読み書きテストをする。
- テストは 256 KB の一時ファイル（`LCDTEST0.TMP` など）を書き、読み直して照合し、削除する。既存のファイルは開かず、フォーマットもしない。途中で電源が切れると一時ファイルが残ることがある（消してよい）。
- LCD が SPI2、タッチが SPI3 を使うため、SD のテスト中だけ SPI3 を借り、終わったらタッチを初期化し直す（`include/sd_test.hpp`）。

### 液晶の設定を変えるとき

`include/LGFX_ESP32S3_LCD28.hpp` に液晶・タッチの設定をまとめてある。

- 画面の向きや色がおかしい：`offset_rotation`、`rgb_order`、`invert` を調整。
- SPI クロック（`freq_write`）は ILI9341 と ST7796 が 40 MHz、ILI9488 が 20 MHz。上げても動く可能性がある。

---

## 変更履歴

| タグ | 内容 |
|---|---|
| v0.4.0 | 外形フィレット、アンテナ禁止エリア整理、シルク整理、テスト用ファームウェア、JLCPCB 用データ |
| v0.3.0 | 全部品を LCD 側に配置、USB / Grove / SW を SD スロット側の辺に |
| v0.2.0 | U1 を J2 の近くへ、バス分割 |
| v0.1.0 | 初版 |
