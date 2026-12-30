#pragma once

#include "manifest.h"

namespace ls {
// 握手信息和单个 JSON 成员的上限。整批消息按流处理，另设网络输入预算。
constexpr uint16_t port = 53317;
constexpr char api[] = "/api/localsend/v2/";
constexpr size_t maxJson = 8192;
constexpr size_t maxManifest = 4 * 1024 * 1024;

/// 设备对外声明的信息。HTTPS 下 fingerprint 是证书摘要，HTTP 下是设备标识。
struct Peer {
    string alias, fingerprint;
    uint16_t port = ls::port;
    bool https = true;
};

struct Batch {
    Peer sender;
    Manifest files;
    string session;
    size_t accepted = 0;
    uint64_t acceptedBytes = 0;
    void clear();
    bool take(string_view query, Item& file);
    string uploadPath(const Item& file) const;
    string cancelPath() const;
};

/// 校验单个路径分量，再逐层校验传输路径。
bool validPath(string_view path);
bool validName(string_view name);
/// 仅检查 SHA-256 文本格式，实际内容校验在写卡时执行。
bool isHash(string_view value);

/// 生成设备信息 JSON。announce 为 true 时，请求收到组播的设备回应。
string describe(const Peer& peer, bool announce = false);
/// 解析设备信息，同时给出是否需要回复通告。
bool readPeer(const string& json, Peer& peer, bool& announce);
/// 解析单台设备的 /info 响应。缺省的端口和协议沿用本次连接，不接受重定向。
bool readInfo(const string& json, Peer& peer, uint16_t contactedPort, bool secure);

class Message;
class Channel;
/// 接收端逐个解析清单项，发送端按 Content-Length 分块输出。不会在内存中拼装整批 JSON。
bool prepare(const Batch& batch, Scratch& body, bool* oversized = nullptr);
bool readOffer(Message& message, Batch& batch);
bool acceptFiles(const Batch& batch, Scratch& body);
bool readTicket(Message& message, Batch& batch);
bool sendBody(Channel& stream, Scratch& body);
size_t bodyLength(Scratch& body);

/// 要求查询参数恰好出现一次，且解码后与预期值完全一致。
bool hasParam(string_view query, string_view key, string_view expected);

}  // namespace ls
