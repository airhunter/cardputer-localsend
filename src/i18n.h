#pragma once

#include <cstdint>

namespace txt {
// 数值用于 NVS 存储。0 表示尚未选择，升级时保留已保存的语言。
enum class Language : uint8_t { Chinese = 1, English = 2 };
inline Language language = Language::Chinese;
inline bool english() { return language == Language::English; }

// 两种语言的固定文案成对存放在固件里，绘制时按需取值。动态文件名、SSID 和设备名原样显示。
struct Text {
    const char* zh;
    const char* en;
    const char* operator()() const { return english() ? en : zh; }
};

// 通用操作与列表
inline constexpr Text Back{"返回", "Back"};
inline constexpr Text Cancel{"取消", "Cancel"};
inline constexpr Text Save{"保存", "Save"};
inline constexpr Text Next{"下页", "Next"};
inline constexpr Text Ok{"确定", "OK"};
inline constexpr Text Select{"选择", "Move"};
inline constexpr Text More{"全文", "More"};
inline constexpr Text Details{"完整内容", "Details"};
inline constexpr Text BackToList{"返回列表", "To list"};
inline constexpr Text AnyKey{"任意键", "Any key"};
inline constexpr Text AutoReturn{"4 秒后自动返回", "Back in 4s"};
inline constexpr Text Seconds{" 秒", "s"};
inline constexpr Text Reboot{"请重启设备", "Restart the device"};
inline constexpr Text Connect{"连接", "Connect"};
inline constexpr Text ConnectFailed{"连接失败", "Connection failed"};
inline constexpr Text HttpPlain{"HTTP 明文", "Plain HTTP"};

// 语言与设备名称
// 主页上四个半角字符与两个汉字等宽，和上一行的“换名 / Name”对齐。
inline constexpr Text OtherLanguage{"Eng.", "中文"};
inline constexpr Text UnsavedLanguage{"语言设置未保存", "Language not saved"};
inline constexpr Text SessionOnly{"仅本次启动有效", "Applies until restart"};
inline constexpr Text Rename{"换名", "Name"};
inline constexpr Text DeviceName{"设备名称", "Device name"};
inline constexpr Text CurrentName{"当前", "Now"};
inline constexpr Text CandidateName{"换成", "New"};
inline constexpr Text Fingerprint{"证书指纹", "Fingerprint"};
inline constexpr Text TemporaryId{"临时 ID", "Temp ID"};
inline constexpr Text SameFingerprint{"改名不会改变证书指纹", "Renaming keeps the fingerprint"};
inline constexpr Text NewId{"切换模式后 ID 会变化", "Mode changes reset this ID"};
inline constexpr Text Another{"换一个", "Next"};
inline constexpr Text NotSaved{"名称未保存", "Name not saved"};
inline constexpr Text UsableNow{"本次仍可使用", "Valid for this session"};
inline constexpr Text NameMayChange{"重启后可能更换名称", "Name may change on reboot"};
inline constexpr Text NameKept{"已保留原名称", "Previous name kept"};
inline constexpr Text Renamed{"已更新设备名称", "Device name updated"};
inline constexpr Text RetryRename{"名称已保存，按 R 重试通告", "Name saved. Press R to retry"};

// 主页、发现和证书
inline constexpr Text Nearby{"附近 ", "Nearby "};
inline constexpr Text DeviceCountSuffix{" 台", ""};
inline constexpr Text Card{"TF", "SD"};
inline constexpr Text Idle{"等待接收文件...", "Ready to receive"};
inline constexpr Text Send{"发送", "Send"};
inline constexpr Text Refresh{"刷新", "Scan"};
inline constexpr Text Network{"网络", "Wi-Fi"};
inline constexpr Text Encryption{"加密", "HTTPS"};
inline constexpr Text CancelReceive{"取消接收", "Cancel transfer"};
inline constexpr Text Cancelled{"已取消", "Cancelled"};
inline constexpr Text Offline{"离线", "Offline"};
inline constexpr Text Disconnected{"Wi-Fi 未连接", "Wi-Fi disconnected"};
inline constexpr Text ConnectHint{"连接网络后即可收发文件", "Connect to transfer files"};
inline constexpr Text PickNetwork{"选择网络", "Choose Wi-Fi"};
inline constexpr Text InitCert{"正在初始化设备证书...", "Loading device certificate..."};
inline constexpr Text CertFailure{"证书初始化失败", "Certificate error"};
inline constexpr Text CheckNvs{"请检查串口日志和 NVS", "Check serial logs and NVS"};
inline constexpr Text PortFailure{"端口启动失败", "Port unavailable"};
inline constexpr Text NoMulticast{"组播失败，请手动输入 IP", "Multicast failed. Enter IP"};
inline constexpr Text RetryAnnouncement{"通告失败，请按 R 重试", "Discovery failed. Retry with R"};
inline constexpr Text Announced{"已重新广播", "Discovery request sent"};
inline constexpr Text SwitchToHttp{"切换到 HTTP？", "Use HTTP?"};
inline constexpr Text NoEncryption{"文件将以明文传输", "Files will not be encrypted"};
inline constexpr Text TrustedNetwork{"只在可信网络中使用", "Use only on trusted networks"};
inline constexpr Text RestoreHttps{"重连或重启后恢复 HTTPS", "Reconnect to restore HTTPS"};
inline constexpr Text SwitchMode{"切换", "Switch"};

// Wi-Fi 与密码输入
inline constexpr Text ChooseWifi{"选择 Wi-Fi", "Select Wi-Fi"};
inline constexpr Text Scanning{"正在扫描 2.4 GHz 网络...", "Scanning 2.4 GHz networks..."};
inline constexpr Text EscBack{"Esc 返回", "Esc  Back"};
inline constexpr Text Rescan{"[重新扫描]  Del", "[Scan again]  Del"};
inline constexpr Text Forget{"[忘记已保存的网络]", "[Forget saved network]"};
inline constexpr Text JoinWifi{"连接 Wi-Fi", "Join Wi-Fi"};
inline constexpr Text Password{"密码", "Password"};
inline constexpr Text Show{"显示", "Show"};
inline constexpr Text Hide{"隐藏", "Hide"};
inline constexpr Text Erase{"删除", "Erase"};
inline constexpr Text Connecting{"正在连接 Wi-Fi", "Joining Wi-Fi"};
inline constexpr Text WaitWifi{"最多等待 15 秒", "Wait up to 15 seconds"};
inline constexpr Text CheckWifi{"请检查密码和信号", "Check password and signal"};
inline constexpr Text WifiBand{"仅支持 2.4 GHz Wi-Fi", "2.4 GHz Wi-Fi only"};
inline constexpr Text SwitchFailed{"未能切换网络", "Wi-Fi switch failed"};
inline constexpr Text TryLater{"请稍后再试", "Try again later"};
inline constexpr Text RememberWifi{"记住此网络？", "Save Wi-Fi?"};
inline constexpr Text OpenWifi{"开放网络，无需密码", "Open network. No password"};
inline constexpr Text PlainPassword{"密码将明文保存在本机", "Password stored in plain text"};
inline constexpr Text AutoConnect{"下次开机时自动连接", "Auto-connect on next boot"};
inline constexpr Text ReplaceWifi{"将替换之前保存的网络", "Replaces the saved network"};
inline constexpr Text Once{"仅本次", "Once"};
inline constexpr Text WifiNotSaved{"未能保存网络", "Wi-Fi not saved"};
inline constexpr Text StillConnected{"仍可继续使用", "Still connected"};

// 选择接收端与手动连接
inline constexpr Text SendTo{"发送给", "Send to"};
inline constexpr Text EnterIp{"[手动输入 IP]", "[Enter IP manually]"};
inline constexpr Text ManualIp{"手动输入 IP", "Manual IP"};
inline constexpr Text Port{"端口 ", "Port "};
inline constexpr Text PeerAddress{"对方的 IPv4 地址", "Recipient's IPv4 address"};
inline constexpr Text InvalidAddress{"地址无效", "Invalid address"};
inline constexpr Text EnterAddress{"请输入对方的 IPv4 地址", "Enter the device's IP address"};
inline constexpr Text Contacting{"正在连接设备", "Connecting to device"};
inline constexpr Text CheckAddress{"请检查对方的 IP 地址", "Check the IP address"};
inline constexpr Text CheckApp{"确认 LocalSend 正在运行", "Make sure LocalSend is open"};
inline constexpr Text UnknownDevice{"无法确认设备", "Unverified device"};
inline constexpr Text VerifyPeer{"请核对加密模式和设备信息", "Check encryption and device"};

// TF 卡与文件选择
inline constexpr Text CardFailure{"未能打开 TF 卡", "SD card unavailable"};
inline constexpr Text CheckCard{"请关机检查卡和可写空间", "Power off and check the card"};
inline constexpr Text WritableInbox{"需要可用的 /LocalSend 目录", "/LocalSend must be writable"};
inline constexpr Text Reinsert{"重新插卡后再开机", "Reinsert the card and restart"};
inline constexpr Text NextPage{"[下一页]", "[Next page]"};
inline constexpr Text PreviousPage{"[上一页]", "[Previous page]"};
inline constexpr Text EmptyFolder{"空目录", "Empty folder"};
inline constexpr Text Pick{"勾选", "Mark"};
inline constexpr Text ClearMarks{"清空", "Clear"};
inline constexpr Text Marked{"已选 ", "Picked "};
inline constexpr Text NoFiles{"未找到可发送的文件", "No files to send"};
inline constexpr Text TempError{"无法读写清单，请检查 TF 卡", "Check SD card and free space"};
inline constexpr Text PathLimit{"路径过长或目录超过 8 层", "Path too long or >8 folders"};
inline constexpr Text FileList{"清单", "List"};
inline constexpr Text BatchSize{" 个文件", " files"};
inline constexpr Text Total{"总计", "Total"};
inline constexpr Text ScanningFiles{"正在统计文件", "Counting files"};
inline constexpr Text NoOverwrite{"重名文件自动改名", "Rename duplicates"};
inline constexpr Text ReadingFolder{"无法读取目录", "Cannot read folder"};

// 接收、发送与传输结果
inline constexpr Text Receiving{"正在接收", "Receiving"};
inline constexpr Text PinRequired{"对方需要 PIN，暂不支持", "PIN required. Not supported"};
inline constexpr Text PeerRejected{"对方拒绝接收", "Recipient declined"};
inline constexpr Text PeerBusy{"对方正在传输", "Recipient is busy"};
inline constexpr Text BadHash{"校验失败", "Checksum mismatch"};
inline constexpr Text HttpError{"传输失败  HTTP ", "Transfer failed. HTTP "};
inline constexpr Text Expired{"已超时，等待新文件", "Upload timed out"};
inline constexpr Text InvalidBatch{"清单无效或超出大小限制", "Invalid or oversized list"};
inline constexpr Text Duplicate{"目录冲突或重名过多", "Path conflict or too many copies"};
inline constexpr Text BatchReceive{"接收文件？", "Receive files?"};
inline constexpr Text BatchSend{"发送文件？", "Send files?"};
inline constexpr Text Remains{"，未完成 ", ", incomplete "};
inline constexpr Text Completed{"已完成 ", "Done "};
inline constexpr Text ReceivePrompt{"是否接收文件？", "Receive file?"};
inline constexpr Text Accept{"接收", "Accept"};
inline constexpr Text Reject{"拒绝", "Reject"};
inline constexpr Text Rejected{"已拒绝", "Declined"};
inline constexpr Text Waiting{"已接受，等待上传", "Accepted. Waiting for file"};
inline constexpr Text LostRequest{"请求已断开", "Request disconnected"};
inline constexpr Text PeerCancelled{"对方已取消", "Sender cancelled"};
inline constexpr Text Saved{"已保存 ", "Saved "};
inline constexpr Text SaveFailed{"接收失败，请检查 TF 卡", "Receive failed. Check SD card"};
inline constexpr Text ReadFailed{"无法读取或文件过大", "File unreadable or too large"};
inline constexpr Text BadName{"文件名不支持", "Unsupported file name"};
inline constexpr Text SendPrompt{"确认发送？", "Send file?"};
inline constexpr Text SendCancelled{"已取消发送", "Send cancelled"};
inline constexpr Text WaitPeer{"等待对方确认", "Waiting for reply"};
inline constexpr Text WaitTime{"最长等待 60 秒", "Wait up to 60 seconds"};
inline constexpr Text RetryDiscovery{"连接失败，请重新发现", "Cannot connect. Scan again"};
inline constexpr Text WrongPeer{"TLS 或设备指纹不匹配", "TLS or fingerprint mismatch"};
inline constexpr Text RequestFailed{"请求失败或超时", "Request failed or timed out"};
inline constexpr Text NoPermission{"未获得上传许可", "Upload not authorized"};
inline constexpr Text UploadConnect{"上传连接失败", "Upload connection failed"};
inline constexpr Text UploadTls{"上传时 TLS 校验失败", "Upload TLS check failed"};
inline constexpr Text UploadFailed{"上传请求失败", "Upload request failed"};
inline constexpr Text Sending{"正在发送", "Sending"};
inline constexpr Text Interrupted{"发送中断", "Transfer interrupted"};
inline constexpr Text Unconfirmed{"未收到传输确认", "Transfer not confirmed"};
inline constexpr Text Sent{"已发送 ", "Sent "};
}  // namespace txt
