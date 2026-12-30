// 语言设置、设备名称、配网和 TF 卡操作。Arduino 的启动入口 setup() 在 main.cpp 中。

#include "setup.h"
#include "ui.h"
#include "protocol.h"
#include "i18n.h"
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <algorithm>
#include <esp_random.h>
#include <iterator>

using std::string;
using std::vector;

namespace {
// 语言设置有独立的存储键。写入失败时仍可在本次运行中使用所选语言。
void saveLanguage(txt::Language value) {
    txt::language = value;
    Preferences prefs;
    if (!prefs.begin("ls-adv", false) || prefs.putUChar("language", static_cast<uint8_t>(value)) != 1) {
        ui::notice(txt::UnsavedLanguage(), {txt::SessionOnly()}, true);
    }
}

// 沿用 LocalSend 的“形容词 + 水果”命名方式。切换语言只影响下次生成的新名称。
string randomAlias(const string& current = {}, const string& previous = {}) {
    static constexpr const char* adjectives[] = {
        "开心", "勇敢", "温柔", "好奇", "安静", "灵巧", "快乐", "悠闲",
        "会飞", "慢热", "迷你", "害羞", "机灵", "优雅", "勤快", "淘气",
        "聪明", "热情", "神秘", "自在", "酷酷", "圆圆", "闪亮", "幸运",
        "友善", "活泼", "清醒", "随和", "可爱", "调皮", "淡定", "自由"
    };
    static constexpr const char* fruits[] = {
        "苹果", "西瓜", "草莓", "葡萄", "蓝莓", "芒果", "樱桃", "香蕉",
        "橘子", "菠萝", "柠檬", "蜜桃", "椰子", "荔枝", "柚子", "石榴",
        "山竹", "杨桃", "雪梨", "桂圆", "金桔", "青梅", "杨梅", "木瓜",
        "榴莲", "橙子", "莲雾", "桑葚", "火龙果", "猕猴桃", "百香果", "哈密瓜"
    };
    static constexpr const char* englishAdjectives[] = {
        "Happy", "Brave", "Gentle", "Curious", "Quiet", "Nimble", "Jolly", "Calm",
        "Flying", "Mellow", "Tiny", "Shy", "Clever", "Fancy", "Busy", "Cheeky",
        "Bright", "Sunny", "Hidden", "Cozy", "Cool", "Round", "Shiny", "Lucky",
        "Kind", "Lively", "Swift", "Chill", "Sweet", "Silly", "Bold", "Free"
    };
    static constexpr const char* englishFruits[] = {
        "Apple", "Melon", "Berry", "Grape", "Plum", "Mango", "Cherry", "Banana",
        "Orange", "Fig", "Lemon", "Peach", "Coconut", "Lychee", "Pomelo", "Guava",
        "Lime", "Papaya", "Pear", "Longan", "Kumquat", "Quince", "Apricot", "Medlar",
        "Durian", "Date", "Citrus", "Raisin", "Prune", "Kiwi", "Yuzu", "Olive"
    };
    static_assert(std::size(adjectives) == std::size(englishAdjectives));
    static_assert(std::size(fruits) == std::size(englishFruits));
    constexpr size_t count = std::size(adjectives) * std::size(fruits);
    size_t i = esp_random() % count;
    // 避开当前名称和上次候选，即使随机数重复也能换一个。
    for (;;) {
        const size_t a = i / std::size(fruits), f = i % std::size(fruits);
        string name = txt::english()
            ? string(englishAdjectives[a]) + " " + englishFruits[f]
            : string(adjectives[a]) + "的" + fruits[f];
        if (name != current && name != previous) return name;
        i = (i + 1) % count;
    }
}

bool join(const string& ssid, const string& password) {
    ui::screen(txt::Connecting(), {ssid}, txt::WaitWifi());
    WiFi.begin(ssid.c_str(), password.empty() ? nullptr : password.c_str());
    const auto started = millis();
    // 连上接入点后还要等到分配了 IP 地址，才能启动局域网服务。
    while (millis()-started < 15000) {
        if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress()) return true;
        delay(100);
    }
    WiFi.disconnect();
    ui::notice(txt::ConnectFailed(), {txt::CheckWifi(), txt::WifiBand()}, true);
    return false;
}

// 密码只接收可打印的 ASCII 字符。Tab 切换显示方式，内容为空时按删除键返回网络列表。
bool passwordFor(const string& ssid, string& pass) {
    bool show = false;
    ui::passwordPrompt(ssid);
    while (true) {
        ui::passwordInput(pass, show);
        char k;
        do { delay(10); k = ui::key(); } while (!k);
        if (k == '\n') return true;
        if (k == ui::escape) return false;
        if (k == '\t') show = !show;
        if (k == '\b') {
            if (pass.empty()) return false;
            pass.pop_back();
        }
        if (k >= ' ' && k < 127 && pass.size() < 63) pass += k;
    }
}
}  // namespace

void initLanguage() {
    Preferences prefs;
    if (prefs.begin("ls-adv", true)) {
        const uint8_t saved = prefs.getUChar("language", 0);
        prefs.end();
        if (saved == static_cast<uint8_t>(txt::Language::Chinese) ||
            saved == static_cast<uint8_t>(txt::Language::English)) {
            txt::language = static_cast<txt::Language>(saved);
            return;
        }
    }
    saveLanguage(ui::languagePrompt());
}

void switchLanguage() {
    saveLanguage(txt::english() ? txt::Language::Chinese : txt::Language::English);
}

string deviceAlias() {
    // 名称单独保存在 NVS，不影响已有证书、指纹和 Wi-Fi 凭据。
    Preferences prefs;
    bool storage = prefs.begin("ls-adv", false);
    string name = storage ? prefs.getString("alias").c_str() : "";
    if (!name.empty()) return name;
    name = randomAlias();
    if (!storage || prefs.putString("alias", name.c_str()) != name.size())
        ui::notice(txt::NotSaved(), {txt::UsableNow(), txt::NameMayChange()}, true);
    return name;
}

bool changeAlias(string& current, const string& id, bool secure) {
    string candidate;
    for (;;) {
        candidate = randomAlias(current, candidate);
        char k = ui::namePrompt(current, candidate, id, secure);
        if (k == 'r') continue;
        if (k != '\n') return false;
        // 预览期间不写 Flash。只有按 Enter 且保存成功后才更改对外通告的名称。
        Preferences prefs;
        if (!prefs.begin("ls-adv", false) || prefs.putString("alias", candidate.c_str()) != candidate.size()) {
            ui::notice(txt::NotSaved(), {txt::NameKept()}, true);
            return false;
        }
        current = candidate;
        return true;
    }
}

WifiResult connectWifi(bool trySaved) {
    // 从主页打开列表只扫描，等选好网络并提交密码后再切换。
    const bool online = WiFi.status() == WL_CONNECTED;
    if (!online) {
        WiFi.persistent(false);
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(false);
        WiFi.disconnect();
    }
    // NVS 是断电后仍保留的存储区。应用在 ls-adv 下用换行符分隔一组网络名和密码。
    Preferences prefs;
    bool storage = prefs.begin("ls-adv", false);
    string saved = storage ? prefs.getString("wifi").c_str() : "";
    auto split = saved.find('\n');
    if (split == string::npos) saved.clear();
    if (trySaved && !online && !saved.empty() && join(saved.substr(0, split), saved.substr(split+1)))
        return WifiResult::Connected;
    // 只在真正切换时暂存当前连接，便于新网络连接失败后返回「仅本次」使用的网络。
    string previousSsid, previousPassword;
    auto cancel = [&]() {
        if (WiFi.status() == WL_CONNECTED) return WifiResult::Unchanged;
        if (!previousSsid.empty() && join(previousSsid, previousPassword)) return WifiResult::Connected;
        return WifiResult::Offline;
    };
    for (;;) {
        ui::screen(txt::ChooseWifi(), {txt::Scanning()}, txt::EscBack());
        int count = WiFi.scanNetworks(true);
        // 扫描过程中也读取按键。等驱动完成这一轮再释放扫描结果，避免与下一轮冲突。
        bool cancelled = false;
        while (count == WIFI_SCAN_RUNNING) {
            char k = ui::key();
            if (k == ui::escape || k == '\x60') cancelled = true;
            delay(10);
            count = WiFi.scanComplete();
        }
        if (cancelled) {
            WiFi.scanDelete();
            return cancel();
        }
        // names 和 open 的下标一一对应。同名网络只列一次，跳过隐藏网络和含分隔符的名称。
        vector<string> names;
        vector<bool> open;
        for (int i = 0; i < count && names.size() < 32; ++i) {
            string name(WiFi.SSID(i).c_str());
            if (name.empty() || name.find_first_of("\r\n") != string::npos ||
                std::find(names.begin(), names.end(), name) != names.end()) continue;
            names.push_back(name);
            open.push_back(WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
        }
        WiFi.scanDelete();
        // 记下真实网络的数量，后面追加的菜单项没有对应的加密状态。
        const int networks = names.size();
        names.push_back(txt::Rescan());
        if (!saved.empty()) names.push_back(txt::Forget());
        int index = 0;
        while (true) {
            index = ui::choose(txt::ChooseWifi(), names, index, "2.4 GHz", networks);
            if (index < 0) return cancel();
            if (index == networks) break;
            if (index > networks) {
                if (prefs.remove("wifi")) {
                    saved.clear();
                    names.pop_back();
                }
                continue;
            }
            const string& ssid = names[index];
            string password;
            // 取消输密码时复用列表和光标位置，不再重新扫描。
            if (!open[index] && !passwordFor(ssid, password)) continue;
            if (WiFi.status() == WL_CONNECTED) {
                previousSsid = WiFi.SSID().c_str();
                previousPassword = WiFi.psk().c_str();
                if (!WiFi.disconnect(false, false, 1000)) {
                    ui::notice(txt::SwitchFailed(), {txt::TryLater()}, true);
                    return cancel();
                }
            }
            if (!join(ssid, password)) continue;
            // 验证连接成功并征得同意后才替换旧记录。选择仅本次使用会保留原来的凭据。
            if (storage && saved != ssid+"\n"+password && ui::confirm(txt::RememberWifi(),
                {ssid, open[index] ? txt::OpenWifi() : txt::PlainPassword(),
                 saved.empty() ? txt::AutoConnect() : txt::ReplaceWifi()}, txt::Save(), txt::Once())) {
                if (!prefs.putString("wifi", (ssid+"\n"+password).c_str()))
                    ui::notice(txt::WifiNotSaved(), {txt::StillConnected()}, true);
            }
            return WifiResult::Connected;
        }
    }
}

bool mountCard() {
    // Cardputer ADV 的 TF 卡使用 SPI，引脚依次为时钟、数据输入、数据输出和片选。
    SPI.begin(40, 39, 14, 12);
    if (!SD.begin(12, SPI, 25000000)) return false;
    if (!SD.exists("/LocalSend") && !SD.mkdir("/LocalSend")) return false;
    return SD.open("/LocalSend").isDirectory() && ls::initScratch();
}

bool selectFiles(string& base, ls::PathList& selected) {
    string dir = "/";
    auto failed = [&]() {
        ui::notice(txt::TempError(), {dir}, true);
        return false;
    };
    size_t skip = 0;
    constexpr size_t page = 24;
    while (true) {
        File folder = SD.open(dir.c_str());
        if (!folder || !folder.isDirectory()) {
            ui::notice(txt::ReadingFolder(), {dir}, true);
            return {};
        }
        vector<string> names;
        vector<bool> dirs;
        size_t seen = 0;
        for (;;) {
            File entry = folder.openNextFile();
            if (!entry) break;
            string name(entry.name());
            if (name.empty() || name.front() == '.' || name == "System Volume Information") continue;
            if (seen++ < skip) continue;
            if (names.size() == page) break;
            dirs.push_back(entry.isDirectory());
            names.push_back(std::move(name));
        }
        folder.close();
        base = dir == "/" ? dir : dir + "/";
        const int n = names.size();
        int cursor = 0;
        // 每次翻页仅在内存中保存当前页勾选项对应的槽号。
        vector<size_t> marks(n, string::npos);
        for (size_t i=0; i<selected.slots(); ++i) {
            string name;
            if (!selected.read(i,name)) return failed();
            auto it = std::find(names.begin(),names.end(),name);
            if (it != names.end()) marks[it-names.begin()] = i;
        }
        // 勾选只保存在本层目录，翻页不丢失。空格只重绘菜单，不重新遍历 TF 卡。
        while (true) {
            vector<string> items;
            for (int i = 0; i < n; ++i) {
                bool marked = marks[i] != string::npos;
                items.push_back(string(marked ? "[x] " : "[ ] ") + (dirs[i] ? "+ " : "") + names[i]);
            }
            if (seen > skip+page) items.push_back(txt::NextPage());
            if (skip) items.push_back(txt::PreviousPage());
            if (items.empty()) ui::notice(txt::EmptyFolder(), {dir});
            int index = ui::fileMenu(txt::Card() + string("  ") + dir, items, cursor, n, selected.size());
            if (index == -2) {
                if (marks[cursor] != string::npos) {
                    if (!selected.erase(marks[cursor])) return failed();
                    marks[cursor] = string::npos;
                } else {
                    if (!ls::validPath(names[cursor])) { ui::notice(txt::BadName(), {names[cursor]}, true); continue; }
                    marks[cursor] = selected.slots();
                    if (!selected.add(names[cursor])) return failed();
                }
                continue;
            }
            if (index < 0) {
                if (selected.size()) { selected.clear(); std::fill(marks.begin(), marks.end(), string::npos); continue; }
                if (dir == "/") return {};
                dir.resize(dir.rfind('/'));
                if (dir.empty()) dir = "/";
                skip = 0;
            } else if (index >= n) {
                if (index == n && seen > skip+page) skip += page;
                else skip -= page;
            } else if (selected.size()) return true;
            else if (!dirs[index]) return selected.add(names[index]) || failed();
            else {
                dir = base + names[index];
                skip = 0;
            }
            break;
        }
    }
}
