#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace ls {
using std::string;
using std::string_view;

// LocalSend v2 的默认端口和接口路径。以下两个大小限制都以字节为单位。
constexpr uint16_t port = 53317;
constexpr char api[] = "/api/localsend/v2/";
constexpr size_t maxJson = 8192;
constexpr uint32_t maxFile = 0x7fffffff;  // 文件偏移量保持在 32 位有符号整数范围内。

/// 设备对外声明的信息。HTTPS 下 fingerprint 是证书摘要，HTTP 下是设备标识。
struct Peer {
    string alias, fingerprint;
    uint16_t port = ls::port;
    bool https = true;
};

/// 单文件上传申请。id 用于关联许可，name 是保存时使用的文件名，sha256 允许为空。
struct Offer {
    Peer sender;
    string id, name, sha256;
    uint32_t size = 0;
};

/// 接收方批准后发回的许可。session 标识本次会话，token 只用于指定文件。
struct Ticket {
    string session, token;

    /// 将会话、文件 ID 和令牌编码到上传地址中。
    string path(const string& id) const;
    /// 核对上传请求中的三个参数是否都与本次许可一致。
    bool matches(string_view query, string_view id) const;
};

/// 检查文件名能否直接放进接收目录，拒绝路径、隐藏文件名和不支持的字符。
bool validName(string_view name);
/// 仅检查 SHA-256 文本格式，实际内容校验在写卡时执行。
bool isHash(string_view value);

/// 生成设备信息 JSON。announce 为 true 时，请求收到组播的设备回应。
string describe(const Peer& peer, bool announce = false);
/// 解析设备信息，同时给出是否需要回复通告。
bool readPeer(const string& json, Peer& peer, bool& announce);
/// 解析单台设备的 /info 响应。缺省的端口和协议沿用本次连接，不接受重定向。
bool readInfo(const string& json, Peer& peer, uint16_t contactedPort, bool secure);

/// 把发送方和文件信息编码成 prepare-upload 的请求正文。
string prepare(const Offer& file);
/// 读取并检查申请，仅接受一份合法的文件信息。
bool readOffer(const string& json, Offer& file);

/// 生成同意接收的响应，将文件 ID 映射到对应令牌。
string acceptFile(const Ticket& ticket, const string& id);
/// 从接收方响应中取出会话 ID 和指定文件的令牌。
bool readTicket(const string& json, const string& id, Ticket& ticket);

/// 要求查询参数恰好出现一次，且解码后与预期值完全一致。
bool hasParam(string_view query, string_view key, string_view expected);

}  // namespace ls
