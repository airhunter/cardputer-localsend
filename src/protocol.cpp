// LocalSend v2 的消息编解码。这里不访问硬件，固件和本机测试使用同一份实现。

#include "protocol.h"
#include <cJSON.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>

namespace ls {
namespace {
// 让智能指针持有整棵 JSON 树，函数中途返回时也能释放所有子节点。
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

Json object() { return Json(cJSON_CreateObject(), cJSON_Delete); }

// cJSON 会递归解析输入。先限制报文长度、嵌套深度和容器及分隔符的数量，控制栈和堆的占用。
Json parse(const string& text) {
    Json root(nullptr, cJSON_Delete);
    if (text.empty() || text.size() > maxJson || text.find('\0') != string::npos) return root;
    bool quoted = false;
    int depth = 0, nodes = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        char ch = text[i];
        // 跳过转义字符，避免把字符串中的引号误当作结束符。拒绝会截断 C 字符串的空字符。
        if (quoted && ch == '\\') {
            if (text.compare(i, 6, "\\u0000") == 0) return root;
            ++i;
        } else if (ch == '"') {
            quoted = !quoted;
        } else if (!quoted && (ch == '{' || ch == '[')) {
            if (++depth > 10 || ++nodes > 128) return root;
        } else if (!quoted && ch == ',') {
            if (++nodes > 128) return root;
        } else if (!quoted && (ch == '}' || ch == ']')) {
            if (--depth < 0) return root;
        }
    }
    // 预扫描只控制规模，完整语法仍交给 cJSON 检查。协议消息的最外层必须是对象。
    root.reset(cJSON_ParseWithOpts(text.c_str(), nullptr, true));
    if (!cJSON_IsObject(root.get())) root.reset();
    return root;
}

string print(const Json& value) {
    if (!value) return {};
    char* raw = cJSON_PrintUnformatted(value.get());
    if (!raw) return {};
    // 先把内容复制到 C++ 字符串，再用 cJSON 配套的释放函数归还原缓冲区。
    string out(raw);
    cJSON_free(raw);
    return out;
}

cJSON* field(const cJSON* obj, const char* name) {
    return cJSON_GetObjectItemCaseSensitive(obj, name);
}

string str(const cJSON* obj, const char* name) {
    const char* value = cJSON_GetStringValue(field(obj, name));
    return value ? value : "";
}

bool identifier(string_view value) {
    return !value.empty() && value.size() <= 128 &&
           std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

// 设备发现和文件申请共用同一组设备信息字段。
bool addInfo(cJSON* info, const Peer& peer) {
    return info && cJSON_AddStringToObject(info, "alias", peer.alias.c_str()) &&
           cJSON_AddStringToObject(info, "version", "2.2") &&
           cJSON_AddStringToObject(info, "deviceModel", "M5Stack Cardputer ADV") &&
           cJSON_AddStringToObject(info, "deviceType", "headless") &&
           cJSON_AddStringToObject(info, "fingerprint", peer.fingerprint.c_str()) &&
           cJSON_AddNumberToObject(info, "port", peer.port) &&
           cJSON_AddStringToObject(info, "protocol", peer.https ? "https" : "http") &&
           cJSON_AddBoolToObject(info, "download", false);
}

bool decodeInfo(const cJSON* info, Peer& peer) {
    const string protocol = str(info, "protocol");
    const double portNo = cJSON_GetNumberValue(field(info, "port"));
    // cJSON 用浮点数表示数值，先检查端口范围和整数性，再转换为 16 位整数。
    if ((protocol != "https" && protocol != "http") || !str(info, "version").starts_with("2.") ||
        !(portNo >= 1 && portNo <= 65535 && std::floor(portNo) == portNo)) return false;
    peer = {str(info, "alias"), str(info, "fingerprint"), uint16_t(portNo), protocol == "https"};
    // 同一证书的十六进制指纹可能大小写不同，统一后再去重。HTTP 标识区分大小写。
    if (peer.https) {
        for (char& c : peer.fingerprint) if (c >= 'a' && c <= 'f') c -= 'a'-'A';
    }
    return identifier(peer.alias) && (peer.https ? isHash(peer.fingerprint) : identifier(peer.fingerprint));
}

int hexChar(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// 把查询参数值按字节做百分号编码，避免令牌中的 &、+ 或 = 改变 URL 含义。
string encode(string_view value) {
    constexpr char hex[] = "0123456789ABCDEF";
    string result;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') result += c;
        else { result += '%'; result += hex[c >> 4]; result += hex[c & 15]; }
    }
    return result;
}

// 边解码边比较，不额外分配解码字符串。原始加号表示空格，实际的加号必须编码为 %2B。
bool matchesEncoded(string_view raw, string_view expected) {
    for (size_t i = 0; i < raw.size(); ++i) {
        char ch = raw[i];
        if (ch == '%') {
            if (i + 2 >= raw.size()) return false;
            int hi = hexChar(raw[i+1]), lo = hexChar(raw[i+2]);
            if (hi < 0 || lo < 0) return false;
            ch = char(hi * 16 + lo);
            i += 2;
        } else if (ch == '+') ch = ' ';
        if (expected.empty() || ch != expected.front()) return false;
        expected.remove_prefix(1);
    }
    return expected.empty();
}
}  // namespace

// 限制的是 UTF-8 字节数。禁止路径分隔符，避免远端文件名改变本机的保存目录。
bool validName(string_view name) {
    if (name.empty() || name.size() > 180 || name.front() == '.' || name.front() == ' ' ||
        name.back() == ' ' || name.back() == '.' || name.find_first_of("/\\:*?\"<>|") != string::npos)
        return false;
    return std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

bool isHash(string_view value) {
    return value.size() == 64 && std::all_of(value.begin(), value.end(), [](char c) { return hexChar(c) >= 0; });
}

string describe(const Peer& peer, bool announce) {
    auto root = object();
    if (!addInfo(root.get(), peer)) return {};
    cJSON_AddBoolToObject(root.get(), "announce", announce);
    cJSON_AddBoolToObject(root.get(), "announcement", announce);
    return print(root);
}

bool readPeer(const string& json, Peer& peer, bool& announce) {
    auto root = parse(json);
    // 兼容两种通告字段名。两者都缺省时，按需要回应的设备通告处理。
    auto* flag = field(root.get(), "announce");
    auto* legacy = field(root.get(), "announcement");
    announce = (!flag && !legacy) || cJSON_IsTrue(flag) || cJSON_IsTrue(legacy);
    return decodeInfo(root.get(), peer);
}

bool readInfo(const string& json, Peer& peer, uint16_t contactedPort, bool secure) {
    auto root = parse(json);
    if (!root) return false;
    // LocalSend 桌面版的 /info 可能省略这两项。广播、注册和文件申请仍按原规则严格检查。
    if (!field(root.get(), "port")) cJSON_AddNumberToObject(root.get(), "port", contactedPort);
    if (!field(root.get(), "protocol"))
        cJSON_AddStringToObject(root.get(), "protocol", secure ? "https" : "http");
    return decodeInfo(root.get(), peer) && peer.port == contactedPort && peer.https == secure;
}

string prepare(const Offer& file) {
    auto root = object();
    if (!root || !addInfo(cJSON_AddObjectToObject(root.get(), "info"), file.sender)) return {};
    // files 是以文件 ID 为键的对象，文件信息内部还会再带一份相同的 id。
    auto* files = cJSON_AddObjectToObject(root.get(), "files");
    auto* f = files ? cJSON_AddObjectToObject(files, file.id.c_str()) : nullptr;
    if (!f || !cJSON_AddStringToObject(f, "id", file.id.c_str()) ||
        !cJSON_AddStringToObject(f, "fileName", file.name.c_str()) ||
        !cJSON_AddNumberToObject(f, "size", file.size) ||
        !cJSON_AddStringToObject(f, "fileType", "application/octet-stream")) return {};
    if (!file.sha256.empty()) cJSON_AddStringToObject(f, "sha256", file.sha256.c_str());
    return print(root);
}

bool readOffer(const string& json, Offer& file) {
    auto root = parse(json);
    auto* files = field(root.get(), "files");
    if (!decodeInfo(field(root.get(), "info"), file.sender) || !cJSON_IsObject(files) ||
        cJSON_GetArraySize(files) != 1) return false;
    auto* f = files->child;
    file.id = str(f, "id");
    file.name = str(f, "fileName");
    file.sha256 = str(f, "sha256");
    const double size = cJSON_GetNumberValue(field(f, "size"));
    // 外层键和内部 id 必须指向同一文件。大小允许为零，拒绝负数、小数和超出上限的值。
    if (!identifier(file.id) || file.id != f->string || !validName(file.name) ||
        !(size >= 0 && size <= maxFile && std::floor(size) == size) ||
        (!file.sha256.empty() && !isHash(file.sha256))) return false;
    file.size = uint32_t(size);
    return true;
}

string acceptFile(const Ticket& ticket, const string& id) {
    auto root = object();
    if (!root || !cJSON_AddStringToObject(root.get(), "sessionId", ticket.session.c_str())) return {};
    auto* files = cJSON_AddObjectToObject(root.get(), "files");
    if (!files || !cJSON_AddStringToObject(files, id.c_str(), ticket.token.c_str())) return {};
    return print(root);
}

bool readTicket(const string& json, const string& id, Ticket& ticket) {
    auto root = parse(json);
    // 按申请时的文件 ID 查找令牌，避免使用响应中其他文件的许可。
    ticket = {str(root.get(), "sessionId"), str(field(root.get(), "files"), id.c_str())};
    return identifier(ticket.session) && identifier(ticket.token);
}

bool hasParam(string_view query, string_view key, string_view expected) {
    bool found = false;
    // 先按原始的 & 和 = 切分，再解码参数值，避免把值里的转义分隔符当成新参数。
    while (!query.empty()) {
        auto end = query.find('&');
        auto part = query.substr(0, end);
        auto eq = part.find('=');
        if (eq != string_view::npos && part.substr(0, eq) == key) {
            // 即便值相同也拒绝重复参数，保证一个字段只有一种解释。
            if (found || !matchesEncoded(part.substr(eq + 1), expected)) return false;
            found = true;
        }
        if (end == string_view::npos) break;
        query.remove_prefix(end + 1);
    }
    return found;
}

string Ticket::path(const string& id) const {
    return string(api) + "upload?sessionId=" + encode(session) + "&fileId=" + encode(id) + "&token=" + encode(token);
}

bool Ticket::matches(string_view query, string_view id) const {
    return !token.empty() && !session.empty() && hasParam(query, "sessionId", session) &&
           hasParam(query, "fileId", id) && hasParam(query, "token", token);
}
}  // namespace ls
