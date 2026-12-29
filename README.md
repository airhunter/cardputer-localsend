# LocalSend for Cardputer ADV

在 M5Stack Cardputer ADV 与局域网中的 LocalSend 设备之间收发单个文件。这个非官方客户端使用 [LocalSend v2 协议](https://github.com/localsend/protocol)，通过 TF 卡读写文件。

## 第一次使用

直接安装可以从 [GitHub Releases 下载 v0.1.8 固件](https://github.com/airhunter/cardputer-localsend/releases/tag/v0.1.8)，在 **Assets** 中选择 `LSend-LocalSend.bin`，然后从第 2 步开始。只有自行编译时才需要第 1 步。

1. 在包含 `platformio.ini` 的工程目录执行 `pio run -e m5stack-cardputer`，或在编辑器中点击 PlatformIO 的 **Build**。本工程用 Espressif 32 9.0.0、Arduino ESP32 4.0.0、M5Cardputer 1.2.0 和 C++23 编译验证。配置 `platform = espressif32` 未固定平台版本。证书代码依赖 mbedTLS 4 和 PSA Crypto。
2. 使用 [M5 Launcher](https://github.com/bmorcelli/Launcher/wiki/Explaining-the-project) 时，将下载的固件或自行编译的 `.pio/build/m5stack-cardputer/firmware.bin` 复制到 TF 卡。建议在卡上改名为 `LSend - LocalSend.bin`。安全弹出 USB 磁盘，回到 Launcher 的 SD 菜单选择该文件并安装。只需这一个应用镜像。PlatformIO 的 Upload 会直接写入设备，可能覆盖 Launcher 的分区布局。
3. 在机身上用 `;` 和 `.` 上下移动，按 Enter 确认，按 Esc 返回。选择 2.4 GHz Wi-Fi，键入密码，按 Tab 可切换显隐，按 Enter 连接。首次选择网络时按 Esc 会进入离线主页，按 W 可重新选择。支持可见的家庭 Wi-Fi 和开放网络，密码键入支持可打印 ASCII 字符。
4. 连上后按 Y 会把一组 Wi-Fi 凭据保存到本机 NVS，按 N 只在本次连接中使用。默认 NVS 不加密。设备证书和私钥在首启时生成并尝试保存在同一命名空间。应用不读取 Launcher 的 Wi-Fi 配置。
5. 电脑打开 LocalSend，保持加密开启。两端应在可互访的同一局域网。机身和电脑会显示同一个中文设备名，例如“自由的雪梨”。名字旁的编号取自 IPv4 地址最后一段，例如 `192.168.1.42` 对应 `#42`。

Launcher 3.1.0 从 TF 卡安装时[取文件名作为应用名](https://github.com/bmorcelli/Launcher/blob/3.1.0/src/app_registry.cpp#L363-L381)，[图标取前五个字母并转为大写](https://github.com/bmorcelli/Launcher/blob/3.1.0/src/main.cpp#L518-L526)。本版应用名为 `LSend - LocalSend`，图标为 `LSEND`。已安装的应用也可以从主菜单选中，按 Enter，选 [Rename App](https://github.com/bmorcelli/Launcher/blob/3.1.0/src/app_registry.cpp#L669-L672) 修改显示名。此操作不会更新固件，也不会修改局域网中的设备名。

## 设备名和指纹

首次联网或从旧版升级后首次联网时，程序随机组合形容词和水果，生成设备名并保存在 NVS 的 `ls-adv` 命名空间。重启和切换 Wi-Fi 都会沿用它。清除这份数据后会重新生成。桌面端若给收藏设备设置了备注，显示名可能以备注为准。

在主页按 **N** 预览新名字，按 **R** 再换一个，按 **Enter** 保存并立即广播，或按 **Esc** 保留原名。换名不会改变 Launcher 应用名、证书、文件或 Wi-Fi 配置。

[LocalSend 协议](https://github.com/localsend/protocol#2-fingerprint)用指纹区分设备。HTTPS 下，指纹是设备证书的 SHA-256 摘要。换名页和发送确认页显示前 12 位，程序核对完整指纹。HTTP 下只显示临时 ID，不能用于验证身份。名字可能重复，`#编号` 会随 IP 变化。

## 做一次往返测试

- 在电脑上新建一个小文件，例如 `hello.txt`，通过 LocalSend 的文件选择器发送给屏幕显示的设备。不要选择文本消息。
- 核对屏幕上的来源、大小和文件名。按 Y 同意，按 N 拒绝。45 秒未确认会拒绝。确认后等待上传期间可以按 X 取消。接收成功后文件位于 TF 卡的 `/LocalSend/hello.txt`。
- 保存时会重新打开最终文件并检查大小。成功后，发送方会出现在附近设备列表中。两分钟内没有收到新的设备信息时，记录会过期，TF 卡上的文件仍会保留。
- 在机身主页按 S，选电脑，打开 `+ LocalSend`，选 `hello.txt`，核对目标后按 Y 发送。电脑端确认接收，比较两份文件。Windows 可用 `Get-FileHash` 分别计算 SHA-256。
- 如果列表里没有电脑，按 S 选择 `[手动输入 IP]`，按 Enter 输入电脑的局域网 IPv4 地址，再按 Enter。设备会在当前传输模式下查询对方的 53317 端口。查询成功后进入文件选择，发送前请核对电脑名称和指纹。空输入时按 DEL 返回。
- 只在主页等待接收，选择文件和操作菜单时暂停处理新的网络请求。一次只处理一份申请。接收时先写临时文件，长度正确且可选 SHA-256 校验通过后再改名。已存在的文件不会被覆盖。

## 控制和排查

右上角常驻电池图标和电量百分比，约每 5 秒采样一次。电量不超过 20% 时显示深红色，无法读取时显示 `--%`。Cardputer ADV 根据电池电压估算电量，插拔 USB 时读数可能变化。文件收发进度显示在进度条上方。

电池内的黄色闪电表示可能正在充电。[Cardputer ADV 无法直接读取充电状态和电流](https://docs.m5stack.com/en/arduino/m5cardputer/battery)，充电时电源开关应拨到 ON。连续两次采样比基准高至少 30 mV 才显示闪电。电压回落至少 40 mV、约两分钟未再明显升压、显示 100% 或读数无效时隐藏。开机前已经插线或充电较慢时可能延迟显示，负载变化也可能造成误判。

电量左侧显示当前网络、传输模式、列表位置或剩余确认时间。橙色标题提醒你留意明文模式或错误信息。底栏的键帽表示当前可用的操作。列表中用 `;` 和 `.` 上下移动，Del 在 Wi-Fi 列表中重新扫描，在文件列表中返回上一级。

| 操作 | 作用 |
|---|---|
| Tab | 列表或收发确认框出现“Tab 全文”时，逐页查看完整内容，最后一页再按一次返回。查看全文期间确认倒计时继续。输入密码时切换显隐 |
| S | 从主页选择附近设备或手动输入对方 IP，再选择 TF 卡上的文件，按 Y 确认发送 |
| N | 打开设备名称页，查看指纹前缀或临时 ID，预览随机名称 |
| X | 同意接收后，在等待对方开始上传时取消本次接收。传输开始后请等待完成，不要拔卡 |
| R | 立即发送 LocalSend 设备通告，设备列表中的旧记录最多保留两分钟 |
| W | 打开 Wi-Fi 列表，按 Esc 保留当前连接并返回。选择新网络并提交密码后才切换。列表末尾可忘记已保存的网络 |
| H | 切换加密模式。进入明文 HTTP 前需要按 Y 确认，重新联网或重启恢复 HTTPS |
| PlatformIO Monitor | 115200，查看网络就绪、TLS 和收发状态 |

默认使用 HTTPS，发送前比对对端证书与发现时的指纹。接收方要求发送端提供客户端证书。发现广播本身未经身份验证，首次连接请核对对方设备与指纹，避免在陌生网络接收文件。HTTP 仅用于可信网络下的兼容测试，设备列表只显示与当前模式相同的设备。

电脑找不到设备时，按 R 后等待几秒，检查两端加密设置、访客网络隔离和防火墙。默认使用 UDP 组播 `224.0.0.167:53317` 和 TCP 端口 `53317`。也可以在电脑端手动指定机身显示的 IP。出现重名提示时先更改文件名再发送。

### Wi-Fi 扫描和附近设备发现

打开 Wi-Fi 列表或在列表里按 Del 才会扫描热点。输密码时按 Fn 加左上角的 Esc 键可退回原列表，密码为空时也可按 Del 返回。如果新网络连接失败，按 Esc 返回时会尝试重连原网络，失败则停在离线主页。

连接 Wi-Fi 后立即发出一次 LocalSend 组播通告。在主页时，距上次发出通告超过 30 秒会自动再发。回应其他设备的通告也会重新计时。等候已批准的上传时暂停定时通告，操作菜单和传输期间主循环暂停，结束后继续。按 R 可立即刷新。HTTPS 模式下主动通告时短暂关闭 Wi-Fi 省电，通常约两秒后恢复，期间仍可接收来自其他设备的消息。

### 验证电脑自动发现

1. 在电脑上保持 LocalSend 的默认搜索超时和 HTTPS。此前做过延时实验的 Windows 1.17.0 用户，可将「设置 → 高级设置 → 网络 → 搜索设备超时」恢复为 `500` 毫秒，随后从系统托盘退出并重新打开 LocalSend。
2. 在 Cardputer 上重新启动应用，停在主页。先不要发送文件或手动输入 IP，以免已有记录干扰判断。按一次 R，等几秒后按 S 核对设备名称和 IP。
3. 需要区分发现路径时打开 115200 串口监视器。`registered` 表示电脑主动注册成功。`queued HTTPS query` 表示电脑提前断开，已安排回查。`HTTPS query verified` 表示回查通过证书核对。收到 UDP 消息也能直接发现对方。

v0.1.4 在发出 HTTPS 设备通告后短暂关闭 Wi-Fi 省电，以减少收包等待。若同一子网的设备在两秒内接入并提前中断 TLS 通信，固件会在空闲时向该来源地址的默认端口查询 `/info`。每轮最多四个地址，每个地址最多一次。回查不遍历网段，不降级为 HTTP，也不会发送文件。文件发送仍需按 Y 确认。

如果在 Launcher 的 USB 模式下看得到接收的文件，在 SD 菜单里却看不到，请打开 `CFG → See All Files`，勾选后重新进入 `SD → LocalSend`。Launcher 默认会隐藏扩展名为 `.bin` 以外的文件。此设置只影响 Launcher 的文件列表。

首版暂不支持批量、文件夹、剪贴板消息、PIN、断点续传或隐藏网络。文件名最长 180 个 UTF-8 字节，不接收路径或隐藏文件，单文件小于 2 GiB。尚需实机确认射频环境、显示、按键、TF 卡和官方客户端互操作。

## 在 esp32sim 检查横屏

1. 在 [esp32sim](https://mikroverk.github.io/esp32sim/run.html?wasm) 打开 Configure，选择 Cardputer ADV，确认 Flash 为 8 MB、PSRAM 为 0 MB。
2. 使用同一次编译在 `.pio/build/m5stack-cardputer/` 生成的四个文件，依次将 `bootloader.bin`、`partitions.bin`、`firmware.bin` 和 `firmware.elf` 填入 bootloader、partition-table、app.bin 和 app.elf。
3. WiFi 填 `ssid=LabNet,psk=12345678,chan=1`，stubs 填 `_Z9mountCardv=1`。它只让模拟器跳过未实现的 SPI 读卡检查。留空 stubs 可单独检查读卡失败界面。
4. 点击 Boot，保持页面 rotate 为 `0°`。屏幕应正向显示选择网络的标题、列表和底部操作提示。选择 LabNet，输入测试密码 `12345678`，按 Enter，再按 N。进入主页后按 H 检查确认框，按 N 返回。

此配置只用于界面测试。模拟器没有提供有效的电池电压时，右上角会显示 `--%`。真实电量、TF 卡读写和局域网互传仍需实机验证。

## 从哪里读代码

- `src/main.cpp` 管理启动、设备发现、按键和请求分发。`src/discovery.h` 控制回查时限和去重。
- `src/setup.cpp` 负责设备名、Wi-Fi、挂载 TF 卡和浏览文件。`src/ui.cpp` 负责小屏幕和键盘。
- `src/charging.h` 根据电压变化控制闪电提示。使用 C++23 编译器执行 `g++ -std=c++23 -Isrc -fsyntax-only test/charging.cpp` 可验证采样波动、升压、回落和超时处理。
- `src/protocol.cpp` 编解码设备信息、文件信息与上传许可。`src/http.cpp` 解析分段到达的 HTTP 数据。
- `src/transport.cpp` 使用系统提供的 mbedTLS 和 PSA 生成设备证书、进行 TLS 握手并核对指纹。
- `src/transfer.cpp` 依次执行发送申请、用户确认、分块传输和结果确认。
- `test/native.cpp` 是不需要单片机的测试。用本机 C 编译器编译 cJSON 1.7.19 的 `cJSON.c`，再用 C++23 编译器将其与 `src/protocol.cpp`、`src/http.cpp` 和 `test/native.cpp` 链接。头文件搜索路径包含 `src` 和 cJSON 目录，保留断言。

## 许可

本项目原创代码使用 [Apache-2.0](LICENSE)。相关依赖保留各自的许可。本项目与 LocalSend 官方及 M5Stack 无隶属关系。
