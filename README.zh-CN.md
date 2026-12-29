🇬🇧 [English](README.md) · 🇩🇪 [Deutsch](README.de.md) · 🇪🇸 [Español](README.es.md) · 🇫🇷 [Français](README.fr.md) · 🇨🇳 [中文](README.zh-CN.md) · 🇯🇵 [日本語](README.ja.md) · 🇧🇷 [Português](README.pt-BR.md)

# airtrap Router

[![Buy me a Gemini subscription](https://img.shields.io/badge/Sponsor-Buy%20me%20a%20Gemini%20subscription-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/FloppySoft)

**连你的咖啡机都需要 App？真可爱。**

<p align="center">
  <img src="docs/assets/airtrap-oled-animated.svg" alt="airtrap PCB 动画：72×40 OLED 在 Training Mode 下实时记录被拦截域名" width="280">
  <br>
  <sub>只要几美元，这台路由器就能归你。</sub>
</p>

专为各种“智障物联网”设备打造的 **物理断网优先（airgap-first）ESP32 路由器**。把它放在电视、游戏机或 IoT 设备与互联网之间，它会清楚显示这些设备正在联系谁 — 然后让你教它要拦截什么，或直接使用预装的过滤列表。

把它想成 **Pi-hole，但不用浪费一整个周末折腾配置文件**。无需树莓派、无需 Docker、无需 YAML。刷写固件、连接 Wi-Fi、打开管理页，完成。

<p align="center">
  <img src="docs/assets/airtrap-hero.svg" alt="电视、游戏机与 IoT 设备经由 airtrap 发送 DNS 和 IPv4 流量。允许的目标访问互联网，广告、遥测与追踪器被拦截。默认离线。" width="960">
</p>

专为 **ESP32-C3 SuperMini OLED**（`0.42"` `72×40` SSD1306）打造，同时也支持无屏幕的 **C3**、**C6** 与 **S3** 开发板。不支持 ESP32、ESP32-S2、ESP32-C2 和 ESP32-H2。网页刷写器会自动选择对应固件。

<p align="center">
  <img src="docs/assets/supported-boards.svg" alt="支持的 ESP32 型号：ESP32-C3、ESP32-C6、ESP32-S3" width="480">
</p>

## 特性

<p align="center">
  <img src="docs/assets/ui-gallery.gif" alt="airtrap 移动端管理界面：Quicklinks、Firewall training、Firewall、Exceptions" width="320">
</p>

- **开箱即用。** 内置游戏机、电视和广告/遥测过滤预设，一键启用。
- **浏览器刷写。** 通过 Chrome/Edge 打开网页刷写器即可安装 — 无需搭建工具链。
- **物理断网优先。** 启动即离线，只有按下实体开关才允许联网；故障关闭防火墙。
- **Training Mode。** 在 OLED 和网页上实时查看 DNS 请求，随时放行或拦截。
- **`target.local` + 快捷链接。** 动态域名自动跟随目标设备 IP，并提供端口探测快捷方式。
- **易于二开。** 通过 Profile 包自定义品牌、预设和端点，无需修改核心代码。

## 局限性

- **速度有限。** ESP32-C3 上的 Wi-Fi NAPT 适合过滤和更新，不适合满速下载或低延迟游戏。
- **存储有限。** 4 MB Flash，Policy v2 槽位为 512 KiB（浏览器二进制编译器典型可容纳约 18k–20k 域名；旧版 JSON API 每列表上限 1,024 条）。流量日志为小型 RAM 环形缓冲区。
- **不是家庭主路由。** 适合隔离和观察少数设备，不能替代主路由、全网 Pi-hole 或 VPN。仅支持 IPv4。

## 快速开始

1. 用 Chrome/Edge/Brave 打开 **[airtrap 网页刷写器](https://floppysoft.github.io/airtrap/)**。
2. 用 *数据* USB 线连接开发板，点击 **Connect & Install**。
   - 新板子：勾选 **Erase device**。升级：保持不勾选以保留设置。
   - 无法连接？按住 **BOOT**，点按 **RST**，松开 **BOOT** 后重试。
3. 没有 Chrome？前往 [Releases](https://github.com/FloppySoft/airtrap/releases) 下载 `airtrap-v*-full.bin`。

然后：

1. 连接 Wi-Fi **`airtrap`**（密码 `airtrap!`），打开 **`http://airtrap.local/`**。
2. **设置管理员密码**（*Options → Admin Security*）— 默认免密，仅在受信任网络下合适。
3. **添加家庭 Wi-Fi**（*Options → Upstream Wi-Fi*）：Scan → 选择 → 输入密码 → **Save AP**。
4. 将电视、主机或咖啡机连接到 `airtrap` 并在 **Target Config** 中固定，即可使用 `target.local`、Training Mode 和快捷链接。

## 手册

- **[用户手册](docs/manual/USER_MANUAL.zh-CN.md)** — 刷写、设置、物理开关、过滤列表、Training Mode、备份、显示选项与故障排查。
- **[开发者手册](docs/manual/DEV_MANUAL.md)** — 全部命令、多板构建、刷写、测试、Lint、二开与 CI/发布流程（英文）。
- **[架构文档](architecture.md)** — 组件、任务、防火墙与 DNS 流程、A/B 策略存储与状态机（英文）。
- **[功能与技术指南](features.md)** — 技术特性、安全说明、过滤列表来源与 Profile 包（英文）。

## 开发方法论

本项目通过 **SDD 认证**（[Slop-Driven Development](https://gist.github.com/FloppySoft/5bce870eef126542f4a89f54bb06eaa1)），开发循环为 *red, red, green, green, reslop*。

有点像 TDD，只不过证书是自己发的，测试用来抓 AI 的错，而不是你的。放心：**148 项主机测试通过，cppcheck 零缺陷** — 这是经过严格验证的 slop。

## 许可证

[MITNC-1.1](LICENSE)（`LicenseRef-MITNC-1.1`，源码可用）。社区过滤列表保留各自许可证 — 详见 [features.md](features.md#community-blocklists--licensing)。
