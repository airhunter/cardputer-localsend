#pragma once
#include <string>

/// 读取语言偏好，首次启动或升级后尚未设置时显示选择界面。
void initLanguage();

/// 在中文和英文之间切换并保存，不影响网络、设备名称和证书。
void switchLanguage();

/// 首次联网时按界面语言生成设备名，以后优先读取已保存的名称。
std::string deviceAlias();

/// 预览随机名称。仅用户确认且写入成功时更新 current 并返回 true。
bool changeAlias(std::string& current, const std::string& id, bool secure);

/// 挂载 TF 卡并检查接收目录 /LocalSend 是否可用。
bool mountCard();

/// 在 TF 卡上选择待发送的文件。返回卡内绝对路径，取消或打开目录失败时返回空串。
std::string selectFile();

/// 取消时区分原连接仍在和当前无网络，避免把正在使用的服务和附近设备清掉。
enum class WifiResult { Unchanged, Connected, Offline };

/// trySaved 为 true 时先尝试上次保存的网络，失败后打开选择界面。
WifiResult connectWifi(bool trySaved);
