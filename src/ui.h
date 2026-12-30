#pragma once
#include "i18n.h"
#include "manifest.h"
#include <string>
#include <vector>

namespace ui {
using std::string;
using std::vector;
constexpr char escape = 27;

/// 初始化 Cardputer、横屏方向和中英文字体。
void begin();

/// 尚未设置语言时显示双语选项，数字键直接确认。
txt::Language languagePrompt();

/// 读取一次按键变化。无新按键返回 0，方向键映射到菜单使用的分号和句点。
char key();

/// 进入密码页时绘制一次标题、输入框和底部操作栏。
void passwordPrompt(const string& ssid);

/// 每次按键后只更新输入内容、光标和快捷键提示。show 控制是否显示原文。
void passwordInput(const string& pass, bool show);

/// 手动输入对端的 IPv4 地址。返回空串表示取消。
string enterAddress(uint16_t port);

/// 主页显示本机信息与最近事件。等待上传期间，操作栏只允许取消本次接收。
void home(const string& alias, const string& ip, size_t nearby,
          const string& event, bool secure, bool pending, const char* build);

/// 显示候选名称和本机标识，返回 r 重新抽取、换行保存或 Esc 取消。
char namePrompt(const string& current, const string& candidate, const string& id, bool secure);

/// 用户取消首次联网时，保留一个可以再次选择网络的离线主页。
void offline(const string& firmware);

/// 等待或故障页没有按键操作，底栏只显示说明。warning 使用橙色标题栏。
void screen(const string& title, const vector<string>& lines, const string& footer,
            bool warning = false);

/// Esc 取消并返回 -1。默认 Del 也返回，网络菜单可将 Del 绑定到重扫项。
int choose(const string& title, const vector<string>& items, int initial = 0,
           const string& context = {}, int rescanIndex = -1);

/// 文件菜单用空格切换选中。返回 -2 时调用方更新勾选状态并保持光标位置。
int fileMenu(const string& title, const vector<string>& items, int& cursor,
             int entries, size_t selected);

/// 文件清单可通过 Tab 查阅。翻页不重置 45 秒倒计时。
bool confirm(const string& title, const vector<string>& lines, const char* yes,
             const char* no, bool warning = false, const ls::Manifest* files = nullptr);

/// 显示短提示，按键或等待 4 秒后返回。
void notice(const string& title, const vector<string>& lines, bool error = false);

/// 总大小可能超过 4 GiB。
string sizeLabel(uint64_t n);

/// completed 和 previous 只计入已确认的文件和字节数。
struct Progress {
    size_t completed, count;
    uint64_t previous, total;
};
/// 每批只绘制一次框架。文件交接时只重置当前文件的内容。
void beginProgress(const string& title, const Progress& batch, const string& status = {});
void progress(const string& name, uint32_t done, uint32_t total, const Progress& batch);
/// 接收落盘或对方确认上传后，更新已完成的文件数。
void fileCompleted(const Progress& batch);
}  // namespace ui
