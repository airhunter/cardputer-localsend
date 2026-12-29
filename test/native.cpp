// 无需开发板即可运行的协议和 HTTP 测试。部分操作写在 assert 内，编译测试时必须保留断言。
#include "protocol.h"
#include "http.h"
#include "discovery.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace ls;

// 用内存模拟连接。写入时追加字节，读取时最多取 packet 字节，模拟网络数据分多次到达。
struct Memory : Channel {
    string bytes;
    size_t pos = 0;
    size_t packet = 7;
    int read(void* data, size_t size, unsigned) override {
        auto n = std::min({packet, size, bytes.size() - pos});
        memcpy(data, bytes.data() + pos, n);
        pos += n;
        return int(n);
    }
    bool write(const void* data, size_t size) override {
        bytes.append(static_cast<const char*>(data), size);
        return true;
    }
};

// 在同一段测试中轮流扮演发送方和接收方，验证从申请、取得许可到上传正文的完整报文流程。
void transfer(size_t packet) {
    Peer computer{"LocalSend PC", string(64, 'A')};
    Offer source{computer, "A+1 /?", "测试 01.bin", "", 16385};
    Memory wire;
    wire.packet = packet;
    // 第一步发送文件信息，检查包含中文和空格的文件名能否原样解析。
    auto body = prepare(source);
    assert(post(wire, "192.168.1.2:53317", string(api)+"prepare-upload", body.size()));
    assert(wire.send(body));
    Message prepareRequest(wire);
    string json;
    assert(prepareRequest.headers() && prepareRequest.method == "POST" && prepareRequest.json(json));
    Offer dest;
    assert(readOffer(json, dest));
    assert(dest.sender.alias == computer.alias && dest.size == source.size && dest.name == source.name);
    // 第二步返回上传许可。特意使用 URL 中有特殊含义的字符，检验后续编码和解码。
    Ticket session{"S/1", "a+b %?&="};
    assert(reply(wire, 200, acceptFile(session, dest.id)));
    Message response(wire);
    Ticket auth;
    assert(response.headers(true) && response.status == 200 && response.json(json));
    assert(readTicket(json, source.id, auth));

    // 第三步上传包含零字节的二进制内容，长度比 16 KiB 多一字节，覆盖最后一块不满的情况。
    string data;
    for (uint32_t i = 0; i < source.size; ++i) data += char(i);
    assert(post(wire, "192.168.1.2:53317", auth.path(source.id), data.size(), true));
    assert(wire.send(data));
    Message upload(wire);
    assert(upload.headers() && upload.path == string(api)+"upload");
    assert(session.matches(upload.query, dest.id));
    // 重复令牌、错误文件 ID、截断的查询参数都不能通过许可检查。
    assert(!session.matches(upload.query + "&token=extra", dest.id));
    assert(!session.matches(upload.query, "incorrect"));
    assert(!session.matches(upload.query.substr(0, upload.query.size()-1), dest.id));
    string stored;
    assert(upload.body(dest.size, [&](const char* buf, size_t n) { stored.append(buf,n); return true; }));
    assert(stored == data);
}

void testDiscoveryWindow() {
    DiscoveryWindow window;
    const string fingerprint(64, 'A');
    // 未通告、超出响应期、重复连接都不能生成新的回查任务。
    assert(!window.interrupted(0, 1, {}));
    window.begin(100);
    assert(!window.interrupted(100, 0, {}));
    assert(window.interrupted(600, 1, fingerprint));
    assert(!window.interrupted(2100, 2, {}));
    auto* first = window.take(900);
    assert(first && first->address == 1 && first->fingerprint == fingerprint);
    assert(!window.interrupted(1000, 1, {}) && !window.take(1000));
    assert(window.interrupted(1100, 2, {}));
    assert(window.interrupted(1200, 3, {}));
    assert(window.interrupted(1300, 4, {}));
    assert(!window.interrupted(1400, 5, {}));
    assert(!window.take(8100));
    // 回绕前开启的发现窗口要能处理回绕后的请求。换网、中途切换模式和重新广播均清空待办。
    window.begin(UINT32_MAX - 99);
    assert(window.interrupted(400, 1, {}));
    auto* wrapped = window.take(450);
    assert(wrapped && wrapped->fingerprint.empty());
    assert(window.interrupted(500, 2, {}));
    window.stop();
    assert(!window.take(600) && !window.interrupted(601, 3, {}));
    window.begin(900);
    assert(window.interrupted(910, 4, {}));
    window.begin(950);
    assert(!window.take(951) && window.interrupted(1000, 4, {}));
}

int main() {
    testDiscoveryWindow();
    // 改变每次读取的上限。最小值为 1 时，连行末的回车和换行都会分两次读到。
    for (size_t n : {1, 7, 512, 4096}) transfer(n);
    Peer peer;
    bool announce;
    // 分别检查 HTTPS 和 HTTP 设备信息，再验证缺失字段、过深嵌套和过多元素会被拒绝。
    assert(readPeer(describe({"电脑", string(64,'e')}, true), peer, announce) && announce && peer.https);
    assert(readPeer(describe({"Phone", "random", 4444, false}), peer, announce) && !peer.https && peer.port == 4444);
    assert(!readPeer("{}", peer, announce));
    assert(!readPeer(string(100,'[')+string(100,']'), peer, announce));
    string many = describe({"PC", string(64,'a')});
    many.pop_back();
    many += ",\"extra\":[0";
    for (int i=0; i<200; ++i) many += ",0";
    assert(!readPeer(many+"]}", peer, announce));
    assert(!readPeer(describe({"PC", "invalid"}), peer, announce));
    // 桌面端 /info 可省略端口和协议，这项兼容不能影响组播和注册消息。
    const auto info = std::string(R"({"alias":"电脑","version":"2.1","fingerprint":")") +
                      string(64,'a') + R"(","download":false})";
    assert(readInfo(info, peer, port, true) && peer.port == port && peer.https &&
           peer.fingerprint == string(64,'A'));
    assert(!readPeer(info, peer, announce));
    assert(!readInfo(describe({"PC", string(64, 'b'), 9000}), peer, port, true));
    assert(!readInfo(describe({"PC", string(64, 'b'), port, false}), peer, port, true));
    assert(!readInfo("{}", peer, port, true));
    assert(readInfo(describe({"PC", "CaseSensitive", port, false}), peer, port, false) &&
           peer.fingerprint == "CaseSensitive");
    // 文件名不能跳出接收目录，也不能带控制字符或容易造成歧义的首尾字符。
    for (auto name : {"","..","../abc","a/b","..\\x","b:abc","/bad",".hidden","a.","bad ","a\nb"})
        assert(!validName(name));
    // 允许空文件，但拒绝超出大小限制、夹带路径或一次申请多个文件的情况。
    Offer o{{"PC", string(64,'A')}, "1", "hello.txt", "", 0};
    Offer decoded;
    assert(readOffer(prepare(o), decoded) && decoded.size == 0);
    o.size = maxFile+1;
    assert(!readOffer(prepare(o), decoded));
    o.size = 42;
    o.name = "../file";
    assert(!readOffer(prepare(o), decoded));
    o.name = "file";
    auto input = prepare(o);
    input.insert(input.find("\"files\":{")+9, "\"2\":{},");
    assert(!readOffer(input, decoded));
    // 头部本身有歧义时，在读取正文之前就应失败。
    for (auto item : {"Content-Length: -2","Content-Length: 1\r\nContent-Length: 2",
                      "Transfer-Encoding: gzip","Content-Length: 2\r\nTransfer-Encoding: chunked"}) {
        Memory io;
        io.bytes = string("POST / HTTP/1.1\r\n") + item + "\r\n\r\n";
        assert(!Message(io).headers());
    }
    // 头部合法仍可能收不到完整正文。分别模拟提前断开、超过接收上限和缺少分块结束标志。
    for (auto item : {"Content-Length: 9\r\n\r\nshort","Content-Length: 999999\r\n\r\n",
                      "Transfer-Encoding: chunked\r\n\r\n5\r\nshort\r\n"}) {
        Memory io;
        io.bytes = string("POST / HTTP/1.1\r\n") + item;
        Message m(io);
        string json;
        assert(m.headers() && !m.json(json));
    }
    // 正常分块响应把左右花括号分别传输，合并后应得到完整的空 JSON 对象。
    Memory io;
    io.bytes = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\n{\r\n1\r\n}\r\n0\r\n\r\n";
    Message m(io);
    string json;
    assert(m.headers(true) && m.json(json) && json == "{}");
    puts("PASS: discovery, prepare/upload, binary data, names, tokens, fragmented and malformed HTTP");
}
