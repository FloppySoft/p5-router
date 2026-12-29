🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — 用户手册

airtrap 是一款口袋大小的 **物理断网优先（airgap-first）** Wi-Fi 过滤路由器，适用于电视、游戏主机和物联网设备。它每次开机默认离线，仅在你允许时才连接互联网。

---

## 1. 支持的硬件

- **ESP32-C3 SuperMini OLED**（`0.42"` `72×40` SSD1306）— 主目标板；未连接屏幕时也可运行。
- **ESP32-C6** 与 **ESP32-S3** — 无屏幕模式（4 MB 及以上 Flash；尚未在实机上验证）。
- **不支持：** 经典 ESP32、ESP32-S2、ESP32-C2、ESP32-H2。

---

## 2. 刷写固件

### 方式 A — 网页刷写器（推荐，无需安装依赖）

1. 使用 Chrome、Edge 或 Brave 打开 **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)**。
2. 使用 **数据 USB 线** 连接开发板（仅充电线无法识别）。
3. 点击 **Connect & Install** 并选择串口。
   - **新开发板：** 勾选 **Erase device**。
   - **升级固件：** 取消勾选以保留原有设置。
4. 网页刷写器会自动识别 **ESP32-C3**、**ESP32-C6** 或 **ESP32-S3** 并刷入对应固件。
5. **无法连接？** 按住 **BOOT**，轻按 **RST**，松开 **BOOT** 后重试。

### 方式 B — 手动刷写

从 [GitHub Releases](https://github.com/FloppySoft/airtrap/releases) 下载 `airtrap-v*-<chip>-full.bin`，使用 `esptool.py` 或其他 ESP 工具从偏移量 `0x0` 写入。

---

## 3. 首次设置

1. 将手机或电脑连接到 Wi-Fi：
   - **SSID：** `airtrap`
   - **密码：** `airtrap!`
2. 打开 **`http://airtrap.local/`**（若 `.local` 无法解析，访问 **`http://192.168.77.1/`**）。
3. **设置管理员密码**（*Options → Admin Security*）。首次启动默认关闭密码以方便配置，在公共或共享网络使用前请务必开启。
4. **配置家庭 Wi-Fi**（*Options → Upstream Wi-Fi*）：点击 **Scan**，选择上级路由器，输入密码并点击 **Save AP**。
5. **连接并固定目标设备**（电视、主机或 IoT 设备）到 `airtrap` Wi-Fi，在 **Target Config** 中将其设为 **Target**。完成后可启用：
   - 动态地址 **`target.local`**（自动跟随 IP 变化），
   - **Training Mode**，以及
   - **Target Quicklinks**（快捷链接）。

---

## 4. 物理开关与联网控制

- **每次启动均处于离线状态（`OFFLINE_LOCAL`）。** 已连接设备之间的局域网通信正常，但无法访问互联网。
- **开启/关闭联网：** 按下实体 **`BOOT`** 按钮（SuperMini OLED 上为轻触切换）。关闭后立即切断互联网。
- **顶部按钮：** 物理开关允许时，也可点击状态徽章旁的按钮在网页端切换联网。
- **可选设置（*Options*）：**
  - *Persist internet state on reboot* — 重启后记住联网状态。
  - *Require hardware button to enable internet* — 取消勾选后可纯网页端开启联网（请先设置管理员密码！）。
  - *Button GPIO* *（仅限 C6/S3 无屏幕板）* — 可自定义实体按钮引脚（会拒绝保留的 USB 引脚；修改引脚会自动断开联网以确保安全）。

---

## 5. 防火墙、过滤列表与 Training Mode

首次启动采用 **空策略**，在你选择规则前不会拦截任何域名。

### 模式（*Firewall*）

- **Blocklist（黑名单模式）** — 默认放行，拦截匹配的 IP、CIDR 与域名。可通过 **Exceptions (Whitelist)** 为被拦截的主域名添加放行子域名。
- **Whitelist (Default-Deny)（白名单模式）** — 默认全部拦截，仅放行明确允许的目标。
- **Reverse-DNS raw-IP check (PTR)** *（默认关闭）* — 通过反向 DNS 检查直连 IP 是否命中黑名单。

### 预设过滤列表

1. 展开 **Firewall**，勾选一个或多个预设（游戏机、电视、广告/遥测）。
2. 点击 **Apply Filter Lists**。
3. 大型列表会在浏览器端编译为 512 KiB Policy v2 二进制格式（典型可容纳约 18,000–20,000 条域名）。

### Training Mode

1. 在目标设备已 **固定** 且处于联网状态时使用。
2. 在 **Firewall** 中开启 **Training Mode**。
3. 来自目标设备的所有未匹配 DNS 请求都会被 **拦截** 并记录在 **Traffic** 中。
4. 在 **Traffic** 中逐条点击放行或拦截，完成后关闭 Training Mode。

### 备份与恢复

在 **Firewall** 中可直接以 **JSON**、**TXT** 或 **剪贴板** 导出/导入规则；超大型策略可使用二进制导出。

---

## 6. Quicklinks 与 Target Config

- **Target Config** 可固定已连接设备（`target` / `phone` / `dev`）并自定义目标主机名（默认：`target.local`）。
- **Quicklinks** 最多可保存 16 个本地 HTTP/HTTPS 快捷链接（网页管理、SSH 等），自动跟随目标设备 IP 并探测端口可达性。

---

## 7. OLED 显示选项

在带 OLED 屏幕的开发板上，打开 *Options → Display (OLED)*：

- **Screensaver (rotating AT logo)** — 空闲时显示旋转的 `AT` 标志。
- **Traffic only (hide stats lines)** — 全部 5 行均用于显示实时流量日志（黑底白字）。
- **Show allowed traffic (`A:` prefix)** — 同时显示已放行的 DNS 请求。

若启动时未检测到 OLED 屏幕，airtrap 会自动以无屏幕模式运行并禁用这些选项。

---

## 8. 故障排查与恢复出厂设置

- **忘记管理员密码：** **长按 `BOOT` 按钮** 触发恢复出厂设置（清除保存的配置与密码）。
- **显示 `FAULT` / 指示灯快闪：** 查看 **Router Status**，通常是因为上级 Wi-Fi 与 `192.168.77.0/24` 网段冲突或策略异常。
- **按下按钮后仍无网络：** 检查 *Options → Upstream Wi-Fi* 的 SSID/密码，并确认 **Router Status** 显示 `ONLINE_FILTERED`。
- **网页刷写器无法连接：** 更换 USB *数据线*、关闭串口监视器，或按住 **BOOT**、轻按 **RST**、松开 **BOOT** 后再点击 **Connect & Install**。
- **升级固件后：** 涉及配置结构变更时，已保存设置可能重置一次；重大更新前请先导出过滤列表。

---

## 更多文档

- [README.zh-CN.md](../../README.zh-CN.md) — 项目简介
- [architecture.md](../../architecture.md) — 系统与防火墙架构（英文）
- [features.md](../../features.md) — 技术特性与安全说明（英文）
- [DEV_MANUAL.md](DEV_MANUAL.md) — 开发者命令与构建指南（英文）
