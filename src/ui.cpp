// 屏幕排版按像素计算，字符串切片按 UTF-8 字节计算。省略和分页都只影响显示。

#include "ui.h"
#include "charging.h"
#include <M5Cardputer.h>
#include <algorithm>
#include <initializer_list>

namespace ui {
namespace {
constexpr uint16_t bg = 0x0863, accent = 0x4F55, muted = 0xB638, light = 0xFFFF, warn = 0xFD68;
constexpr int pad = 6, rows = 5;
constexpr uint16_t bar = 0x1126, keyFill = 0xCF1C;
constexpr int barHeight = 24, keyHeight = 18;
constexpr int fieldY = 62, fieldHeight = 34, fieldInset = 8;

int lineWidth() { return M5Cardputer.Display.width() - 2*pad; }

// textLength 返回宽度严格小于上限的 UTF-8 字节数。上限加 1，让刚好放得下的字符也能显示。
size_t prefixLength(const char* s, int pixels) {
    return M5Cardputer.Display.textLength(s, pixels + 1);
}

// 从末尾向前找出能完整显示的最长后缀，返回它在原字符串中的起始字节位置。
size_t suffixStart(const string& s, int pixels) {
    size_t start = s.size();
    while (start) {
        size_t prev = start;
        // UTF-8 的续字节以二进制 10 开头，跳过它们才能落在字符开头。
        do { --prev; } while (prev && (s[prev] & 0xc0) == 0x80);
        if (M5Cardputer.Display.textWidth(s.c_str()+prev) > pixels) break;
        start = prev;
    }
    return start;
}

// 单行放不下时先为省略号和文件名末尾预留空间，尽量保留扩展名，再用剩余宽度显示开头。
string fit(const string& text, int pixels) {
    auto& lcd = M5Cardputer.Display;
    if (lcd.textWidth(text.c_str()) <= pixels) return text;
    int available = pixels - lcd.textWidth("...");
    size_t end = suffixStart(text, available/2);
    int left = available - lcd.textWidth(text.c_str()+end);
    return text.substr(0, prefixLength(text.c_str(), left)) + "..." + text.substr(end);
}

// 只有被省略的内容才需要加入全文页。按当前字体宽度逐行切分，保留全部字符。
void appendDetails(vector<string>& details, const string& text, int visibleWidth = lineWidth()) {
    if (M5Cardputer.Display.textWidth(text.c_str()) <= visibleWidth) return;
    for (size_t start = 0; start < text.size();) {
        size_t count = prefixLength(text.c_str()+start, lineWidth());
        if (!count) break;
        details.push_back(text.substr(start, count));
        start += count;
    }
}

void label(int x, int y, const string& text, uint16_t color, uint16_t back = bg) {
    auto& lcd = M5Cardputer.Display;
    lcd.setTextColor(color, back);
    lcd.drawString(fit(text, lcd.width()-x-pad).c_str(), x, y);
}

int textWidth(const string& text) {
    return M5Cardputer.Display.textWidth(text.c_str());
}

void rightLabel(int y, const string& text, uint16_t color, uint16_t back = bg) {
    label(pad+lineWidth()-textWidth(text), y, text, color, back);
}

constexpr int headerHeight = 22, rowHeight = 17, headerGap = 10;
int barTop() { return M5Cardputer.Display.height()-barHeight; }
int keyY() { return barTop()+(barHeight-keyHeight)/2; }

// 为最宽的 100% 和电池图标留固定位置。电量位数变化时，其余标题内容保持原位。
constexpr int batteryIconWidth = 20, batteryGap = 4;
int batteryWidth() { return textWidth("100%") + batteryGap + batteryIconWidth; }
int headerWidth() { return lineWidth() - batteryWidth() - headerGap; }
int headerRight() { return pad + headerWidth(); }
int batteryLevel = -1;
ChargeHint chargeHint;
bool showBolt = false;
uint32_t sampledAt = 0;
uint16_t headerTint = accent;

// 电量沿用 M5Unified 的估算，充电提示用毫伏数判断变化。分别取三次中位数以减少抖动。
bool sampleBattery(uint32_t now) {
    auto& power = M5Cardputer.Power;
    int values[] = {power.getBatteryLevel(), power.getBatteryLevel(), power.getBatteryLevel()};
    int volts[] = {power.getBatteryVoltage(), power.getBatteryVoltage(), power.getBatteryVoltage()};
    std::sort(values, values + 3);
    std::sort(volts, volts + 3);
    int level = values[1];
    // ADC 读取失败时库也可能返回 0%，此时用电压确认是否有有效读数。
    if (level < 0 || level > 100 || (level == 0 && volts[1] <= 0)) level = -1;
    const bool bolt = chargeHint.update(level >= 0 && level < 100 ? volts[1] : 0, now);
    sampledAt = now;
    if (level == batteryLevel && bolt == showBolt) return false;
    batteryLevel = level;
    showBolt = bolt;
    return true;
}

void drawBattery() {
    auto& lcd = M5Cardputer.Display;
    const int x = lcd.width() - pad - batteryIconWidth;
    const int y = (headerHeight - 12) / 2;
    const uint16_t ink = batteryLevel >= 0 && batteryLevel <= 20 ? 0x8000 : bg;
    const string value = batteryLevel < 0 ? "--%" : std::to_string(batteryLevel) + "%";
    label(x - batteryGap - textWidth(value), 3, value, ink, headerTint);
    lcd.drawRoundRect(x, y, 18, 12, 2, ink);
    lcd.fillRect(x+18, y+3, 2, 6, ink);
    if (showBolt) {
        // 在电池内部画高对比度闪电，不移动百分比，也不挤占标题和倒计时的空间。
        lcd.fillRect(x+1, y+1, 16, 10, ink);
        lcd.fillTriangle(x+10, y+1, x+5, y+6, x+9, y+6, 0xFFE0);
        lcd.fillTriangle(x+8, y+5, x+12, y+5, x+7, y+10, 0xFFE0);
    } else if (batteryLevel > 0) {
        const int fill = std::max(1, (14*batteryLevel + 50) / 100);
        lcd.fillRect(x+2, y+2, fill, 8, ink);
    }
}

// 主循环和菜单等待期间会反复读键，传输时则从进度回调进入。只局部更新电量区域。
void refreshBattery() {
    const uint32_t now = millis();
    if (now - sampledAt < 5000 || !sampleBattery(now)) return;
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    lcd.fillRect(lcd.width()-pad-batteryWidth(), 0, batteryWidth(), headerHeight, headerTint);
    drawBattery();
    lcd.endWrite();
}

// 标题栏右侧留给当前网络、协议、位置或倒计时。所有页面共用同一块底栏。
void frame(const string& title, const string& context = {}, uint16_t tint = accent) {
    auto& lcd = M5Cardputer.Display;
    headerTint = tint;
    lcd.fillRect(0, 0, lcd.width(), headerHeight, tint);
    lcd.fillRect(0, headerHeight, lcd.width(), barTop()-headerHeight, bg);
    lcd.fillRect(0, barTop(), lcd.width(), barHeight, bar);
    int room = headerWidth() - (context.empty() ? 0 : textWidth(context)+headerGap);
    label(pad, 3, fit(title, room), bg, tint);
    if (!context.empty()) label(headerRight()-textWidth(context), 3, context, bg, tint);
    drawBattery();
}

// 键帽和文字作为一组排版，主操作沿用标题栏的强调色。
struct Shortcut {
    const char* key;
    const char* action;
    uint16_t cap = keyFill;
    static constexpr int inset = 5, gap = 5;

    int capWidth() const { return M5Cardputer.Display.textWidth(key) + 2*inset; }
    int width() const { return capWidth()+gap+M5Cardputer.Display.textWidth(action); }

    void draw(int x, int y, uint16_t back = bar, uint16_t color = light) const {
        int w = capWidth();
        M5Cardputer.Display.fillRoundRect(x, y, w, keyHeight, 3, cap);
        label(x+inset, y+1, key, bg, cap);
        label(x+w+gap, y+1, action, color, back);
    }

    void drawRight(int y, uint16_t back = bar, uint16_t color = light) const {
        draw(pad+lineWidth()-width(), y, back, color);
    }
};

// 各组按实际字宽分配间距。只有一组时靠左，两组时分居两端。
void actions(std::initializer_list<Shortcut> keys) {
    int free = lineWidth();
    for (const auto& item : keys) free -= item.width();
    int x = pad, gaps = int(keys.size())-1;
    for (const auto& item : keys) {
        item.draw(x, keyY());
        if (gaps > 0) {
            int gap = free/gaps;
            x += item.width()+gap;
            free -= gap;
            --gaps;
        }
    }
}

// 英文的 Back 和 Erase 宽度不同，删除最后一个字符时要擦除较宽的旧提示。
void editHint(bool empty) {
    const Shortcut back{"Del", txt::Back()}, erase{"Del", txt::Erase()};
    const int width = std::max(back.width(), erase.width());
    M5Cardputer.Display.fillRect(pad+lineWidth()-width, keyY(), width, keyHeight, bar);
    (empty ? back : erase).drawRight(keyY());
}

void hint(const string& text) {
    label(pad, keyY()+1, text, muted, bar);
}

// 22 像素标题栏和 24 像素操作栏之间正好容纳五行。短提示按实际行数垂直居中。
int rowTop(int row, int count = rows) {
    return headerHeight+(barTop()-headerHeight-count*rowHeight)/2+row*rowHeight;
}

void message(const vector<string>& lines) {
    int count = std::min(rows, int(lines.size()));
    for (int i = 0; i < count; ++i)
        label(pad, rowTop(i, count)+1, lines[i], i == 0 ? light : muted);
}

int pageCount(const vector<string>& lines) {
    return (int(lines.size())+rows-1)/rows;
}

string position(int current, int total) {
    return std::to_string(current)+"/"+std::to_string(total);
}

// 全文页从 1 开始，每页最多显示五行，末页仍从第一行写起。
void detailLines(const vector<string>& lines, int page) {
    int first = (page-1)*rows;
    for (int i = 0; i < rows && first+i < int(lines.size()); ++i)
        label(pad, rowTop(i)+1, lines[first+i], light);
}

char waitKey() {
    char k;
    do { delay(10); k = key(); } while (!k);
    return k;
}
}  // namespace

void begin() {
    M5Cardputer.begin();
    auto& lcd = M5Cardputer.Display;
    // M5GFX 已处理面板的安装方向，Cardputer ADV 设为 0 时正好是 240 × 135 横屏。
    lcd.setRotation(0);
    Serial.printf("Display: %d x %d, rotation %d\n", int(lcd.width()), int(lcd.height()), lcd.getRotation());
    lcd.setTextWrap(false);
    lcd.setFont(&fonts::efontCN_14);
    lcd.fillScreen(bg);
    sampleBattery(millis());
}

char key() {
    M5Cardputer.update();
    refreshBattery();
    auto& kb = M5Cardputer.Keyboard;
    // 只处理按下时的状态变化，避免按住一次就连续输入同一个字符。
    if (!kb.isChange() || !kb.isPressed()) return 0;
    const auto& keys = kb.keysState();
    if (keys.enter) return '\n';
    if (keys.esc) return escape;
    if (keys.backspace || keys.del) return '\b';
    if (keys.up) return ';';
    if (keys.down) return '.';
    if (keys.tab) return '\t';
    return keys.word.empty() ? 0 : keys.word.back();
}

txt::Language languagePrompt() {
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    frame("选择语言 / Language");
    Shortcut{"1", "简体中文", accent}.draw(pad, 36, bg);
    Shortcut{"2", "English", accent}.draw(pad, 72, bg);
    hint("按 1 或 2  /  Press 1 or 2");
    lcd.endWrite();
    for (;;) {
        char k = waitKey();
        if (k == '1') return txt::Language::Chinese;
        if (k == '2') return txt::Language::English;
    }
}

void home(const string& alias, const string& ip, size_t nearby,
          const string& event, bool secure, bool pending, const char* build) {
    auto& lcd = M5Cardputer.Display;
    const uint16_t tint = secure ? accent : warn;
    lcd.startWrite();
    frame("LocalSend", secure ? "HTTPS" : txt::HttpPlain(), tint);
    // 与桌面端一致，# 后面是局域网 IPv4 地址的最后一段，方便对照同名设备。
    const string tag = "#" + ip.substr(ip.rfind('.') + 1);
    // 两行按键共用起始位置，语言变化时按较宽的提示为设备名预留空间。
    const Shortcut rename{"N", txt::Rename()}, language{"L", txt::OtherLanguage()};
    const int keyColumn = pad + lineWidth() - std::max(rename.width(), language.width());
    const int available = (pending ? lineWidth() : keyColumn - pad - 8) - textWidth(tag) - 8;
    const string name = fit(alias, available);
    label(pad, 26, name, light);
    label(pad + textWidth(name) + 8, 26, tag, muted);
    if (!pending) rename.draw(keyColumn, 24, bg);
    label(pad, 45, "IP", muted);
    label(29, 45, ip, light);
    // 按键旁显示目标语言，选错语言后也能找到切换入口。
    if (!pending) language.draw(keyColumn, 44, bg);
    label(pad, 64, txt::Card(), muted);
    label(29, 64, "/LocalSend", light);
    rightLabel(64, txt::Nearby() + std::to_string(nearby) + txt::DeviceCountSuffix(), muted);
    lcd.drawFastHLine(pad, 84, lineWidth(), 0x3269);
    label(pad, 89, event.empty() ? txt::Idle() : event, tint);
    // 待机时显示 Build 号。传输结果和错误提示可以使用整行。
    if (!pending && event.empty()) {
        const Shortcut version{"V", build};
        if (textWidth(txt::Idle()) + headerGap + version.width() <= lineWidth())
            version.drawRight(88, bg, muted);
        else Shortcut{"V", ""}.drawRight(88, bg, muted);
    }

    // 与 main.cpp 的按键分支保持一致，等待上传时不能发起另一笔传输。
    if (pending) actions({{"X", txt::CancelReceive(), tint}});
    else actions({{"S", txt::Send(), tint}, {"R", txt::Refresh()}, {"W", txt::Network()}, {"H", txt::Encryption()}});
    lcd.endWrite();
}

char namePrompt(const string& current, const string& candidate, const string& id, bool secure) {
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    frame(txt::DeviceName(), secure ? "HTTPS" : txt::HttpPlain(), secure ? accent : warn);
    label(pad, 26, txt::CurrentName(), muted);
    label(45, 26, current, light);
    label(pad, 46, txt::CandidateName(), muted);
    label(45, 46, candidate, accent);
    lcd.drawFastHLine(pad, 66, lineWidth(), 0x3269);
    // 对照发送确认页的 12 位前缀。程序校验证书时仍使用完整指纹。
    label(pad, 70, secure ? txt::Fingerprint() : txt::TemporaryId(), muted);
    label(96, 70, id.substr(0, 12), light);
    label(pad, 89, secure ? txt::SameFingerprint() : txt::NewId(), muted);
    actions({{"R", txt::Another()}, {"Enter", txt::Save(), accent}, {"Esc", txt::Cancel()}});
    lcd.endWrite();
    for (;;) {
        char k = waitKey();
        if (k == 'r' || k == 'R') return 'r';
        if (k == '\n') return k;
        if (k == escape || k == '\x60' || k == '\b') return escape;
    }
}

void offline(const string& firmware) {
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    frame("LocalSend", txt::Offline());
    message({txt::Disconnected(), txt::ConnectHint(), firmware});
    actions({{"W", txt::PickNetwork(), accent}, {"L", txt::OtherLanguage()}});
    lcd.endWrite();
}

void screen(const string& title, const vector<string>& lines, const string& footer, bool warning) {
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    frame(title, {}, warning ? warn : accent);
    message(lines);
    hint(footer);
    lcd.endWrite();
}

void passwordPrompt(const string& ssid) {
    auto& lcd = M5Cardputer.Display;
    // 优先留足标题和间隔，长网络名只在显示时省略中间部分。
    const char* title = txt::JoinWifi();
    lcd.startWrite();
    frame(title, fit(ssid, headerWidth()-textWidth(title)-headerGap));
    label(pad, 38, txt::Password(), light);
    lcd.drawRoundRect(pad, fieldY, lineWidth(), fieldHeight, 5, accent);
    actions({{"Enter", txt::Connect(), accent}});
    lcd.endWrite();
}

void passwordInput(const string& pass, bool show) {
    auto& lcd = M5Cardputer.Display;
    constexpr int caret = 2;
    const int x = pad+fieldInset, y = fieldY+(fieldHeight-14)/2;
    const int width = lineWidth()-2*fieldInset;
    // 为光标预留空间。长密码向左滚动，保留最后输入的字符，原密码不变。
    string field = show ? pass : string(pass.size(), '*');
    if (lcd.textWidth(field.c_str())+caret > width) {
        int pixels = width-caret-lcd.textWidth("...");
        field = "..." + field.substr(suffixStart(field, pixels));
    }
    lcd.startWrite();
    Shortcut{"Tab", show ? txt::Hide() : txt::Show()}.drawRight(37, bg);
    editHint(pass.empty());
    lcd.fillRect(x, y-1, width, 16, bg);
    label(x, y-1, field, light);
    lcd.fillRect(x+lcd.textWidth(field.c_str()), y, caret, 14, accent);
    lcd.endWrite();
}

string enterAddress(uint16_t port) {
    auto& lcd = M5Cardputer.Display;
    string address;
    lcd.startWrite();
    frame(txt::ManualIp(), txt::Port() + std::to_string(port));
    label(pad, 38, txt::PeerAddress(), light);
    lcd.drawRoundRect(pad, fieldY, lineWidth(), fieldHeight, 5, accent);
    actions({{"Enter", txt::Connect(), accent}});
    lcd.endWrite();
    while (true) {
        int x = pad+fieldInset, y = fieldY+(fieldHeight-14)/2;
        lcd.startWrite();
        editHint(address.empty());
        lcd.fillRect(x, y-1, lineWidth()-2*fieldInset, 16, bg);
        label(x, y-1, address, light);
        lcd.fillRect(x+textWidth(address), y, 2, 14, accent);
        lcd.endWrite();
        char k = waitKey();
        if (k == escape || k == '\x60') return {};
        if (k == '\n' && !address.empty()) return address;
        if (k == '\b') {
            if (address.empty()) return {};
            address.pop_back();
        }
        if ((k == '.' || (k >= '0' && k <= '9')) && address.size() < 15) address += k;
    }
}

static int menu(const string& title, const vector<string>& items, int initial,
                const string& context, int rescanIndex, int* mark = nullptr, int entries = 0,
                size_t selected = 0) {
    if (items.empty()) return -1;
    auto& lcd = M5Cardputer.Display;
    int count = int(items.size()), pos = std::clamp(initial, 0, count-1);
    // 按最宽的序号预留位置。页数较多时优先保留标题和序号，避免短标题也触发全文提示。
    string prefix = context;
    if (count > rows && !prefix.empty()) {
        prefix += " ";
        if (textWidth(title)+headerGap+textWidth(prefix+position(count,count)) > headerWidth())
            prefix.clear();
    }
    while (true) {
        const int top = pos/rows*rows;
        string info = count > rows ? prefix + position(pos+1, count) : prefix;

        if (mark && selected) info = txt::Marked() + std::to_string(selected);

        // 选中项或路径过长时，把全文入口放在标题栏，保留底栏的三个导航键。
        const Shortcut full{"Tab", txt::More()};
        vector<string> details;
        appendDetails(details, items[pos]);
        int withHint = headerWidth()-full.width()-headerGap;
        int withInfo = headerWidth() - (info.empty() ? 0 : textWidth(info)+headerGap);
        appendDetails(details, title, details.empty() ? withInfo : withHint);

        lcd.startWrite();
        if (details.empty()) frame(title, info);
        else {
            frame(fit(title, withHint));
            full.draw(headerRight()-full.width(), 2, accent, bg);
        }
        for (int i = top; i < std::min(count, top+rows); ++i) {
            int y = rowTop(i-top);
            if (i == pos) lcd.drawRoundRect(2, y, lcd.width()-4, rowHeight, 4, accent);
            label(pad, y+1, items[i], i == pos ? accent : light);
        }
        if (mark && pos < entries) {
            actions({{"Spc", txt::Pick()}, {"Enter", selected ? txt::Send() : txt::Ok(), accent},
                     {"Del", selected ? txt::ClearMarks() : txt::Back()}});
        } else {
            actions({{"↑↓", txt::Select()}, {"Enter", txt::Ok(), accent}, {rescanIndex >= 0 ? "Esc" : "Del", txt::Back()}});
        }
        lcd.endWrite();

        char k = waitKey();
        if (k == '\t') {
            const int pages = pageCount(details);
            for (int page = 1; page <= pages; ++page) {
                lcd.startWrite();
                frame(txt::Details(), position(page, pages));
                detailLines(details, page);
                actions({{"Tab", page == pages ? txt::Back() : txt::Next(), accent}, {"Del", txt::BackToList()}});
                lcd.endWrite();
                if (waitKey() != '\t') break;
            }
            continue;
        }
        if (k == escape || k == '\x60') return -1;
        if (mark) {
            *mark = pos;
            if (k == ' ' && pos < entries) return -2;
        }
        if (k == '\b') return rescanIndex;
        if (k == '\n') return pos;
        if (k == ';') pos = (pos+count-1)%count;
        if (k == '.') pos = (pos+1)%count;
    }
}

int choose(const string& title, const vector<string>& items, int initial,
           const string& context, int rescanIndex) {
    return menu(title, items, initial, context, rescanIndex);
}

int fileMenu(const string& title, const vector<string>& items, int& cursor, int entries, size_t selected) {
    return menu(title, items, cursor, {}, -1, &cursor, entries, selected);
}

bool confirm(const string& title, const vector<string>& lines, const char* yes,
             const char* no, bool warning, const ls::Manifest* files) {
    auto& lcd = M5Cardputer.Display;
    const uint16_t tint = warning ? warn : accent;
    vector<string> details;
    for (const auto& line : lines) appendDetails(details, line);
    int page = 0, pages = pageCount(details);
    // 每按一次 Tab 才读取下一屏。长路径可跨页，不会把整份清单复制到详情列表中。
    size_t nextFile = 0, firstFile = 0, line = 0;
    vector<string> slice;
    auto readPage = [&]() {
        firstFile = nextFile;
        slice.clear();
        while (slice.size() < rows && nextFile < files->size()) {
            ls::Item item;
            if (!files->read(nextFile,item)) return false;
            vector<string> wrapped;
            appendDetails(wrapped,std::to_string(nextFile+1)+". "+item.name,0);
            while (line < wrapped.size() && slice.size() < rows)
                slice.push_back(std::move(wrapped[line++]));
            if (line >= wrapped.size()) { ++nextFile; line=0; }
        }
        return true;
    };
    constexpr int timeoutSeconds = 45;
    const auto start = millis();
    int lastSeconds = -1;

    // 第 0 页是确认摘要。翻页时保留同一组选择键、同一个超时时间。
    while (true) {
        const auto elapsed = millis()-start;
        if (elapsed >= timeoutSeconds*1000) return false;
        int seconds = timeoutSeconds-int(elapsed/1000);
        if (seconds != lastSeconds) {
            string timer = std::to_string(seconds) + txt::Seconds();
            lcd.startWrite();
            if (lastSeconds == -1) {
                if (page > pages) {
                    // 长路径可能只显示了一部分，此时 nextFile 仍指向该条目。
                    size_t lastFile = nextFile + (line ? 1 : 0);
                    string range = position(lastFile,files->size());
                    if (lastFile > firstFile+1) range = std::to_string(firstFile+1)+"-"+range;
                    string heading = string(txt::FileList())+" "+range;
                    if (textWidth(heading)+textWidth(timer)+headerGap > headerWidth()) heading = range;
                    frame(heading,timer,tint);
                    detailLines(slice,1);
                } else {
                    frame(page ? string(txt::Details()) + "  " + position(page, pages) : title, timer, tint);
                    if (page) detailLines(details, page);
                    else message(lines);
                }
                if (pages || files) {
                    bool more = page < pages || (files && nextFile < files->size());
                    const char* tab = !page ? (files ? txt::FileList() : txt::More())
                                            : more ? txt::Next() : txt::Back();
                    actions({{"Y", yes, tint}, {"Tab", tab}, {"N", no}});
                } else actions({{"Y", yes, tint}, {"N", no}});
            } else {
                // 每秒只更新倒计时，清除从两位数变成一位数时多出的字符。
                int width = textWidth(std::to_string(lastSeconds) + txt::Seconds());
                lcd.fillRect(headerRight()-width, 0, width, headerHeight, tint);
                label(headerRight()-textWidth(timer), 3, timer, bg, tint);
            }
            lcd.endWrite();
            lastSeconds = seconds;
        }
        char k = key();
        if (k == 'y' || k == 'Y') return true;
        if (k == 'n' || k == 'N' || k == escape || k == '\x60' || k == '\b') return false;
        if (k == '\t' && (pages || files)) {
            if (page < pages) ++page;
            else if (files && nextFile < files->size()) {
                if (!readPage()) return false;
                page = pages+1;
            } else { page = 0; nextFile = line = 0; }
            lastSeconds = -1;
        }
        delay(10);
    }
}

void notice(const string& title, const vector<string>& lines, bool error) {
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    frame(title, {}, error ? warn : accent);
    message(lines);
    actions({{txt::AnyKey(), txt::Back()}});
    rightLabel(keyY()+1, txt::AutoReturn(), muted, bar);
    lcd.endWrite();
    auto start = millis();
    while (millis()-start < 4000 && !key()) delay(10);
}

string sizeLabel(uint64_t n) {
    if (n < 1024) return std::to_string(n) + " B";
    char label[32];
    if (n >= 1073741824) snprintf(label, sizeof(label), "%.1f GiB", n/1073741824.0);
    else snprintf(label, sizeof(label), "%.1f %s", n < 1048576 ? n/1024.0 : n/1048576.0,
                  n < 1048576 ? "KiB" : "MiB");
    return label;
}

namespace {
// 两条进度条的外框在整批开始时绘制。切换文件只清空上方的填充，保留整批进度。
constexpr int fileY = 46, batchY = 78;

void meter(int y, const string& text, unsigned value, uint16_t color) {
    auto& lcd = M5Cardputer.Display;
    lcd.fillRect(pad, y, lineWidth(), 17, bg);
    label(pad, y, text, muted);
    rightLabel(y, std::to_string(value)+"%", light);
    int filled = (lineWidth()-6)*value/100;
    if (filled) lcd.fillRect(pad+3, y+21, filled, 3, color);
}

void overall(const Progress& batch, uint32_t done) {
    // 一整批都是空文件时，必须等文件保存成功或对方确认后才推进总进度。
    uint64_t bytes = batch.previous + done;
    unsigned percent = batch.total ? bytes*100/batch.total : batch.completed*100/batch.count;
    meter(batchY, txt::Total() + string("  ") + sizeLabel(bytes), percent, keyFill);
}

void completionCount(const Progress& batch) {
    const Shortcut cancel{"X", txt::Cancel()};
    const int start = pad + cancel.width() + headerGap;
    M5Cardputer.Display.fillRect(start, keyY(), pad+lineWidth()-start, keyHeight, bar);
    rightLabel(keyY()+1, txt::Completed() + position(batch.completed, batch.count), accent, bar);
}
}  // namespace

void beginProgress(const string& title, const Progress& batch, const string& status) {
    refreshBattery();
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    frame(title, batch.count > 1 ? sizeLabel(batch.total) : "1/1");
    actions({{"X", txt::Cancel()}});
    if (batch.count > 1) completionCount(batch);
    else rightLabel(keyY()+1, sizeLabel(batch.total), muted, bar);
    lcd.drawRoundRect(pad, fileY+18, lineWidth(), 9, 3, accent);
    lcd.drawRoundRect(pad, batchY+18, lineWidth(), 9, 3, keyFill);
    if (!status.empty()) {
        label(pad, 26, status, light);
        meter(fileY, "0 B", 0, accent);
    }
    overall(batch, 0);
    lcd.endWrite();
}

void progress(const string& name, uint32_t done, uint32_t total, const Progress& batch) {
    refreshBattery();
    auto& lcd = M5Cardputer.Display;
    static unsigned last = 0;
    const unsigned percent = total ? uint64_t(done)*100/total : 100;
    if (done && percent == last) return;
    last = percent;
    lcd.startWrite();
    if (!done) {
        lcd.fillRect(pad, 26, lineWidth(), rowHeight, bg);
        label(pad, 26, name, light);
        lcd.fillRect(pad+3, fileY+21, lineWidth()-6, 3, bg);
    }
    meter(fileY, sizeLabel(done) + " / " + sizeLabel(total), percent, accent);
    if (done) overall(batch, done);
    lcd.endWrite();
}

void fileCompleted(const Progress& batch) {
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    if (batch.count > 1) completionCount(batch);
    if (!batch.total) overall(batch, 0);
    lcd.endWrite();
}
}  // namespace ui
