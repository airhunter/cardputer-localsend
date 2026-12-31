// 文件收发分两步。prepare-upload 交换文件信息和上传许可，upload 才传输文件内容。

#include "transfer.h"
#include "ui.h"
#include "storage.h"
#include <algorithm>
#include "i18n.h"

#include <SD.h>
#include <inttypes.h>
#include <strings.h>

namespace ls {
namespace {
// 传输中按 X 停止，保留已完成文件。限制轮询频率，避免每次网络读写都访问键盘总线。
bool cancelled(bool force = false) {
    static uint32_t last = 0;
    if (!force && millis()-last < 30) return false;
    last = millis();
    char k = ui::key();
    return k == 'x' || k == 'X' || k == ui::escape || k == '`';
}

string counts(size_t done, size_t total) {
    return std::to_string(done)+"/"+std::to_string(total);
}

// 接收与发送共用一张确认页。单文件保留原来的名称和大小，批量通过 Tab 逐页核对。
bool confirmBatch(const Batch& batch, const Peer& peer, const string& host, bool receive, bool secure) {
    const auto& files = batch.files;
    bool multi = files.size() > 1;
    Item first;
    if (!files.read(0,first)) return false;
    string mark = secure ? "HTTPS  "+peer.fingerprint.substr(0,12) : txt::HttpPlain();
    string label = multi ? std::to_string(files.size())+txt::BatchSize() : first.name;
    string amount = ui::sizeLabel(batch.files.total());
    if (receive && (multi || SD.exists((inbox+first.name).c_str()))) amount += string("  ")+txt::NoOverwrite();
    const char* title = receive ? (multi ? txt::BatchReceive() : txt::ReceivePrompt())
                                : (multi ? txt::BatchSend() : txt::SendPrompt());
    return ui::confirm(title, {peer.alias, host, label, amount, mark},
                       receive ? txt::Accept() : txt::Send(),
                       receive ? txt::Reject() : txt::Cancel(), !secure, multi ? &files : nullptr);
}

// 同一份十六进制摘要可能使用不同的字母大小写，空值不能当作有效指纹。
bool sameId(const string& claimed, const string& actual) {
    return !actual.empty() && strcasecmp(claimed.c_str(), actual.c_str()) == 0;
}

// 先写入隐藏的工作目录，关闭文件、核对长度并通过可选的 SHA-256 校验后才改为正式文件名。
// 返回值是给发送方的 HTTP 状态码。
int save(Message& request, const Item& offer, const string& dest, const ui::Progress& progress) {
    bool stopped = false;
    if (SD.exists(dest.c_str())) return 409;
    Scratch temp;
    if (!temp.open()) return 507;
    FILE* out = temp.get();
    uint32_t done = 0;
    const bool check = !offer.sha256.empty();
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    if (progress.count == 1) ui::beginProgress(txt::Receiving(), progress);
    ui::progress(offer.name, 0, offer.size, progress);
    bool ok = !check || psa_hash_setup(&hash, PSA_ALG_SHA_256) == PSA_SUCCESS;
    // HTTP 解析器每读到一段正文就调用一次这里的函数，边写卡边计算摘要，内存用量与文件大小无关。
    ok = ok && request.body(offer.size, [&](const char* data, size_t n) {
        if (cancelled()) { stopped = true; return false; }
        if (fwrite(data, 1, n, out) != n) return false;
        if (check && psa_hash_update(&hash, reinterpret_cast<const uint8_t*>(data), n) != PSA_SUCCESS)
            return false;
        done += n;
        ui::progress(offer.name, done, offer.size, progress);
        // 每跨过 32 KiB 边界就短暂让出 CPU，给其他任务运行的机会。
        if (done / 32768 != (done-n) / 32768) delay(1);
        return true;
    });
    // 缓冲写入可能到刷新或关闭文件时才报错，因此这两步也要检查。
    if (fflush(out) != 0 || ferror(out)) ok = false;
    if (!temp.close()) ok = false;
    int status = stopped ? 403 : ok && done == offer.size ? 200 : 400;
    if (check && status == 200) {
        uint8_t digest[32];
        size_t n;
        if (psa_hash_finish(&hash, digest, sizeof(digest), &n) != PSA_SUCCESS ||
            !sameId(offer.sha256, hex(digest, n))) status = 422;
    }
    psa_hash_abort(&hash);
    // 收完后再次检查重名，避免覆盖传输期间出现的同名文件。失败时清理临时文件。
    if (status != 200) return status;
    if (SD.exists(dest.c_str()) || !SD.rename(temp.path().c_str()+sizeof(mountPoint)-1, dest.c_str()))
        return 507;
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
    case 401: return txt::PinRequired();
    case 403: return txt::PeerRejected();
    case 409: return txt::PeerBusy();
    case 422: return txt::BadHash();
    default: return txt::HttpError() + std::to_string(status);
    }
}
}  // namespace

void Receiver::reset(const string& reason) {
    event = reason;
    if (pending() && batch.files.size() > 1 && saved != batch.files.size())
        event += "  "+counts(saved, batch.files.size());
    batch.clear();
    saved = 0;
    savedBytes = 0;
}

void Receiver::expire() {
    // 仅计算文件之间的空闲时间，避免大文件传完后后续许可立即过期。
    if (pending() && millis()-acceptedAt >= 60000) reset(txt::Expired());
}

void Receiver::handle(Message& request, Connection& stream, IPAddress ip,
                      void (*onSaved)(const Peer&, IPAddress)) {
    expire();
    if (request.method != "POST") { reply(stream, 405); return; }
    if (request.path == string(api)+"prepare-upload") {
        if (pending()) { reply(stream, 409); return; }
        if (!readOffer(request, batch)) {
            bool io = !batch.files.good();
            reset(io ? txt::TempError() : txt::InvalidBatch());
            reply(stream, io ? 507 : 400);
            return;
        }
        if (!stream.fingerprint().empty() && !sameId(batch.sender.fingerprint, stream.fingerprint())) {
            reset(txt::WrongPeer());
            reply(stream, 403);
            return;
        }
        if (!confirmBatch(batch, batch.sender, ip.toString().c_str(), true, !stream.fingerprint().empty())) {
            bool io = !batch.files.good();
            reset(io ? txt::TempError() : txt::Rejected());
            reply(stream, io ? 507 : 403);
            return;
        }
        source = ip;
        batch.session = randomId();
        for (size_t i=0; i<batch.files.size(); ++i) {
            if (!batch.files.setToken(i,randomId())) {
                reset(txt::TempError());
                reply(stream,507);
                return;
            }
        }
        Scratch body;
        if (!batch.files.flush() || !acceptFiles(batch,body)) {
            reset(txt::TempError());
            reply(stream,507);
            return;
        }
        if (!replyHeader(stream,200,bodyLength(body)) || !sendBody(stream,body)) {
            reset(txt::LostRequest());
            return;
        }
        acceptedAt = millis();
        if (receivingBatch())
            ui::beginProgress(txt::Receiving(), {0, batch.files.size(), 0, batch.files.total()}, txt::Waiting());
        else event = txt::Waiting();
        return;
    }
    const bool upload = request.path == string(api)+"upload";
    if (!upload && request.path != string(api)+"cancel") { reply(stream, 404); return; }
    if (!pending() || source != ip ||
        (!stream.fingerprint().empty() && !sameId(batch.sender.fingerprint, stream.fingerprint())) ||
        !hasParam(request.query, "sessionId", batch.session)) {
        reply(stream, 403);
        return;
    }
    if (!upload) {
        reset(txt::PeerCancelled());
        reply(stream, 200);
        return;
    }
    // 不要求按清单顺序到达。每个文件的令牌仅用一次，重放不影响其他文件。
    Item file;
    if (!batch.take(request.query,file)) {
        if (!batch.files.good()) {
            reset(txt::TempError());
            reply(stream,507);
        } else reply(stream,403);
        return;
    }
    string dest = destination(file.name);
    const size_t count = batch.files.size();
    int result = dest.empty() ? 409 : save(request, file, dest, {saved, count, savedBytes, batch.files.total()});
    reply(stream, result);
    Serial.printf("Receive status %d, %" PRIu32 " bytes\n", result, file.size);
    if (result != 200) {
        reset(result == 422 ? txt::BadHash() : result == 409 ? txt::Duplicate() :
              result == 403 ? txt::Cancelled() : txt::SaveFailed());
        return;
    }
    onSaved(batch.sender, source);
    savedBytes += file.size;
    ++saved;
    ui::fileCompleted({saved, count, savedBytes, batch.files.total()});
    if (saved == count) {
        reset(txt::Saved() + (count == 1 ? dest.substr(sizeof(inbox)-1) : counts(saved,count)));
    } else {
        acceptedAt = millis();
    }
}

namespace {
// 每个文件单独打开 TCP/TLS 连接，复用同一会话。仅在确认上传成功后计入完成数。
string uploadFile(Identity& identity, const Batch& batch, const Device& target, const string& host,
                  const string& base, const Item& item, const ui::Progress& progress) {
    if (cancelled(true)) return txt::SendCancelled();
    File file = SD.open((base+item.name).c_str(), FILE_READ);
    if (!file || file.isDirectory() || file.size() != item.size) return txt::ReadFailed();
    ui::progress(item.name, 0, item.size, progress);
    NetworkClient tcp;
    if (!tcp.connect(target.ip, target.info.port, 4000)) return txt::UploadConnect();
    Connection conn(tcp);
    if (!conn.start(identity, batch.sender.https, &target.info)) return txt::UploadTls();
    if (!post(conn, host, batch.uploadPath(item), item.size, true)) return txt::UploadFailed();
    uint8_t block[2048];
    uint32_t sent = 0;
    while (sent < item.size) {
        if (cancelled()) return txt::SendCancelled();
        size_t n = file.read(block, std::min<size_t>(item.size-sent, sizeof(block)));
        if (!n || n > sizeof(block) || !conn.write(block, n)) return txt::Interrupted();
        sent += n;
        ui::progress(item.name, sent, item.size, progress);
        if (sent / 32768 != (sent-n) / 32768) delay(1);
    }
    Message response(conn);
    if (!response.headers(true, 15000)) return txt::Unconfirmed();
    Serial.printf("Send status %d, %" PRIu32 " bytes\n", response.status, sent);
    return response.status == 200 ? string{} : errorLabel(response.status);
}

// 出错或本机取消时通知接收方释放尚未消费的许可。不覆盖最初的错误原因。
void cancelRemote(Identity& identity, const Batch& batch, const Device& target, const string& host) {
    NetworkClient tcp;
    if (!tcp.connect(target.ip, target.info.port, 1500)) return;
    Connection conn(tcp);
    if (conn.start(identity, batch.sender.https, &target.info) &&
        post(conn, host, batch.cancelPath(), 0)) {
        Message response(conn);
        response.headers(true, 1500);
    }
}
}  // namespace

string sendFiles(Identity& identity, const Peer& self, const Device& target,
                 const string& base, PathList& names) {
    Batch batch;
    batch.sender = self;
    ui::screen(txt::ScanningFiles(), {base}, "");
    auto error = collectFiles(base, names, batch, []{return cancelled();});
    if (!error.empty()) return error;
    const string host = string(target.ip.toString().c_str()) + ":" + std::to_string(target.info.port);
    if (!confirmBatch(batch, target.info, host, false, self.https))
        return batch.files.good() ? txt::SendCancelled() : txt::TempError();
    size_t count = batch.files.size();
    Item first;
    if (!batch.files.read(0,first)) return txt::TempError();
    string label = count > 1 ? std::to_string(count)+txt::BatchSize() : first.name;
    ui::screen(txt::WaitPeer(), {target.info.alias, label, ui::sizeLabel(batch.files.total())}, txt::WaitTime());
    {
        Scratch json;
        bool oversized = false;
        if (!prepare(batch,json,&oversized)) return oversized ? txt::InvalidBatch() : txt::TempError();
        NetworkClient tcp;
        if (!tcp.connect(target.ip, target.info.port, 4000)) return txt::RetryDiscovery();
        Connection conn(tcp);
        if (!conn.start(identity, self.https, &target.info)) return txt::WrongPeer();
        Message response(conn);
        if (!post(conn, host, string(api)+"prepare-upload", bodyLength(json)) ||
            !sendBody(conn,json) || !response.headers(true, 60000)) return txt::RequestFailed();
        if (response.status != 200) return errorLabel(response.status);
        json.reset();
        if (!readTicket(response, batch)) return batch.files.good() ? txt::NoPermission() : txt::TempError();
    }
    // 对方可以仅接受部分文件。进度条以获准的文件为准，结果按原始清单汇总。
    ui::Progress progress{0, batch.accepted, 0, batch.acceptedBytes};
    ui::beginProgress(txt::Sending(), progress);
    for (size_t i=0; i<count; ++i) {
        Item file;
        if (!batch.files.read(i,file)) {
            cancelRemote(identity, batch, target, host);
            return txt::TempError();
        }
        if (file.token.empty()) continue;
        auto reason = uploadFile(identity, batch, target, host, base, file, progress);
        if (!reason.empty()) {
            cancelRemote(identity, batch, target, host);
            if (count > 1) reason += "  " + counts(progress.completed, count);
            return reason;
        }
        ++progress.completed;
        progress.previous += file.size;
        ui::fileCompleted(progress);
    }
    if (count == 1) return txt::Sent() + label;
    string result = txt::Sent() + counts(batch.accepted, count);
    if (batch.accepted < count) result += txt::Remains() + std::to_string(count-batch.accepted);
    return result;
}
}  // namespace ls
