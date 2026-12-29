#pragma once
#include "http.h"

#include <NetworkClient.h>
#include <mbedtls/ssl.h>
#include <psa/crypto.h>

namespace ls {
/// 生成 16 个随机字节并转为十六进制文本，供会话 ID、令牌和临时文件名使用。
string randomId();
/// 每个字节转换为两个大写十六进制字符，保留前导零。
string hex(const uint8_t* bytes, size_t size);

/// 本机长期使用的证书、私钥和证书指纹，供发送与接收连接共用。
class Identity {
public:
    /// 优先复用已有身份，首次使用时生成并尝试保存。初始化失败时返回 false。
    bool begin();
    string fingerprint;
    mbedtls_x509_crt cert{};
    mbedtls_pk_context key{};
};

/// 为 HTTP 层提供统一的明文或 TLS 通道。底层 NetworkClient 由调用方持有，须比本对象活得更久。
class Connection final : public Channel {
public:
    explicit Connection(NetworkClient& socket);
    ~Connection() override;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    /// 有 target 时作为客户端连接指定设备，否则作为服务端接受请求。secure 决定是否进行 TLS 握手。
    bool start(Identity& identity, bool secure, const Peer* target = nullptr);
    /// 手动查询和自动回查都核对 /info 与证书。自动回查还可指定原连接的指纹和总时间预算。
    bool queryInfo(Identity& identity, bool secure, const string& host, Peer& peer,
                   const string& expected = {}, uint32_t budgetMs = 0);
    /// 只在已经开始回复 TLS 握手、对端提前断开时允许考虑回查。
    bool interrupted() const { return sentHello && disconnected; }
    /// 返回本次握手中对端证书的 SHA-256 指纹。明文连接返回空串。
    const string& fingerprint() const { return peerHash; }
    int read(void* data, size_t size, unsigned timeoutMs) override;
    bool write(const void* data, size_t size) override;
private:
    bool handshake(Identity& identity, bool client, const Peer* target);
    static int tx(void* context, const unsigned char* data, size_t size);
    static int rx(void* context, unsigned char* data, size_t size);
    unsigned remaining(unsigned ms) const;
    int fd;
    uint32_t started = 0, budget = 0;
    bool sentHello = false, disconnected = false;
    bool tls = false;
    string peerHash;
    mbedtls_ssl_context ssl{};
    mbedtls_ssl_config config{};
};
}  // namespace ls
