# LocalSend for Cardputer ADV

[English](README.md) · **简体中文**

适用于 **M5Stack Cardputer ADV** 的非官方 [LocalSend](https://github.com/localsend/localsend) 客户端。通过 [LocalSend v2 协议](https://github.com/localsend/protocol)，可在同一局域网内与电脑或手机互传文件和文件夹，直接读写 microSD（TF）卡。

[下载固件](https://github.com/airhunter/cardputer-localsend/releases/latest/download/LSend-LocalSend.bin) · [版本记录](https://github.com/airhunter/cardputer-localsend/releases) · [问题反馈](https://github.com/airhunter/cardputer-localsend/issues)

## 界面预览

| 主页 | 选择接收设备 |
|:---:|:---:|
| ![主页显示设备名、IP 地址和附近设备数量](docs/screenshots/zh-CN/home.png) | ![附近设备列表及手动输入 IP 入口](docs/screenshots/zh-CN/send-to.png) |

| 勾选文件和文件夹 | 传输进度 |
|:---:|:---:|
| ![勾选一个文件夹和两个文件](docs/screenshots/zh-CN/select-files.png) | ![上方为当前文件进度，下方为整批进度](docs/screenshots/zh-CN/progress.png) |

| 接收确认 | 查看清单 |
|:---:|:---:|
| ![接收前核对发送方、文件数量、总大小和重名处理方式](docs/screenshots/zh-CN/receive.png) | ![四个待接收文件及相对路径](docs/screenshots/zh-CN/manifest.png) |

截图保留了屏幕的原始分辨率（240 × 135），设备和文件信息均为示例。

## 安装与连接

以下步骤适用于已安装 [M5 Launcher](https://github.com/bmorcelli/Launcher) 的 Cardputer ADV。请准备一张可读写的 TF 卡。

1. 从 Releases 获取 `LSend-LocalSend.bin`，或[从源码构建](#从源码构建)。通过读卡器或 Launcher 的 **USB** 模式将固件复制到 TF 卡。
2. 安全弹出磁盘，在 Launcher 的 **SD** 菜单中选择该文件并安装。
3. 启动应用。首次使用 v0.1.9 或更高版本时，按 `1` 选择简体中文，按 `2` 选择英文。
4. 选择 2.4 GHz Wi-Fi。用 `;` 和 `.` 上下移动，按 `Enter` 确认。输入密码时，按 `Tab` 可切换密码显示。
5. 在电脑或手机上打开 LocalSend，确保两台设备位于同一局域网，且均已启用 HTTPS。

应用独立管理 Wi-Fi 配置。首次连接成功后，按 `Y` 保存网络，按 `N` 跳过保存。设备最多保存一组凭据，密码默认以明文存储在本机。

## 界面语言

在联网或离线主页按 `L` 即可切换语言，重启后保留选择。按键旁的文字表示目标语言，`Eng.` 代表英文，`中文` 代表简体中文。

切换语言不会更改设备名、Wi-Fi 配置或证书。若要生成当前语言的设备名，在主页按 `N` 预览，按 `R` 重新生成，按 `Enter` 保存或按 `Esc` 取消。

## 文件传输

### 接收文件和文件夹

1. 在 Cardputer 上停留于应用主页。在电脑或手机的 LocalSend 中选择文件或文件夹，再根据主页显示的设备名称和编号选择接收端。编号取自 IPv4 地址的最后一段。
2. 在 Cardputer 上核对发送方、文件数量和总大小。批量接收时可按 `Tab` 翻看路径清单。按 `Y` 接收整批，按 `N` 拒绝。45 秒内未确认，设备将自动拒绝请求。
3. 文件保存在 TF 卡的 `/LocalSend/` 目录，保留发送方提供的子目录层级。已有同名文件时，新文件会自动加上序号，例如 `照片/日出 (2).jpg`。

### 发送文件和文件夹

1. 在主页按 `S`，选择接收设备。若列表中没有目标设备，可选择 **手动输入 IP**，输入对方的局域网 IPv4 地址。
2. 用 `;` 和 `.` 上下移动。未勾选时，按 `Enter` 打开带 `+` 的文件夹或选择单个文件，按 `Del` 返回上一级。
3. 要发送整个文件夹或多个项目，按空格键勾选或取消勾选。同一目录下的文件和文件夹可混选，翻页保留勾选。按 `Enter` 确认所选项目，或按 `Del` 清空勾选。
4. 核对接收设备和文件清单，按 `Y` 发送。对方只同意接收部分文件时，仅发送获准的文件。

批量传输时，切换文件会保留进度页。上方进度条表示当前文件的进度，下方表示整批进度。右下角显示已完成的文件数和总数。接收时以保存成功为准，发送时以对方确认为准。

按 `X` 中止传输。若取消或发生错误，已完成的文件会保留，未完成的文件需重新发送。

## 常用操作

| 操作 | 按键 |
| --- | --- |
| 刷新附近设备 | 在主页按 `R` |
| 管理 Wi-Fi | 在主页按 `W` 切换网络或忘记已保存的网络，在列表中按 `Del` 重新扫描 |
| 切换界面语言 | 在联网或离线主页按 `L` |
| 查看固件版本 | 在主页按 `V` 查看版本号和 Build 号，再按一次恢复待机提示。离线主页直接显示这两个号码。 |
| 更换设备名 | 在主页按 `N` 预览新名称 |
| 查看完整文件名 | 出现「Tab 全文」提示时，按 `Tab` 翻页 |
| 取消传输 | 在等待上传或正在收发文件时按 `X` |
| 切换加密模式 | 在主页按 `H`，切换到明文 HTTP 前需按 `Y` 确认 |

## 兼容性与限制

- 每批不设固定文件数上限，单个文件须小于 2 GiB。文件清单和上传许可两条消息各限 4 MiB，单条 JSON 记录最多 8 KiB。清单过大时请分批发送。
- 请为传输清单和正在接收的文件预留 TF 卡空间。传输结束后，应用会删除 `/LocalSend/.ls-work/` 下的临时文件。意外断电后，下次启动并挂载 TF 卡时会清理本应用遗留的临时文件。
- 相对路径最多包含 8 层目录，按 UTF-8 编码最多 220 字节，单个名称最多 180 字节。空文件可正常传输，空文件夹不会传输。发送文件夹时跳过以点开头的隐藏项和 `System Volume Information`，接收时不接受含隐藏项或上级目录的路径。
- 暂不支持剪贴板消息和断点续传。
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

发布版本号由 [platformio.ini](platformio.ini) 中的 `custom_firmware_version` 指定。每次成功生成固件，项目根目录下 `.build-number` 中的编号都会自动加一，即使源码没有变化。清理编译缓存会保留该文件。

换电脑前，将 `.build-number` 与源码一起提交并推送。在另一台电脑上克隆仓库或拉取最新提交后，下一次编译会接着该分支的编号往下排。两台电脑各自编译而未同步时，可能产生相同的编号。

## 许可证

本项目的原创代码采用 [Apache License 2.0](LICENSE)。第三方依赖遵循各自的许可证。

本项目独立开发，与 LocalSend 官方及 M5Stack 无隶属关系。
