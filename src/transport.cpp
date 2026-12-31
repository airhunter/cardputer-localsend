// 本文件管理设备身份和 TCP 连接上的加密。HTTP 报文解析在 http.cpp，文件处理在 transfer.cpp。

#include "transport.h"

#include <Arduino.h>
#include <Preferences.h>
#include <inttypes.h>
#include <lwip/sockets.h>
#include <strings.h>

namespace ls {
namespace {
// 证书和私钥作为一条 NVS 记录保存，避免分开写入时断电，导致新证书配上旧私钥。
struct SavedIdentity {
    uint16_t keySize, certSize;
    uint8_t key[192], cert[640];
};

// 对证书的 DER 原始字节计算 SHA-256，本机标识和握手得到的对端指纹都用这一格式。
string digest(const uint8_t* data, size_t size) {
    uint8_t hash[32];
    size_t n;
    if (psa_hash_compute(PSA_ALG_SHA_256, data, size, hash, sizeof(hash), &n) != PSA_SUCCESS) return {};
    return hex(hash, n);
}

// 通过 PSA 生成 P-256 密钥对，再交给 mbedTLS 生成自签名证书。
bool generate(SavedIdentity& out) {
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_EXPORT | PSA_KEY_USAGE_SIGN_HASH);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    mbedtls_svc_key_id_t id;
    if (psa_generate_key(&attr, &id) != PSA_SUCCESS) return false;
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    int result = mbedtls_pk_copy_from_psa(id, &key);
    psa_destroy_key(id);

    mbedtls_x509write_cert cert;
    mbedtls_x509write_crt_init(&cert);
    mbedtls_x509write_crt_set_md_alg(&cert, MBEDTLS_MD_SHA256);
    // 自签名证书的持有者和签发者使用同一把密钥。
    mbedtls_x509write_crt_set_subject_key(&cert, &key);
    mbedtls_x509write_crt_set_issuer_key(&cert, &key);
    uint8_t serial[16];
    esp_fill_random(serial, sizeof(serial));
    serial[0] = 1;
    constexpr char name[] = "CN=Cardputer ADV";
    if (!result) result = mbedtls_x509write_crt_set_serial_raw(&cert, serial, sizeof(serial));
    if (!result) result = mbedtls_x509write_crt_set_subject_name(&cert, name);
    if (!result) result = mbedtls_x509write_crt_set_issuer_name(&cert, name);
    if (!result) result = mbedtls_x509write_crt_set_validity(&cert, "20240101000000", "20440101000000");
    // 写入 DER 格式时，成功返回实际写入的字节数，失败返回负数。
    if (!result) result = mbedtls_x509write_crt_der(&cert, out.cert, sizeof(out.cert));
    mbedtls_x509write_crt_free(&cert);
    if (result > 0) {
        out.certSize = result;
        result = mbedtls_pk_write_key_der(&key, out.key, sizeof(out.key));
    }
    mbedtls_pk_free(&key);
    if (result <= 0) {
        Serial.printf("Identity generation failed: %d\n", result);
        return false;
    }
    out.keySize = result;
    return true;
}

// 握手、读取和写入共用这段超时逻辑。只重试暂时未就绪的操作，其他结果直接交给调用方。
template <class Operation>
int waitFor(unsigned ms, Operation run) {
    if (!ms) return MBEDTLS_ERR_SSL_TIMEOUT;
    const auto started = millis();
    do {
        int r = run();
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) return r;
        delay(2);
    } while (millis() - started < ms);
    return MBEDTLS_ERR_SSL_TIMEOUT;
}

// 当前固件在握手结束后不保留对端证书，因此在验证回调里提前记录指纹。
// depth 为 0 表示当前连接的对端证书，忽略证书链中的上级证书。
int capture(void* ctx, mbedtls_x509_crt* crt, int depth, uint32_t*) {
    if (depth == 0) *static_cast<string*>(ctx) = digest(crt->raw.p, crt->raw.len);
    return 0;
}
}  // namespace

string hex(const uint8_t* bytes, size_t size) {
    constexpr char digits[] = "0123456789ABCDEF";
    string out;
    out.reserve(size * 2);
    for (size_t i = 0; i < size; ++i) {
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
    }
    return out;
}

string randomId() {
    uint8_t bytes[16];
    esp_fill_random(bytes, sizeof(bytes));
    return hex(bytes, sizeof(bytes));
}

bool Identity::begin() {
    // 切换 Wi-Fi 不改变设备身份，同一次开机期间可直接复用已加载的证书。
    if (!fingerprint.empty()) return true;
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    SavedIdentity saved{};
    Preferences prefs;
    bool storage = prefs.begin("ls-adv", false);
    const bool loaded = storage && prefs.getBytesLength("identity1") == sizeof(saved) &&
                        prefs.getBytes("identity1", &saved, sizeof(saved)) == sizeof(saved);
    if (!loaded && !generate(saved)) return false;
    if (!saved.certSize || !saved.keySize || saved.certSize > sizeof(saved.cert) ||
        saved.keySize > sizeof(saved.key)) return false;

    // mbedTLS 从缓冲区末尾向前写 DER，读取时用总容量减去有效长度，找到第一个有效字节。
    const uint8_t* der = saved.cert + sizeof(saved.cert) - saved.certSize;
    mbedtls_x509_crt_init(&cert);
    mbedtls_pk_init(&key);
    // 证书和私钥都能解析后，还要确认私钥与证书中的公钥配对。
    if (mbedtls_x509_crt_parse_der(&cert, der, saved.certSize) ||
        mbedtls_pk_parse_key(&key, saved.key + sizeof(saved.key) - saved.keySize, saved.keySize, nullptr, 0) ||
        mbedtls_pk_check_pair(&cert.pk, &key)) {
        mbedtls_pk_free(&key);
        mbedtls_x509_crt_free(&cert);
        return false;
    }
    fingerprint = digest(der, saved.certSize);
    // 保存失败时这次仍能使用新证书，但下次启动可能生成不同的指纹。
    if (!loaded && (!storage || prefs.putBytes("identity1", &saved, sizeof(saved)) != sizeof(saved)))
        Serial.println("NVS unavailable; identity lasts one boot");
    return !fingerprint.empty();
}

Connection::Connection(NetworkClient& socket) : fd(socket.fd()) {
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
}

Connection::~Connection() {
    if (tls) mbedtls_ssl_close_notify(&ssl);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
}

bool Connection::start(Identity& identity, bool secure, const Peer* target) {
    if (fd < 0 || (target && target->https != secure)) return false;
    // 只有显式选择 HTTP 时才跳过握手。HTTPS 握手失败会中止连接，不能自动降级。
    return !secure || handshake(identity, target != nullptr, target);
}

bool Connection::queryInfo(Identity& identity, bool secure, const string& host, Peer& peer,
                           const string& expected, uint32_t budgetMs) {
    started = millis();
    budget = budgetMs;
    if (fd < 0 || (secure && !handshake(identity, true, nullptr))) return false;
    if (!expected.empty() && (!secure || peerHash != expected)) return false;
    if (!send(string("GET ") + api + "info HTTP/1.1\r\nHost: " + host +
              "\r\nAccept: application/json\r\nConnection: close\r\n\r\n")) return false;
    Message response(*this);
    string json;
    if (!response.headers(true) || response.status != 200 || !response.json(json) ||
        !readInfo(json, peer, port, secure)) return false;
    // 查询不发送文件。之后的申请与上传会再次使用这个指纹验证对端。
    return remaining(1) && (!secure || peer.fingerprint == peerHash);
}

// 自动回查共用一个时间预算，避免每读一小段 HTTP 数据就重新等待完整的超时时间。
unsigned Connection::remaining(unsigned ms) const {
    if (!budget) return ms;
    uint32_t elapsed = millis() - started;
    if (elapsed >= budget) return 0;
    return ms < budget - elapsed ? ms : budget - elapsed;
}

// 记录对端主动关闭或重置连接。暂时没有数据、证书不匹配和无效请求均不属于这种情况。
int Connection::tx(void* context, const unsigned char* data, size_t size) {
    auto& conn = *static_cast<Connection*>(context);
    // 只认握手记录，忽略收到非 TLS 流量后发出的错误警告。
    if (size && data[0] == MBEDTLS_SSL_MSG_HANDSHAKE) conn.sentHello = true;
    int count = ::send(conn.fd, data, size, MSG_DONTWAIT);
    if (count < 0 && errno == EWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_WRITE;
    if (count < 0 && (errno == ECONNRESET || errno == EPIPE || errno == ENOTCONN)) conn.disconnected = true;
    return count;
}

int Connection::rx(void* context, unsigned char* data, size_t size) {
    auto& conn = *static_cast<Connection*>(context);
    int count = ::recv(conn.fd, data, size, MSG_DONTWAIT);
    if (count < 0 && errno == EWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
    if (count == 0 || (count < 0 && (errno == ECONNRESET || errno == ENOTCONN))) conn.disconnected = true;
    return count;
}

bool Connection::handshake(Identity& identity, bool client, const Peer* target) {
    if (identity.fingerprint.empty()) return false;
    int role = client ? MBEDTLS_SSL_IS_CLIENT : MBEDTLS_SSL_IS_SERVER;
    if (mbedtls_ssl_config_defaults(&config, role, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))
        return false;
    // LocalSend 设备使用自签名证书。允许证书链缺少受信任的签发者，但握手后仍要求取得对端指纹。
    // 主动发送时与发现阶段记录的指纹比对。接收请求时由注册或文件处理代码核对发送方声明的指纹。
    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_OPTIONAL);
    mbedtls_ssl_conf_verify(&config, capture, &peerHash);
    if (mbedtls_ssl_conf_own_cert(&config, &identity.cert, &identity.key) ||
        mbedtls_ssl_setup(&ssl, &config)) return false;
    if (client && mbedtls_ssl_set_hostname(&ssl, nullptr)) return false;
    mbedtls_ssl_set_bio(&ssl, this, tx, rx, nullptr);
    int result = waitFor(remaining(9000), [&]{ return mbedtls_ssl_handshake(&ssl); });
    if (result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) disconnected = true;
    if (result || peerHash.empty() || (target && strcasecmp(peerHash.c_str(), target->fingerprint.c_str()))) {
        Serial.printf("TLS handshake or fingerprint failed: %d, heap %" PRIu32 "\n", result, ESP.getFreeHeap());
        return false;
    }
    tls = true;
    return true;
}

int Connection::read(void* data, size_t size, unsigned ms) {
    auto* bytes = static_cast<uint8_t*>(data);
    int result = waitFor(remaining(ms), [&]{ return tls ? mbedtls_ssl_read(&ssl, bytes, size) : rx(this, bytes, size); });
    if (result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) disconnected = true;
    return result;
}

bool Connection::write(const void* data, size_t size) {
    auto* bytes = static_cast<const uint8_t*>(data);
    // 一次调用可能只写出部分数据，推进指针后继续发送余下的字节。
    while (size > 0) {
        int n = waitFor(remaining(10000), [&]{ return tls ? mbedtls_ssl_write(&ssl, bytes, size) : tx(this, bytes, size); });
        if (n <= 0) return false;
        bytes += n;
        size -= n;
    }
    return true;
}
}  // namespace ls
