🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — ユーザーマニュアル

airtrap は、テレビ・ゲーム機・IoT 機器向けのポケットサイズ **エアギャップ優先** Wi-Fi フィルタルーターです。起動時は常にオフラインで、許可したときだけインターネットに接続します。

---

## 1. 対応ハードウェア

- **ESP32-C3 SuperMini OLED**（`0.42"` `72×40` SSD1306）— メイン対象。画面なしでも動作します。
- **ESP32-C6**・**ESP32-S3** — ヘッドレス対応（4 MB 以上フラッシュ。実機検証はまだです）。
- **非対応:** 従来型 ESP32、ESP32-S2、ESP32-C2、ESP32-H2。

---

## 2. ファームウェアの書き込み

### 方法 A — Web Flasher（推奨・インストール不要）

1. Chrome / Edge / Brave で **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)** を開きます。
2. **データ通信対応の USB ケーブル** でボードを接続します（充電専用ケーブルは不可）。
3. **Connect & Install** をクリックし、シリアルポートを選びます。
   - **新規ボード:** **Erase device** にチェックを入れます。
   - **アップデート:** 設定を残すためチェックを外したままにします。
4. Web Flasher が **ESP32-C3** / **ESP32-C6** / **ESP32-S3** を自動判別して適切なファームウェアを書き込みます。
5. **接続できない場合:** **BOOT** を押したまま **RST** を押し、**BOOT** を離してから再試行してください。

### 方法 B — 手動書き込み

[GitHub Releases](https://github.com/FloppySoft/airtrap/releases) から `airtrap-v*-<chip>-full.bin` をダウンロードし、`esptool.py` などでオフセット `0x0` に書き込みます。

---

## 3. 初期設定

1. スマホまたは PC を以下の Wi-Fi に接続します。
   - **SSID:** `airtrap`
   - **パスワード:** `airtrap!`
2. **`http://airtrap.local/`**（`.local` が引けない場合は **`http://192.168.77.1/`**）を開きます。
3. **管理者パスワードを設定**（*Options → Admin Security*）。初回は設定しやすさのため無効になっていますが、共有ネットワークでは必ず有効にしてください。
4. **自宅 Wi-Fi を登録**（*Options → Upstream Wi-Fi*）: **Scan** → ルーター選択 → パスワード入力 → **Save AP**。
5. **対象機器（テレビ・ゲーム機・IoT）を `airtrap` に接続し固定**（**Target Config** で **Target** を割り当て）。これにより以下が使えます:
   - IP 追従の動的アドレス **`target.local`**
   - **Training Mode**
   - **Target Quicklinks**（クイックリンク）

---

## 4. キルスイッチと接続操作

- **起動時は必ずオフライン（`OFFLINE_LOCAL`）です。** ローカル通信は動作しますが、インターネットへは出られません。
- **インターネット ON/OFF:** 本体の **`BOOT`** ボタンを押します（SuperMini OLED ではトグル動作）。OFF にすると即座に遮断します。
- **上部バーのボタン:** 物理スイッチが許可していれば、Web UI のステータス横ボタンでも切り替えられます。
- **オプション（*Options*）:**
  - *Persist internet state on reboot* — 再起動後もインターネット接続状態を保持します。
  - *Require hardware button to enable internet* — チェックを外すと Web UI だけで ON にできます（先に管理者パスワードを設定してください）。
  - *Button GPIO* *（C6/S3 ヘッドレスのみ）* — キルスイッチのピンを変更できます（予約済み USB ピンは拒否され、変更時は安全のためインターネットを OFF にします）。

---

## 5. ファイアウォール・ブロックリスト・Training Mode

初回起動時は **空のポリシー** のため、選択するまで何もブロックされません。

### モード（*Firewall*）

- **Blocklist** — 一致する IP・CIDR・ドメイン以外を許可。**Exceptions (Whitelist)** で特定サブドメインだけ許可できます。
- **Whitelist (Default-Deny)** — 明示的に許可したもの以外すべてブロック。
- **Reverse-DNS raw-IP check (PTR)** *（既定でオフ）* — IP 直接通信を逆引き DNS でブロックリストと照合します。

### プリセットリスト

1. **Firewall** を開き、プリセット（ゲーム機、テレビ、広告/テレメトリ）を選択。
2. **Apply Filter Lists** をクリック。
3. 大きなリストはブラウザ内で 512 KiB の Policy v2 バイナリに変換されます（一般的なドメインで約 18,000〜20,000 件）。

### Training Mode

1. 対象機器を **固定** した状態でオンラインにします。
2. **Firewall** で **Training Mode** をオンにします。
3. 対象機器からの未登録 DNS 要求はすべて **ブロック** され、**Traffic** に表示されます。
4. **Traffic** 上で許可/ブロックを個別に調整し、完了したらオフにします。

### バックアップ・復元

**Firewall** から **JSON**・**TXT**・**クリップボード** でルールを書き出し・読み込みできます。大規模なポリシーにはバイナリ形式を使います。

---

## 6. Quicklinks と Target Config

- **Target Config** では接続端末を固定（`target` / `phone` / `dev`）し、対象ホスト名（既定: `target.local`）を変更できます。
- **Quicklinks** には最大 16 個のローカル HTTP/HTTPS ショートカット（Web、SSH など）を登録でき、対象 IP の変化に自動追従してポートの疎通も確認します。

---

## 7. OLED 表示設定

OLED 搭載ボードでは *Options → Display (OLED)* から設定できます:

- **Screensaver (rotating AT logo)** — アイドル時に回転する `AT` ロゴを表示。
- **Traffic only (hide stats lines)** — 5 行すべてをリアルタイムログに使用（黒背景・白文字）。
- **Show allowed traffic (`A:` prefix)** — 許可された DNS 要求も表示。

起動時に OLED が検出されない場合は自動でヘッドレス動作になり、これらの設定は無効化されます。

---

## 8. トラブルシューティング・リセット

- **パスワードを忘れた場合:** **`BOOT` ボタンを長押し** してファクトリーリセットを実行します（設定とパスワードを消去）。
- **`FAULT` 表示 / LED 高速点滅:** **Router Status** を確認してください。多くは上位 Wi-Fi と `192.168.77.0/24` のサブネット重複またはポリシーエラーです。
- **ボタンを押しても繋がらない:** *Options → Upstream Wi-Fi* の SSID/パスワードと **Router Status** が `ONLINE_FILTERED` か確認してください。
- **Web Flasher が繋がらない:** 別のデータ用 USB ケーブルを試し、シリアルモニタを閉じるか、**BOOT** を押しながら **RST** を押し **BOOT** を離してから再試行してください。
- **ファームウェア更新後:** 設定構造の変更により保存設定が一度リセットされる場合があります。大きな更新の前にリストを書き出してください。

---

## 関連ドキュメント

- [README.ja.md](../../README.ja.md) — プロジェクト概要
- [architecture.md](../../architecture.md) — システムとファイアウォール構成（英語）
- [features.md](../../features.md) — 技術仕様とセキュリティ（英語）
- [DEV_MANUAL.md](DEV_MANUAL.md) — 開発コマンド・ビルド手順（英語）
