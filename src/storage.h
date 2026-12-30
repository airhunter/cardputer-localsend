#pragma once
#include "protocol.h"

namespace ls {
// 卡内路径供 SD 使用，标准文件接口使用带挂载点的路径。
inline constexpr char mountPoint[] = "/sd";
inline constexpr char inbox[] = "/LocalSend/";

/// 展开同一目录下的文件和文件夹。所有检查通过后才交给发送端。
string collectFiles(const string& base, PathList& names, Batch& batch, bool (*cancel)() = nullptr);
/// 在收件目录内创建父目录，为重名文件选择未使用的名字。仅在收到授权上传时调用。
string destination(const string& relative);
}  // namespace ls
