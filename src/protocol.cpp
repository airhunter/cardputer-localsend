// LocalSend v2 的消息编解码。通过临时文件读写清单，固件和本机测试使用同一份实现。

#include "protocol.h"
#include "http.h"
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
Json parse(const string& text, bool requireObject = true) {
    constexpr int maxNodes = 128;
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
            if (++depth > 10 || ++nodes > maxNodes) return root;
        } else if (!quoted && ch == ',') {
            if (++nodes > maxNodes) return root;
        } else if (!quoted && (ch == '}' || ch == ']')) {
            if (--depth < 0) return root;
        }
    }
    // 预扫描只控制规模。完整报文必须是对象，逐项读取时也允许键名、令牌等 JSON 字符串。
    root.reset(cJSON_ParseWithOpts(text.c_str(), nullptr, true));
    if (requireObject && !cJSON_IsObject(root.get())) root.reset();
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
    return !value.empty() && value.size() <= maxId &&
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

// FAT 路径逐段检查。拒绝空段、点目录、绝对路径及畸形 UTF-8，避免文件系统和界面解释不一致。
bool validName(string_view name) {
    if (name.empty() || name.size() > 180 || name.front() == '.' || name.front() == ' ' ||
        name.back() == ' ' || name.back() == '.' || name.find_first_of("/\\:*?\"<>|") != string::npos)
        return false;
    return std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

bool validPath(string_view path) {
    if (path.size() > maxPath) return false;
    for (size_t i = 0; i < path.size();) {
        unsigned char lead = path[i++];
        if (lead < 0x80) continue;
        if (lead < 0xC2 || lead > 0xF4) return false;
        size_t extra = lead < 0xE0 ? 1 : lead < 0xF0 ? 2 : 3;
        if (i + extra > path.size()) return false;
        unsigned char second = path[i];
        if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second >= 0xA0) ||
            (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second >= 0x90)) return false;
        for (size_t j = 0; j < extra; ++j)
            if ((path[i++] & 0xC0) != 0x80) return false;
    }
    for (size_t level = 0; level <= maxDepth; ++level) {
        size_t slash = path.find('/');
        if (!validName(path.substr(0, slash))) return false;
        if (slash == string_view::npos) return true;
        path.remove_prefix(slash + 1);
    }
    return false;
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

// 分两层读取 LocalSend 的对象。只保留当前键和一个 JSON 值；转义、UTF-8、
// 对象和数组都允许跨越 TCP 分片。具体字段的解码与数值检查仍交给 cJSON。
namespace {
class Reader {
public:
    Reader(Batch& target, bool offer) : batch(target), offer(offer) {}
    bool read(Message& message) {
        if (!message.body(maxManifest, [&](const char* data, size_t size) {
            for (size_t i=0; i<size; ++i) if (!step(data[i])) return false;
            return true;
        }) || state!=Done || !gotInfo || !gotFiles || !batch.files.size() ||
            !batch.files.flush()) return false;
        if (offer) return batch.files.checkParents();
        if (!accepted) return false;
        batch.session = std::move(session);
        batch.accepted = accepted;
        batch.acceptedBytes = bytes;
        return true;
    }
private:
    Batch& batch;
    const bool offer;
    enum State { Start, FirstKey, Key, KeyText, Colon, Value, ValueText, Comma, Done } state = Start;
    bool gotInfo=false, gotFiles=false, inside=false, quoted=false, escaped=false;
    string raw, key, session;
    int depth=0;
    size_t accepted=0;
    uint64_t bytes=0;

    bool endObject() {
        state = inside ? Comma : Done;
        inside = false;
        return true;
    }

    bool member() {
        auto value = parse(raw, false);
        if (!value) return false;
        auto* obj = value.get();
        if (!inside) {
            if (key == (offer ? "info" : "sessionId")) {
                if (gotInfo) return false;
                gotInfo = true;
                if (offer) return cJSON_IsObject(obj) && decodeInfo(obj,batch.sender);
                if (!cJSON_IsString(obj) || !identifier(obj->valuestring)) return false;
                session = obj->valuestring;
            }
            return true;
        }
        if (offer) {
            if (!cJSON_IsObject(obj) || str(obj,"id") != key) return false;
            double size = cJSON_GetNumberValue(field(obj,"size"));
            if (!(size >= 0 && size <= maxFile && size == std::floor(size))) return false;
            auto* hash = field(obj,"sha256");
            if (hash && !cJSON_IsNull(hash) && !cJSON_IsString(hash)) return false;
            return batch.files.append({key, str(obj,"fileName"), uint32_t(size), str(obj,"sha256"), {}});
        }
        size_t index;
        Item item;
        if (!cJSON_IsString(obj) || !identifier(obj->valuestring) ||
            !batch.files.findId(key,index) || !batch.files.read(index,item) ||
            !item.token.empty() || !batch.files.setToken(index,obj->valuestring)) return false;
        ++accepted;
        bytes += item.size;
        return true;
    }

    bool step(char ch) {
        if (ch == '\0') return false;
        if (state != KeyText && state != ValueText &&
            (ch==' ' || ch=='\r' || ch=='\n' || ch=='\t')) return true;
        switch (state) {
        case Start: state=FirstKey; return ch=='{';
        case FirstKey:
            if (ch=='}') return endObject();
            [[fallthrough]];
        case Key:
            if (ch!='"') return false;
            raw = "\"";
            state = KeyText;
            return true;
        case KeyText:
            if (raw.size() >= maxJson) return false;
            raw += ch;
            if (escaped) escaped=false;
            else if (ch=='\\') escaped=true;
            else if (ch=='"') {
                auto value = parse(raw, false);
                if (!cJSON_IsString(value.get()) || !identifier(value->valuestring)) return false;
                key = value->valuestring;
                state = Colon;
            }
            return true;
        case Colon: state=Value; return ch==':';
        case Value:
            if (!inside && key=="files") {
                if (gotFiles || ch!='{') return false;
                inside = gotFiles = true;
                state=FirstKey;
                return true;
            }
            raw.clear();
            state=ValueText;
            [[fallthrough]];
        case ValueText:
            if (!quoted && !depth && (ch==',' || ch=='}')) {
                if (!member()) return false;
                state=Comma;
                return step(ch);
            }
            if (raw.size() >= maxJson) return false;
            raw += ch;
            if (escaped) escaped=false;
            else if (quoted && ch=='\\') escaped=true;
            else if (ch=='"') quoted=!quoted;
            else if (!quoted && (ch=='{' || ch=='[')) { if (++depth>10) return false; }
            else if (!quoted && (ch=='}' || ch==']')) { if (--depth<0) return false; }
            return true;
        case Comma:
            if (ch=='}') return endObject();
            state=Key;
            return ch==',';
        case Done: return false;
        }
        return false;
    }
};

// 先在卡上组成紧凑的 JSON，得到准确 Content-Length，再向网络分块发送。
bool encodeBatch(const Batch& batch, bool offer, Scratch& body, bool* oversized = nullptr) {
    if (oversized) *oversized = false;
    if (!batch.files.size() || !body.open()) return false;
    auto header = object();
    if (!header) return false;
    if (offer) {
        if (!addInfo(cJSON_AddObjectToObject(header.get(),"info"),batch.sender)) return false;
    } else if (!identifier(batch.session) ||
               !cJSON_AddStringToObject(header.get(),"sessionId",batch.session.c_str())) return false;
    string prefix = print(header);
    if (prefix.empty()) return false;
    prefix.pop_back();
    prefix += ",\"files\":{";
    size_t length = 0;
    auto write = [&](string_view data) {
        length += data.size();
        if (length > maxManifest) {
            if (oversized) *oversized = true;
            return false;
        }
        return fwrite(data.data(),1,data.size(),body.get()) == data.size();
    };
    if (!write(prefix)) return false;
    bool first = true;
    Item file;
    for (size_t i=0; i<batch.files.size(); ++i) {
        if (!batch.files.read(i,file)) return false;
        if (!offer && file.token.empty()) continue;
        auto item = object();
        if (!item) return false;
        if (offer) {
            auto* f = cJSON_AddObjectToObject(item.get(), file.id.c_str());
            if (!f || !cJSON_AddStringToObject(f,"id",file.id.c_str()) ||
                !cJSON_AddStringToObject(f,"fileName",file.name.c_str()) ||
                !cJSON_AddNumberToObject(f,"size",file.size) ||
                !cJSON_AddStringToObject(f,"fileType","application/octet-stream") ||
                (!file.sha256.empty() && !cJSON_AddStringToObject(f,"sha256",file.sha256.c_str()))) return false;
        } else if (!cJSON_AddStringToObject(item.get(),file.id.c_str(),file.token.c_str())) return false;
        string json = print(item);
        if (json.size()<3 || (!first && !write(",")) ||
            !write(string_view(json).substr(1,json.size()-2))) return false;
        first = false;
    }
    return !first && write("}}") && !fflush(body.get()) && ftell(body.get()) == long(length);
}
}  // namespace

void Batch::clear() {
    files.clear();
    sender = {};
    session.clear();
    accepted = 0;
    acceptedBytes = 0;
}

bool prepare(const Batch& batch, Scratch& body, bool* oversized) {
    return encodeBatch(batch,true,body,oversized);
}
bool acceptFiles(const Batch& batch, Scratch& body) { return encodeBatch(batch,false,body); }

bool readOffer(Message& message, Batch& batch) {
    batch.clear();
    return Reader(batch,true).read(message);
}

bool readTicket(Message& message, Batch& batch) {
    return Reader(batch,false).read(message);
}

size_t bodyLength(Scratch& body) {
    const auto length = ftell(body.get());
    return length > 0 ? size_t(length) : 0;
}

bool sendBody(Channel& stream, Scratch& body) {
    FILE* fp = body.get();
    size_t remaining = bodyLength(body);
    if (!remaining || fseek(fp,0,SEEK_SET)) return false;
    char block[1024];
    while (remaining) {
        auto n = std::min(remaining,sizeof(block));
        if (fread(block,1,n,fp) != n || !stream.write(block,n)) return false;
        remaining -= n;
    }
    return true;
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

string Batch::uploadPath(const Item& file) const {
    return string(api)+"upload?sessionId="+encode(session)+"&fileId="+encode(file.id)+"&token="+encode(file.token);
}

string Batch::cancelPath() const {
    return string(api)+"cancel?sessionId="+encode(session);
}

// 先解码 ID 查找卡上记录。还要检查参数唯一性和令牌，用掉后才允许开始写入。
bool Batch::take(string_view query, Item& file) {
    if (session.empty() || !hasParam(query,"sessionId",session)) return false;
    string_view part = query;
    while (!part.starts_with("fileId=")) {
        auto amp = part.find('&');
        if (amp == string_view::npos) return false;
        part.remove_prefix(amp+1);
    }
    part.remove_prefix(7);
    part = part.substr(0,part.find('&'));
    string id;
    for (size_t i=0; i<part.size(); ++i) {
        if (id.size()==maxId) return false;
        char ch = part[i];
        if (ch=='%') {
            if (i+2 >= part.size()) return false;
            int hi=hexChar(part[i+1]), lo=hexChar(part[i+2]);
            if (hi<0 || lo<0) return false;
            ch=char(hi*16+lo);
            i+=2;
        } else if (ch=='+') ch=' ';
        id+=ch;
    }
    size_t index;
    return hasParam(query,"fileId",id) && files.findId(id,index) && files.read(index,file) &&
           !file.token.empty() && hasParam(query,"token",file.token) &&
           files.setToken(index,{}) && files.flush();
}
}  // namespace ls
