🇬🇧 [English](README.md) · 🇩🇪 [Deutsch](README.de.md) · 🇪🇸 [Español](README.es.md) · 🇫🇷 [Français](README.fr.md) · 🇨🇳 [中文](README.zh-CN.md) · 🇯🇵 [日本語](README.ja.md) · 🇧🇷 [Português](README.pt-BR.md)

# airtrap Router

[![Buy me a Gemini subscription](https://img.shields.io/badge/Sponsor-Buy%20me%20a%20Gemini%20subscription-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/FloppySoft)

**コーヒーメーカーにアプリが必要？かわいいね。**

<p align="center">
  <img src="docs/assets/airtrap-oled-animated.svg" alt="airtrap PCB アニメーション：72×40 OLED が Training Mode 中にブロックしたドメインを表示" width="280">
  <br>
  <sub>このルーターはほんの数ドルであなたのものに。</sub>
</p>

Internet of Shit 向けの **エアギャップ優先 ESP32 ルーター** です。テレビ・ゲーム機・IoT 機器とインターネットの間に挟むだけで、どの宛先と通信しているかを可視化し、ブロックする宛先を教え込んだり、プリインストール済みのブロックリストを使ったりできます。

**週末を設定ファイルに溶かさない Pi-hole** のようなもの。Raspberry Pi も Docker も YAML も不要。書き込んで Wi-Fi に繋いで管理画面を開くだけ。

<p align="center">
  <img src="docs/assets/airtrap-hero.svg" alt="テレビ、ゲーム機、IoT 機器の DNS/IPv4 通信を airtrap がフィルタリング。許可された通信のみインターネットへ到達し、広告・テレメトリ・トラッカーをブロック。起動時はオフライン。" width="960">
</p>

**ESP32-C3 SuperMini OLED**（`0.42"` `72×40` SSD1306）向けに作られており、ヘッドレスの **C3**・**C6**・**S3** ボードにも対応します。ESP32・ESP32-S2・ESP32-C2・ESP32-H2 は非対応です。Web Flasher が適切なビルドを自動選択します。

<p align="center">
  <img src="docs/assets/supported-boards.svg" alt="対応 ESP32 バリアント：ESP32-C3、ESP32-C6、ESP32-S3" width="480">
</p>

## 特徴

<p align="center">
  <img src="docs/assets/ui-gallery.gif" alt="airtrap モバイル Web UI：Quicklinks、Firewall training、Firewall、Exceptions" width="320">
</p>

- **すぐ使える。** ゲーム機・テレビ・広告/テレメトリ用のブロックリストプリセットをワンクリックで有効化。
- **ブラウザから導入。** Chrome/Edge の Web Flasher で直接書き込み — ツールチェーン不要。
- **エアギャップ優先。** 起動時はオフライン。物理キルスイッチを入れたときだけ通信。フェイルクローズ設計。
- **Training Mode。** OLED と管理画面で DNS 要求をリアルタイム確認し、その場で許可・ブロック。
- **`target.local` + クイックリンク。** 対象機器の IP 変化に追従するエイリアスと、死活監視付きショートカット。
- **フォークしやすい。** プロファイルパックでブランド・プリセット・エンドポイントをコア変更なしで調整可能。

## 注意点・制約

- **速度の制約。** ESP32-C3 の Wi-Fi NAPT はフィルタリングや更新には十分ですが、高速ダウンロードや低遅延ゲームには不向きです。
- **容量の制約。** 4 MB フラッシュ、512 KiB Policy v2 スロット（ブラウザコンパイラで典型的に約 1.8〜2 万ドメイン。レガシー JSON API は各リスト 1,024 件まで）。ログは小型 RAM リングバッファです。
- **家庭用ルーターではない。** 少数デバイスの隔離・監視向けであり、メインルーターや宅内全体の Pi-hole / VPN の代替ではありません。IPv4 専用。

## クイックスタート

1. Chrome / Edge / Brave で **[airtrap Web Flasher](https://floppysoft.github.io/airtrap/)** を開きます。
2. *データ通信対応* USB ケーブルでボードを接続し、**Connect & Install** をクリック。
   - 新規ボード：**Erase device** にチェック。更新：設定維持のためチェックを外す。
   - 繋がらない場合：**BOOT** を押したまま **RST** を押し、**BOOT** を離して再試行。
3. Chrome がない場合：[Releases](https://github.com/FloppySoft/airtrap/releases) から `airtrap-v*-full.bin` を取得。

次に：

1. Wi-Fi **`airtrap`**（パスワード `airtrap!`）に接続し、**`http://airtrap.local/`** を開きます。
2. **管理者パスワードを設定**（*Options → Admin Security*）— 初期状態は無効なので、信頼できるネットワーク以外では必ず有効に。
3. **自宅 Wi-Fi を追加**（*Options → Upstream Wi-Fi*：Scan → 選択 → パスワード → **Save AP**）。
4. テレビ・ゲーム機・コーヒーメーカーを `airtrap` に繋いで **Target Config** で固定すると、`target.local`・Training Mode・クイックリンクが使えます。

## マニュアル

- **[ユーザーマニュアル](docs/manual/USER_MANUAL.ja.md)** — 書き込み、初期設定、キルスイッチ、ブロックリスト、Training Mode、バックアップ、画面設定、トラブルシューティング。
- **[開発者マニュアル](docs/manual/DEV_MANUAL.md)** — 全コマンド、マルチボードビルド、書き込み、テスト、lint、フォーク、CI/リリース（英語）。
- **[アーキテクチャ](architecture.md)** — コンポーネント、タスク、ファイアウォール/DNS パイプライン、A/B ポリシー保存、ステートマシン（英語）。
- **[機能・技術ガイド](features.md)** — 技術仕様、セキュリティ注意事項、ブロックリスト出典、プロファイルパック（英語）。

## 開発手法

本プロジェクトは **SDD 認定**（[Slop-Driven Development](https://gist.github.com/FloppySoft/5bce870eef126542f4a89f54bb06eaa1)）です。サイクルは *red, red, green, green, reslop*。

TDD に似ていますが、認定証は自己発行で、テストは人間ではなく AI のミスを捕まえるためにあります。ご安心を：**148 ホストテスト通過・cppcheck 問題なし** — 厳密に検証された slop です。

## ライセンス

[MITNC-1.1](LICENSE)（`LicenseRef-MITNC-1.1`、ソースアベイラブル）。コミュニティリストは各自のライセンスに従います — [features.md](features.md#community-blocklists--licensing) を参照。
