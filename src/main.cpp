// 程序入口。先读文件末尾的 setup() 和 loop()，再按操作追到设备发现、请求处理或按键分支。

#include <Arduino.h>
#include <WiFi.h>
#include <NetworkServer.h>
#include <NetworkUdp.h>
#include <algorithm>
#include <inttypes.h>
#include <strings.h>
#include "discovery.h"
#include "setup.h"
#include "transfer.h"
#include "ui.h"
#include "i18n.h"

// 握手、文件系统操作和收发缓冲区都要用到栈空间，将 Arduino 主任务的栈扩大到 24 KiB。
SET_LOOP_TASK_STACK_SIZE(24 * 1024);

namespace {
using namespace ls;
// 固件版本由 PlatformIO 注入，独立于对外通告的 LocalSend 协议版本。
constexpr char buildLabel[] = "Build " LS_BUILD;
constexpr char firmwareLabel[] = "v" LS_VERSION "  Build " LS_BUILD;

// UDP 组播用于发现设备，TCP 用于收发请求。两者共用端口号 53317。
const IPAddress group(224, 0, 0, 167);
NetworkServer server(port, 3);
NetworkUDP udp;
Identity identity;
Peer self;
Receiver receiver;
std::vector<Device> peers;
// 主页内容变化时才重绘，避免每轮循环都清屏。
bool dirty = true;
bool offline = false;
uint32_t lastAnnouncement = 0;
DiscoveryWindow window;
wifi_ps_type_t previousSleep = WIFI_PS_NONE;

// 仅在本机主动发出通告、等待快速回应期间关闭 Wi-Fi 省电。保留用户原先的模式。
void restoreSleep() {
    if (previousSleep != WIFI_PS_NONE && WiFi.setSleep(previousSleep)) previousSleep = WIFI_PS_NONE;
}

void home() {
    ui::home(self.alias, WiFi.localIP().toString().c_str(),
             peers.size(), receiver.event, self.https, receiver.pending(), buildLabel);
    dirty = false;
}

// 主动寻找设备时请求回应。答复别人的发现消息时关闭此标志，避免相互反复应答。
bool announce(bool requestResponse) {
    string info = describe(self, requestResponse);
    bool sent = false;
    if (requestResponse && self.https && previousSleep == WIFI_PS_NONE) {
        auto mode = WiFi.getSleep();
        if (mode != WIFI_PS_NONE && WiFi.setSleep(false)) previousSleep = mode;
    }
    if (!info.empty() && udp.beginPacket(group, port)) {
        sent = udp.write(reinterpret_cast<const uint8_t*>(info.data()), info.size()) == info.size()
               && udp.endPacket();
    }
    lastAnnouncement = millis();
    if (requestResponse) {
        if (sent && self.https) window.begin(lastAnnouncement);
        else { window.stop(); restoreSleep(); }
    }
    return sent;
}

// 按指纹识别同一设备，允许它更换 IP。列表只保留与本机传输模式相同的其他设备。
void remember(const Peer& peer, IPAddress ip) {
    if (peer.https != self.https || peer.fingerprint == self.fingerprint || ip == WiFi.localIP()) return;
    for (auto& device : peers) {
        if (device.info.fingerprint == peer.fingerprint) {
            device = {peer, ip, millis()};
            return;
        }
    }
    // 最多保存 12 台设备。列表已满时替换最久未出现的一台，让新连接的设备也能入列。
    const uint32_t now = millis();
    if (peers.size() == 12) {
        auto oldest = std::max_element(peers.begin(), peers.end(), [now](const Device& a, const Device& b) {
            return now-a.seen < now-b.seen;
        });
        *oldest = {peer, ip, now};
    } else peers.push_back({peer, ip, now});
    Serial.printf("LocalSend peer: %s:%u\n", ip.toString().c_str(), unsigned(peer.port));
    dirty = true;
}

void discovery() {
    // 两分钟没有消息就移除设备。等待上传期间暂停周期广播，仍可处理收到的组播包。
    if (std::erase_if(peers, [](const Device& d) { return millis()-d.seen > 120000; })) dirty = true;
    if (!receiver.pending() && millis()-lastAnnouncement > 30000) announce(true);
    int n = udp.parsePacket();
    if (n <= 0) return;
    if (n > 1400) { udp.clear(); return; }
    string bytes(n, '\0');
    auto ip = udp.remoteIP();
    if (udp.read(bytes.data(), n) != n || ip == WiFi.localIP()) return;
    Peer peer;
    bool announced;
    if (!readPeer(bytes, peer, announced) || peer.fingerprint == self.fingerprint) return;
    remember(peer, ip);
    // 短时间内收到多台设备的通告时，至多每 500 毫秒回复一次组播。
    if (announced && millis()-lastAnnouncement > 500) announce(false);
}

// 电脑的注册请求可能在 TLS 握手完成前就超时。仅接受本轮通告后主动连来的同网段单播地址。
void noteDisconnect(const Connection& stream, IPAddress ip, uint32_t acceptedAt) {
    if (!self.https || receiver.pending() || !stream.interrupted() || ip.type() != IPv4) return;
    const uint32_t mask = WiFi.subnetMask(), local = WiFi.localIP(), addr = ip;
    if (!mask || ip[0] == 0 || ip[0] == 127 || ip[0] >= 224 || addr == local ||
        (addr & mask) != (local & mask) || addr == (local & mask) || ip == WiFi.broadcastIP()) return;
    if (window.interrupted(acceptedAt, addr, stream.fingerprint())) {
        Serial.printf("Discovery: %s closed after %lu ms, queued HTTPS query\n",
                      ip.toString().c_str(), millis() - acceptedAt);
    }
}

// 原连接释放后才发起 HTTPS 查询，避免同时占用两套 TLS 内存。只查询来源 IP 的 LocalSend 端口。
void recoverDiscovery() {
    if (receiver.pending() || !self.https) return;
    const auto* candidate = window.take(millis());
    if (!candidate) return;
    IPAddress ip(candidate->address);
    for (const auto& device : peers) {
        if (device.ip == ip && millis() - device.seen < 45000 &&
            (candidate->fingerprint.empty() || device.info.fingerprint == candidate->fingerprint)) return;
    }
    const uint32_t start = millis();
    NetworkClient tcp;
    if (!tcp.connect(ip, port, 600)) {
        Serial.println("Discovery: HTTPS callback unavailable");
        return;
    }
    tcp.setNoDelay(true);
    Connection stream(tcp);
    Peer peer;
    string host = string(ip.toString().c_str()) + ":" + std::to_string(port);
    bool ok = stream.queryInfo(identity, true, host, peer, candidate->fingerprint, 1800)
              && peer.fingerprint != self.fingerprint;
    Serial.printf("Discovery: %s HTTPS query %s in %lu ms\n",
                  host.c_str(), ok ? "verified" : "failed", millis() - start);
    if (ok) remember(peer, ip);
}

// 每条连接处理一次请求。设备查询和注册在这里完成，文件申请、上传和取消交给 Receiver。
void acceptRequest(NetworkClient& socket) {
    const auto ip = socket.remoteIP();
    const uint32_t acceptedAt = millis();
    Connection stream(socket);
    if (!stream.start(identity, self.https)) {
        noteDisconnect(stream, ip, acceptedAt);
        return;
    }
    Message request(stream);
    if (!request.headers()) {
        noteDisconnect(stream, ip, acceptedAt);
        if (!stream.interrupted()) reply(stream, 400);
        return;
    }
    if (request.method == "GET" && request.path == string(api)+"info") {
        reply(stream, 200, describe(self));
    } else if (request.method == "POST" && request.path == string(api)+"register") {
        string json;
        Peer peer;
        bool flag;
        if (!request.json(json) || !readPeer(json, peer, flag)) {
            if (stream.interrupted()) noteDisconnect(stream, ip, acceptedAt);
            else reply(stream, 400);
            return;
        }
        // HTTPS 注册时，核对 JSON 中声明的指纹与本次握手拿到的证书指纹。
        if (self.https && strcasecmp(peer.fingerprint.c_str(), stream.fingerprint().c_str())) {
            reply(stream, 403);
            return;
        }
        remember(peer, ip);
        Serial.printf("Discovery: %s registered in %lu ms\n", ip.toString().c_str(), millis() - acceptedAt);
        reply(stream, 200, describe(self));
    } else {
        restoreSleep();
        receiver.handle(request, stream, ip, remember);
        dirty = true;
    }
}

// 选择网络时保留现有服务。原连接仍在时，取消操作只需要重绘主页。
void connect(bool saved) {
    window.stop();
    restoreSleep();
    const auto result = connectWifi(saved);
    dirty = true;
    if (result == WifiResult::Unchanged) return;
    if (server) server.end();
    udp.stop();
    peers.clear();
    receiver.reset("");
    offline = result == WifiResult::Offline;
    if (offline) {
        ui::offline(firmwareLabel);
        return;
    }
    ui::screen("LocalSend", {txt::InitCert()}, "Cardputer ADV");
    if (!identity.begin()) {
        ui::screen(txt::CertFailure(), {txt::CheckNvs()}, txt::Reboot(), true);
        while (true) delay(1000);
    }
    // 同一次开机中切换 Wi-Fi 时沿用当前名称，即使上次 NVS 写入失败也不重新抽取。
    if (self.alias.empty()) self.alias = deviceAlias();
    // 明文模式只在本次连接期间有效，每次联网都恢复 HTTPS。
    self.https = true;
    self.fingerprint = identity.fingerprint;
    // 立即发出握手和注册的小报文，避免等前一段 TCP 数据被确认后才发送。
    server.setNoDelay(true);
    server.begin();
    if (!server) {
        ui::screen(txt::PortFailure(), {"TCP 53317"}, txt::Reboot(), true);
        while (true) delay(1000);
    }
    // 组播失败只影响自动发现，TCP 服务仍可通过 IP 地址访问。
    if (!udp.beginMulticast(group, port)) receiver.event = txt::NoMulticast();
    else if (!announce(true)) receiver.event = txt::RetryAnnouncement();
    Serial.printf("Ready: %s, %s:53317, free heap %" PRIu32 "\n", self.alias.c_str(),
                  WiFi.localIP().toString().c_str(), ESP.getFreeHeap());
    dirty = true;
}

// 只查询用户输入的单个地址。取回名称和指纹后，实际发送仍需用户确认。
bool manualTarget(Device& target) {
    string address = ui::enterAddress(port);
    if (address.empty()) return false;
    IPAddress ip;
    if (!ip.fromString(address.c_str()) || ip == WiFi.localIP() || ip[0] == 0 ||
        ip[0] == 127 || ip[0] >= 224 || ip == WiFi.broadcastIP()) {
        ui::notice(txt::InvalidAddress(), {txt::EnterAddress()}, true);
        return false;
    }
    ui::screen(txt::Contacting(), {address}, self.https ? "HTTPS" : txt::HttpPlain(), !self.https);
    NetworkClient tcp;
    if (!tcp.connect(ip, port, 4000)) {
        ui::notice(txt::ConnectFailed(), {txt::CheckAddress(), txt::CheckApp()}, true);
        return false;
    }
    tcp.setNoDelay(true);
    Connection stream(tcp);
    Peer peer;
    if (!stream.queryInfo(identity, self.https, address+":"+std::to_string(port), peer) ||
        peer.fingerprint == self.fingerprint) {
        ui::notice(txt::UnknownDevice(), {txt::VerifyPeer()}, true);
        return false;
    }
    remember(peer, ip);
    target = {peer, ip, millis()};
    return true;
}

void action(char k) {
    if (!k) return;
    dirty = true;
    // 等待上传时只允许按 X 取消，避免其他操作覆盖传输页。
    if (receiver.pending()) {
        if (k == 'x' || k == 'X') receiver.reset(txt::Cancelled());
        return;
    }
    switch (k) {
    case 'v':
    case 'V':
        // 只替换状态行，查看版本时仍可发现设备和接收文件。
        if (receiver.event == firmwareLabel) receiver.event.clear();
        else receiver.event = firmwareLabel;
        break;
    case 'l':
    case 'L':
        switchLanguage();
        // 旧事件已经按上一次的语言生成，切换后恢复当前语言的待机提示。
        receiver.event.clear();
        break;
    case 'w': connect(false); break;
    case 'n':
    case 'N':
        restoreSleep();
        if (changeAlias(self.alias, self.fingerprint, self.https)) {
            receiver.event = announce(true) ? txt::Renamed() : txt::RetryRename();
        }
        break;
    case 'h':
        restoreSleep();
        if (self.https && !ui::confirm(txt::SwitchToHttp(),
                {txt::NoEncryption(), txt::TrustedNetwork(), txt::RestoreHttps()},
                txt::SwitchMode(), txt::Cancel(), true)) break;
        self.https = !self.https;
        // HTTP 没有证书，改用临时标识。切换模式后需要重新发现可互传的设备。
        self.fingerprint = self.https ? identity.fingerprint : randomId();
        peers.clear();
        receiver.reset("");
        announce(true);
        break;
    case 'r':
        receiver.event = announce(true) ? txt::Announced() : txt::RetryAnnouncement();
        break;
    case 's': {
        restoreSleep();
        // 即使组播不可用，仍可以通过菜单最后一项指定收件设备。
        std::vector<string> names;
        for (auto& d : peers) names.push_back(d.info.alias + "  " + d.ip.toString().c_str());
        names.push_back(txt::EnterIp());
        int i = ui::choose(txt::SendTo(), names);
        if (i < 0) break;
        Device target;
        if (size_t(i) == peers.size()) {
            if (!manualTarget(target)) break;
        } else target = peers[i];
        string base;
        PathList selection;
        if (selectFiles(base, selection)) receiver.event = sendFiles(identity, self, target, base, selection);
        break;
    }
    }
}
}  // namespace

// Arduino 上电后先执行一次 setup()。TF 卡就绪后才联网，确保有接收文件的目录。
void setup() {
    Serial.begin(115200);
    Serial.printf("LocalSend %s\n", firmwareLabel);
    ui::begin();
    initLanguage();
    if (!mountCard()) {
        ui::screen(txt::CardFailure(), {txt::CheckCard(), txt::WritableInbox()},
                   txt::Reinsert(), true);
        while (true) delay(1000);
    }
    connect(true);
}

// Arduino 反复调用 loop()。菜单和文件收发都在这个任务里同步执行，返回后才受理下一个请求。
void loop() {
    // 主动取消配网时留在离线主页，避免下一轮循环立即又弹出网络列表。
    if (offline) {
        char k = ui::key();
        if (k == 'w') connect(false);
        else if (k == 'l' || k == 'L') {
            switchLanguage();
            ui::offline(firmwareLabel);
        }
        delay(10);
        return;
    }
    if (WiFi.status() != WL_CONNECTED) {
        connect(true);
        return;
    }
    if (receiver.pending()) {
        receiver.expire();
        if (!receiver.pending()) dirty = true;
    }
    discovery();
    if (!window.listening(millis())) restoreSleep();
    // 每个文件都用独立请求上传。保留待刷新的主页状态，整批结束后再绘制。
    if (dirty && !receiver.receivingBatch()) home();
    // 优先处理已经到达的连接，空闲时再读取主页按键。
    NetworkClient incoming = server.accept();
    if (incoming) {
        acceptRequest(incoming);
        incoming.stop();
    } else {
        char k = ui::key();
        if (k) action(k);
        else recoverDiscovery();
    }
    delay(5);
}
