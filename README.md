# LocalSend for Cardputer ADV

适用于 **M5Stack Cardputer ADV** 的非官方 [LocalSend](https://github.com/localsend/localsend) 客户端。本项目实现了 [LocalSend v2 协议](https://github.com/localsend/protocol)的单文件收发功能，支持在同一局域网内与电脑或手机互传文件，直接读写 microSD（TF）卡。

[下载固件](https://github.com/airhunter/cardputer-localsend/releases/latest/download/LSend-LocalSend.bin) · [版本记录](https://github.com/airhunter/cardputer-localsend/releases) · [问题反馈](https://github.com/airhunter/cardputer-localsend/issues)

## 安装与连接

以下步骤适用于已安装 [M5 Launcher](https://github.com/bmorcelli/Launcher) 的 Cardputer ADV。请准备一张可读写的 TF 卡。

1. 下载 `LSend-LocalSend.bin`，通过读卡器或 Launcher 的 **USB** 模式将文件复制到 TF 卡。
2. 安全弹出磁盘，在 Launcher 的 **SD** 菜单中选择该文件并安装。
3. 启动应用，选择 2.4 GHz Wi-Fi。用 `;` 和 `.` 上下移动，按 `Enter` 确认。输入密码时，按 `Tab` 可切换密码显示。
4. 在电脑或手机上打开 LocalSend，确保两台设备位于同一局域网，且均已启用 HTTPS。

应用独立管理 Wi-Fi 配置。首次连接成功后，按 `Y` 保存网络，按 `N` 跳过保存。设备最多保存一组凭据，密码默认以明文存储在本机。

## 文件传输

### 接收文件

1. 在 Cardputer 上停留于应用主页。在电脑或手机的 LocalSend 中选择文件，再根据主页显示的设备名称和编号选择接收端。编号取自 IPv4 地址的最后一段。
2. 在 Cardputer 上核对发送方、文件名和大小，按 `Y` 接收或按 `N` 拒绝。45 秒内未确认，设备将自动拒绝请求。
3. 收到的文件保存在 TF 卡的 `/LocalSend/` 目录。若已有同名文件，请将待发送的文件改名后重试。

### 发送文件

1. 在主页按 `S`，选择接收设备。若列表中没有目标设备，可选择 **手动输入 IP**，输入对方的局域网 IPv4 地址。
2. 在 TF 卡中选择文件。带 `+` 的条目表示目录，按 `Enter` 打开，按 `Del` 返回上一级。
3. 核对接收设备和文件信息，按 `Y` 发送，等待对方确认接收。

## 常用操作

| 操作 | 按键 |
| --- | --- |
| 刷新附近设备 | 在主页按 `R` |
| 管理 Wi-Fi | 在主页按 `W` 切换网络或忘记已保存的网络，在列表中按 `Del` 重新扫描 |
| 更换随机设备名 | 在主页按 `N`，按 `R` 重新生成，按 `Enter` 保存或按 `Esc` 取消 |
| 查看完整文件名 | 出现「Tab 全文」提示时，按 `Tab` 翻页 |
| 取消已同意的接收请求 | 在等待对方开始上传时按 `X` |
| 切换加密模式 | 在主页按 `H`，切换到明文 HTTP 前需按 `Y` 确认 |

## 兼容性与限制

- 每次传输一个文件，大小须小于 2 GiB。文件名使用 UTF-8 编码，最长 180 字节。暂不支持批量传输、文件夹、剪贴板消息或断点续传。
- 支持可见的 2.4 GHz Wi-Fi 网络，密码仅支持可打印的 ASCII 字符。设备发现和文件传输使用默认端口 `53317`。
- 默认使用 HTTPS，暂不支持 PIN 验证。明文 HTTP 仅适用于可信网络。重新连接 Wi-Fi 或重启后恢复 HTTPS。
- 右上角的电量百分比和闪电图标均依据电池电压估算。[Cardputer ADV 无法直接读取充电状态](https://docs.m5stack.com/en/arduino/m5cardputer/battery)。

## 常见问题

**找不到附近设备**

确认两端的加密模式一致，且局域网允许设备互访。访客网络隔离或防火墙可能阻止自动发现。可在主页按 `R` 刷新，或在发送时手动输入 IP 地址。

**接收成功，但在 Launcher 中看不到文件**

在 Launcher 中启用 **CFG → See All Files**，再打开 **SD → LocalSend**。该选项控制文件列表的显示范围。

## 从源码构建

项目使用 Arduino ESP32 和 C++23，配置见 [platformio.ini](platformio.ini)。安装 PlatformIO 后，在项目根目录执行以下命令。

```sh
pio run -e m5stack-cardputer
```

构建产物为 `.pio/build/m5stack-cardputer/firmware.bin`。使用 M5 Launcher 时，请通过 TF 卡安装该文件。直接执行 PlatformIO 的 **Upload** 可能覆盖 Launcher 的分区表。

## 许可证

本项目的原创代码采用 [Apache License 2.0](LICENSE)。第三方依赖遵循各自的许可证。

本项目独立开发，与 LocalSend 官方及 M5Stack 无隶属关系。
