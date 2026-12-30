#include "http.h"
#include <algorithm>
#include <charconv>
#include <cctype>

namespace ls {
namespace {
// 要求整段文本都是合法数字，避免将带有多余字符的长度字段当成有效值。
template <typename T>
bool number(string_view data, T& result, int base = 10) {
    auto end = data.data() + data.size();
    auto parsed = std::from_chars(data.data(), end, result, base);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

string_view trim(string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}
}  // namespace

// TCP 每次读取的边界与 HTTP 报文无关。先用完上次读到的数据，再向通道请求下一段。
bool Message::refill(unsigned ms) {
    if (next < used) return true;
    int count = io.read(buffer, sizeof(buffer), ms);
    if (count <= 0) return false;
    next = 0;
    used = count;
    return true;
}

// 只接受以 CRLF 结束的行。回车和换行可能分别出现在两次读取中。
bool Message::line(string& value) {
    value.clear();
    while (value.size() < 1536 && refill()) {
        char c = buffer[next++];
        if (c == '\r') return refill() && buffer[next++] == '\n';
        if (c == '\n' || c == '\0') return false;
        value += c;
    }
    return false;
}

bool Message::headers(bool response, unsigned firstByteMs) {
    string s;
    if (!refill(firstByteMs) || !line(s)) return false;
    auto space = s.find(' ');
    if (space == string::npos) return false;
    // 同一个解析器用于收发两端。响应首行包含状态码，请求首行包含方法、路径和协议版本。
    if (response) {
        if (!s.starts_with("HTTP/1.") || !number(string_view(s).substr(space+1, 3), status)) return false;
    } else {
        method = s.substr(0, space);
        auto end = s.find(' ', space+1);
        if (end == string::npos || s.compare(end+1, 7, "HTTP/1.") != 0) return false;
        path = s.substr(space+1, end-space-1);
        // 分开保存路由路径和查询参数，上传时再按参数名核对会话和令牌。
        auto q = path.find('?');
        if (q != string::npos) {
            query = path.substr(q+1);
            path.resize(q);
        }
    }

    bool sized = false, expect = false;
    // 限制首行之后的头部总长度，每行末尾的回车和换行也计入预算。
    size_t budget = 4096;
    while (true) {
        if (!line(s) || s.size()+2 > budget) return false;
        budget -= s.size()+2;
        if (s.empty()) break;
        auto colon = s.find(':');
        if (colon == string::npos) return false;
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        string_view key(s.data(), colon);
        const auto value = trim(string_view(s).substr(colon+1));
        // 正文长度只能用一种方式指定。拒绝重复长度、混用分块编码和固定长度等有歧义的情况。
        if (key == "content-length") {
            if (sized || chunked || !number(value, length)) return false;
            sized = true;
        } else if (key == "transfer-encoding") {
            if (sized || chunked || value != "chunked") return false;
            chunked = true;
        } else if (key == "expect") expect = value == "100-continue";
    }
    // 客户端可能等到 100 Continue 才发正文。这条临时响应只允许继续发送当前请求体。
    return response || !expect || io.send("HTTP/1.1 100 Continue\r\n\r\n");
}

bool Message::body(size_t remaining, const std::function<bool(const char*, size_t)>& sink) {
    string s;
    do {
        // 固定长度正文只处理一轮。分块正文的每一块都有独立的十六进制长度，零长度块表示结束。
        size_t count = length;
        if (chunked) {
            if (!line(s) || !number(string_view(s).substr(0, s.find(';')), count, 16)) return false;
            if (!count) return line(s) && s.empty();
        }
        // remaining 是整条消息还能接收的字节数，count 是当前块还没交给回调的字节数。
        if (count > remaining) return false;
        remaining -= count;
        while (count) {
            if (!refill()) return false;
            size_t n = std::min(count, used-next);
            if (!sink(buffer+next, n)) return false;
            count -= n;
            next += n;
        }
        // 每个非空分块末尾还有一对 CRLF，不能把它们写进文件。
        if (chunked && (!line(s) || !s.empty())) return false;
    } while (chunked);
    return true;
}

// 只有较小的 JSON 消息需要完整留在内存中，文件正文通过 body 的回调直接写卡。
bool Message::json(string& output, size_t limit) {
    output.clear();
    if (!chunked && length <= limit) output.reserve(length);
    return body(limit, [&](const char* data, size_t n) {
        output.append(data, n);
        return true;
    }) && !output.empty();
}

bool reply(Channel& channel, int code, const string& json) {
    return replyHeader(channel, code, json.size()) && channel.send(json);
}

bool replyHeader(Channel& channel, int code, size_t size) {
    return channel.send("HTTP/1.1 " + std::to_string(code) + (code == 200 ? " OK" : " Error") +
        "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
        std::to_string(size) + "\r\n\r\n");
}

bool post(Channel& channel, const string& host, const string& path, size_t size, bool file) {
    return channel.send("POST " + path + " HTTP/1.1\r\nHost: " + host +
        "\r\nConnection: close\r\nContent-Type: " + (file ? "application/octet-stream" : "application/json") +
        "\r\nContent-Length: " + std::to_string(size) + "\r\n\r\n");
}
}  // namespace ls
