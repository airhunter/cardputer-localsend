#pragma once
#include "protocol.h"
#include <functional>

namespace ls {

/// HTTP 层只依赖字节读写。固件用网络连接实现它，本机测试用内存模拟分段到达的数据。
struct Channel {
    virtual ~Channel() = default;
    /// 返回本次实际读到的字节数，0 表示没有更多数据，负数表示出错或超时。
    virtual int read(void* data, size_t size, unsigned timeoutMs) = 0;
    /// 成功时已写完指定长度的全部数据，包括其中可能出现的零字节。
    virtual bool write(const void* data, size_t size) = 0;
    bool send(string_view data) { return write(data.data(), data.size()); }
};

/// 解析一条 HTTP/1.1 消息。先调用 headers，再用同一个对象读取正文，保留已提前读到的字节。
class Message {
public:
    explicit Message(Channel& socket) : io(socket) {}
    /// 默认解析请求，传入 true 则解析响应。firstByteMs 单独控制等待首字节的时间。
    bool headers(bool response = false, unsigned firstByteMs = 6000);
    /// 逐段把正文交给 sink，累计不超过 limit 字节。回调返回 false 时停止读取。
    bool body(size_t limit, const std::function<bool(const char*, size_t)>& sink);
    /// 把长度受限的非空正文读入字符串，JSON 结构由协议层检查。
    bool json(string& output, size_t limit = maxJson);

    // 请求时填充方法、路径和查询参数，响应时填充状态码。
    string method, path, query;
    int status = 0;
private:
    Channel& io;
    char buffer[2048];
    // [next, used) 是当前缓冲区中尚未消费的数据范围。
    size_t next = 0, used = 0;
    size_t length = 0;
    bool chunked = false;
    bool refill(unsigned ms = 10000);
    bool line(string& value);
};

/// 回复 HTTP 状态码和可选的 JSON 正文。
bool reply(Channel& channel, int code, const string& json = {});
bool replyHeader(Channel& channel, int code, size_t size);

/// 只写 POST 请求头。调用方随后还需发送 size 字节的 JSON 或文件内容。
bool post(Channel& channel, const string& host, const string& path, size_t size, bool file = false);

}  // namespace ls
