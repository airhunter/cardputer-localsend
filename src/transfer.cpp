// 文件收发分两步。prepare-upload 交换文件信息和上传许可，upload 才传输文件内容。

#include "transfer.h"
#include "ui.h"

#include <SD.h>
#include <strings.h>

namespace ls {
namespace {
// SD 接口使用卡内路径，C 标准库的 fopen 还需要加上挂载点 /sd。
constexpr char inbox[] = "/LocalSend/";
constexpr char mount[] = "/sd";

// 同一份十六进制摘要可能使用不同的字母大小写，空值不能当作有效指纹。
bool sameId(const string& claimed, const string& actual) {
    return !actual.empty() && strcasecmp(claimed.c_str(), actual.c_str()) == 0;
}

// 先写入隐藏的 .part 文件，关闭文件、核对长度并通过可选的 SHA-256 校验后才改为正式文件名。
// 返回值是给发送方的 HTTP 状态码。
int save(Message& request, const Offer& offer) {
    const string dest = string(inbox) + offer.name;
    const string tmp = string(inbox) + ".ls-" + randomId() + ".part";
    if (SD.exists(dest.c_str()) || SD.exists(tmp.c_str())) return 409;
    FILE* out = fopen((mount + tmp).c_str(), "wb");
    if (!out) return 507;
    uint32_t done = 0;
    const bool check = !offer.sha256.empty();
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    ui::progress("正在接收", offer.name, 0, offer.size);
    bool ok = !check || psa_hash_setup(&hash, PSA_ALG_SHA_256) == PSA_SUCCESS;
    // HTTP 解析器每读到一段正文就调用一次这里的函数，边写卡边计算摘要，内存用量与文件大小无关。
    ok = ok && request.body(offer.size, [&](const char* data, size_t n) {
        if (fwrite(data, 1, n, out) != n) return false;
        if (check && psa_hash_update(&hash, reinterpret_cast<const uint8_t*>(data), n) != PSA_SUCCESS)
            return false;
        done += n;
        ui::progress("正在接收", offer.name, done, offer.size);
        // 每跨过 32 KiB 边界就短暂让出 CPU，给其他任务运行的机会。
        if (done / 32768 != (done-n) / 32768) delay(1);
        return true;
    });
    // 缓冲写入可能到刷新或关闭文件时才报错，因此这两步也要检查。
    if (fflush(out) != 0 || ferror(out)) ok = false;
    if (fclose(out) != 0) ok = false;
    int status = ok && done == offer.size ? 200 : 400;
    if (check && status == 200) {
        uint8_t digest[32];
        size_t n;
        if (psa_hash_finish(&hash, digest, sizeof(digest), &n) != PSA_SUCCESS ||
            !sameId(offer.sha256, hex(digest, n))) status = 422;
    }
    psa_hash_abort(&hash);
    // 收完后再次检查重名，避免覆盖传输期间出现的同名文件。失败时清理临时文件。
    if (status == 200 && (SD.exists(dest.c_str()) || !SD.rename(tmp.c_str(), dest.c_str()))) status = 507;
    if (status != 200) {
        SD.remove(tmp.c_str());
        return status;
    }
    // 从发送时使用的 SD 接口重新打开最终文件。核对失败时保留文件，便于检查。
    File saved = SD.open(dest.c_str(), FILE_READ);
    if (!saved || saved.isDirectory() || saved.size() != offer.size) {
        Serial.println("LocalSend: cannot verify saved file on TF card");
        return 507;
    }
    return status;
}

string errorLabel(int status) {
    switch (status) {
    case 401: return "对方需要 PIN，暂不支持";
    case 403: return "对方拒绝接收";
    case 409: return "对方正在传输";
    case 422: return "校验失败";
    default: return "传输失败  HTTP " + std::to_string(status);
    }
}
}  // namespace

void Receiver::reset(const string& reason) {
    event = reason;
    ticket = {};
    offer = {};
}

void Receiver::expire() {
    // 60 秒从用户按下同意开始计算，只限制等待上传请求的时间。
    if (pending() && millis()-acceptedAt >= 60000) reset("已超时，等待新文件");
}

void Receiver::handle(Message& request, Connection& stream, IPAddress ip,
                      void (*onSaved)(const Peer&, IPAddress)) {
    expire();
    if (request.method != "POST") { reply(stream, 405); return; }
    // 第一步只接收文件信息。同一时间只保留一份申请，防止后来的请求覆盖已批准的文件。
    if (request.path == string(api)+"prepare-upload") {
        if (pending()) { reply(stream, 409); return; }
        string json;
        if (!request.json(json) || !readOffer(json, offer)) {
            event = "请发送单个普通文件";
            reply(stream, 400);
            return;
        }
        // HTTPS 下，申请中的发送方指纹必须与当前客户端证书一致。
        if (!stream.fingerprint().empty() && !sameId(offer.sender.fingerprint, stream.fingerprint())) {
            reply(stream, 403);
            return;
        }
        if (SD.exists((string(inbox)+offer.name).c_str())) {
            reset("重名文件，请先改名");
            reply(stream, 409);
            return;
        }
        const string mark = stream.fingerprint().empty() ? "HTTP 明文" : "HTTPS  " + stream.fingerprint().substr(0, 12);
        if (!ui::confirm("是否接收文件？", {offer.sender.alias, ip.toString().c_str(),
                         offer.name, ui::sizeLabel(offer.size), mark}, "接收", "拒绝",
                         stream.fingerprint().empty())) {
            reset("已拒绝");
            reply(stream, 403);
            return;
        }
        // 用户同意后才生成会话 ID 和文件令牌，并记住来源 IP，供下一次连接核对。
        source = ip;
        ticket = {randomId(), randomId()};
        acceptedAt = millis();
        event = "已接受，等待上传";
        auto body = acceptFile(ticket, offer.id);
        if (body.empty() || !reply(stream, 200, body)) reset("请求已断开");
        return;
    }
    const bool upload = request.path == string(api)+"upload";
    if (!upload && request.path != string(api)+"cancel") { reply(stream, 404); return; }
    // 上传和取消都必须来自原会话的发送方。HTTPS 还要核对新连接上的证书。
    if (!pending() || source != ip ||
        (!stream.fingerprint().empty() && !sameId(offer.sender.fingerprint, stream.fingerprint())) ||
        !hasParam(request.query, "sessionId", ticket.session)) {
        reply(stream, 403);
        return;
    }
    if (!upload) {
        reset("对方已取消");
        reply(stream, 200);
        return;
    }
    // 第二步上传文件时还要核对文件 ID 和令牌，随后无论保存是否成功都撤销本次许可。
    if (!ticket.matches(request.query, offer.id)) { reply(stream, 403); return; }
    int result = save(request, offer);
    reply(stream, result);
    // 复用已核对的发送方和连接来源。即使错过了组播，也能直接把文件发回去。
    if (result == 200) onSaved(offer.sender, source);
    Serial.printf("Receive status %d, %lu bytes\n", result, offer.size);
    reset(result == 200 ? "已保存 " + offer.name : result == 422 ? "校验失败" : "接收失败，请检查 TF 卡");
}

string sendFile(Identity& identity, const Peer& self, const Device& target, const string& path) {
    File file = SD.open(path.c_str(), FILE_READ);
    if (!file || file.isDirectory() || file.size() > maxFile) return "无法读取或文件过大";
    // 只把文件名发给对方，TF 卡上的目录结构留在本机。
    const string name = path.substr(path.rfind('/')+1);
    if (!validName(name)) return "文件名不支持";
    // 每次只发一个文件，固定使用 ID “1”。发送时省略可选摘要，避免提前读完整个文件。
    Offer offer{self, "1", name, "", uint32_t(file.size())};
    const string host = string(target.ip.toString().c_str()) + ":" + std::to_string(target.info.port);
    const string mark = self.https ? "HTTPS  " + target.info.fingerprint.substr(0, 12) : "HTTP 明文";
    if (!ui::confirm("确认发送？", {target.info.alias, host, name, ui::sizeLabel(offer.size), mark},
                     "发送", "取消", !self.https))
        return "已取消发送";
    ui::screen("等待对方确认", {target.info.alias, name, ui::sizeLabel(offer.size)}, "最长等待 60 秒");
    Ticket ticket;
    // 第一条连接发送申请，最多等 60 秒接收响应首字节。离开作用域后释放连接，只保留上传许可。
    {
        NetworkClient tcp;
        if (!tcp.connect(target.ip, target.info.port, 4000)) return "连接失败，请重新发现";
        Connection conn(tcp);
        if (!conn.start(identity, self.https, &target.info)) return "TLS 或设备指纹不匹配";
        string json = prepare(offer);
        Message response(conn);
        if (json.empty() || !post(conn, host, string(api)+"prepare-upload", json.size()) ||
            !conn.send(json) || !response.headers(true, 60000)) return "请求失败或超时";
        if (response.status != 200) return errorLabel(response.status);
        if (!response.json(json) || !readTicket(json, offer.id, ticket)) return "未获得上传许可";
    }
    // 第二条连接重新核对目标身份，在上传地址中携带刚拿到的会话 ID、文件 ID 和令牌。
    NetworkClient tcp;
    if (!tcp.connect(target.ip, target.info.port, 4000)) return "上传连接失败";
    Connection conn(tcp);
    if (!conn.start(identity, self.https, &target.info)) return "上传时 TLS 校验失败";
    if (!post(conn, host, ticket.path(offer.id), offer.size, true)) return "上传请求失败";
    ui::progress("正在发送", name, 0, offer.size);
    // 用同一块 2 KiB 缓冲区循环读卡和发送，最后一块只读取剩余字节。
    uint8_t block[2048];
    uint32_t sent = 0;
    while (sent < offer.size) {
        size_t n = file.read(block, std::min<size_t>(offer.size-sent, sizeof(block)));
        if (!n || n > sizeof(block) || !conn.write(block, n)) return "发送中断";
        sent += n;
        ui::progress("正在发送", name, sent, offer.size);
        if (sent / 32768 != (sent-n) / 32768) delay(1);
    }
    // 进度达到 100% 只表示本机已写完数据，还要等接收方返回成功状态。
    Message response(conn);
    if (!response.headers(true, 15000)) return "未收到传输确认";
    Serial.printf("Send status %d, %lu bytes\n", response.status, sent);
    return response.status == 200 ? "已发送 " + name : errorLabel(response.status);
}
}  // namespace ls
