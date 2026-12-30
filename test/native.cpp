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

// 小报文可以留在内存中逐字节分片，压力测试则直接从临时文件读，避免测试自身占满堆。
static string render(const Batch& batch, bool offer = true) {
    Scratch body;
    Memory wire;
    assert(offer ? prepare(batch,body) : acceptFiles(batch,body));
    assert(sendBody(wire,body));
    return wire.bytes;
}

static bool fromWire(const string& data, Batch& batch, bool offer = true) {
    Memory wire;
    wire.packet = 1;
    if (!post(wire,"host","/",data.size()) || !wire.send(data)) return false;
    Message message(wire);
    return message.headers() && (offer ? readOffer(message,batch) : readTicket(message,batch));
}

static Item at(const Batch& batch, size_t index) {
    Item file;
    assert(batch.files.read(index,file));
    return file;
}

static string uploadQuery(const Batch& batch, size_t index) {
    auto path = batch.uploadPath(at(batch,index));
    return path.substr(path.find('?')+1);
}

struct Spool : Channel {
    FILE* input;
    string header;
    explicit Spool(Scratch& body) : input(body.get()) {
        header = "HTTP/1.1 200 OK\r\nContent-Length: "+std::to_string(bodyLength(body))+"\r\n\r\n";
        assert(!fseek(input,0,SEEK_SET));
    }
    int read(void* data, size_t size, unsigned) override {
        if (header.empty()) return int(fread(data,1,std::min<size_t>(size,127),input));
        size_t n = std::min(header.size(),size);
        memcpy(data,header.data(),n);
        header.erase(0,n);
        return int(n);
    }
    bool write(const void*, size_t) override { return false; }
};

static void streamBatch(const Batch& from, Batch& to, bool offer) {
    Scratch body;
    assert(offer ? prepare(from,body) : acceptFiles(from,body));
    assert(bodyLength(body) > (offer ? 16384 : 8192));
    Spool wire(body);
    Message msg(wire);
    assert(msg.headers(true));
    assert(offer ? readOffer(msg,to) : readTicket(msg,to));
}

// 超过旧的文件数、消息大小和 32 位累计字节边界。反序消费全部许可并检查重放。
static void testLargeBatch() {
    constexpr size_t count = 128;
    Batch sender, receiver;
    sender.sender = {"PC",string(64,'A')};
    for (size_t i=0; i<count; ++i) {
        auto id = string(32,'f') + std::to_string(i);
        assert(sender.files.append({id,"folder/"+string(120,'x')+id+".jpg",maxFile,string(64,'A'),{}}));
    }
    streamBatch(sender,receiver,true);
    assert(receiver.files.total()==uint64_t(count)*maxFile && receiver.files.size()==count);
    receiver.session="session";
    for (size_t i=0; i<count; ++i)
        assert(receiver.files.setToken(i,string(40,'t')+std::to_string(i)));
    streamBatch(receiver,sender,false);
    assert(sender.accepted==count && sender.acceptedBytes==receiver.files.total());
    Item file;
    for (size_t i=count; i>0; --i) {
        auto query = uploadQuery(sender,i-1);
        assert(receiver.take(query,file) && file.name==at(sender,i-1).name);
        assert(!receiver.take(query,file));
    }
    assert(receiver.files.good());
}

// 在同一段测试中轮流扮演发送方和接收方，验证从申请、取得许可到上传正文的完整报文流程。
void transfer(size_t packet) {
    Peer computer{"LocalSend PC", string(64, 'A')};
    Batch source;
    source.sender = computer;
    assert(source.files.append({"A+1 /?", "测试 01.bin", 16385}));
    Memory wire;
    wire.packet = packet;
    // 第一步发送文件信息，检查包含中文和空格的文件名能否原样解析。
    auto body = render(source);
    assert(post(wire, "192.168.1.2:53317", string(api)+"prepare-upload", body.size()));
    assert(wire.send(body));
    Message prepareRequest(wire);
    Batch dest;
    assert(prepareRequest.headers() && prepareRequest.method=="POST" && readOffer(prepareRequest,dest));
    auto first = at(dest,0);
    assert(dest.sender.alias==computer.alias && first.size==16385 && first.name=="测试 01.bin");
    // 第二步返回上传许可。特意使用 URL 中有特殊含义的字符，检验后续编码和解码。
    dest.session="S/1";
    assert(dest.files.setToken(0,"a+b %?&="));
    assert(reply(wire, 200, render(dest,false)));
    Message response(wire);
    assert(response.headers(true) && response.status == 200 && readTicket(response,source));

    // 第三步上传包含零字节的二进制内容，长度比 16 KiB 多一字节，覆盖最后一块不满的情况。
    string data;
    for (uint32_t i = 0; i < first.size; ++i) data += char(i);
    assert(post(wire, "192.168.1.2:53317", source.uploadPath(at(source,0)), data.size(), true));
    assert(wire.send(data));
    Message upload(wire);
    assert(upload.headers() && upload.path == string(api)+"upload");
    Item file;
    // 重复令牌、错误文件 ID、截断的查询参数都不能通过许可检查。
    assert(!dest.take(upload.query + "&token=extra",file));
    assert(!dest.take(upload.query + "&fileId=incorrect",file));
    assert(!dest.take(upload.query.substr(0, upload.query.size()-1),file));
    assert(dest.take(upload.query,file) && !dest.take(upload.query,file));
    string stored;
    assert(upload.body(first.size, [&](const char* buf, size_t n) { stored.append(buf,n); return true; }));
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

// 以桌面端相同的相对路径表示文件夹。覆盖乱序、部分同意、重放和路径边界。
void testBatches() {
    Batch sender, receiver;
    sender.sender = {"PC",string(64,'A')};
    assert(sender.files.append({"a","照片/2026/六月.jpg",100}));
    assert(sender.files.append({"b","照片/备份/六月.jpg",0}));
    assert(sender.files.append({"c","报告.pdf",1024}));
    assert(fromWire(render(sender),receiver));
    assert(receiver.files.size()==3 && receiver.files.total()==1124);
    assert(at(receiver,1).name=="照片/备份/六月.jpg");
    receiver.session="S/1";
    assert(receiver.files.setToken(0,"first") && receiver.files.setToken(2,"third+id"));
    assert(fromWire(render(receiver,false),sender,false));
    assert(sender.accepted==2 && sender.acceptedBytes==1124 && at(sender,1).token.empty());
    assert(sender.cancelPath()==string(api)+"cancel?sessionId=S%2F1");
    Item item;
    assert(!receiver.take(uploadQuery(sender,1),item));
    auto wrong = at(sender,0);
    wrong.token = at(sender,2).token;
    const auto bad = sender.uploadPath(wrong);
    assert(!receiver.take(bad.substr(bad.find('?')+1),item));
    assert(receiver.take(uploadQuery(sender,2),item) && item.id=="c");
    assert(!receiver.take(uploadQuery(sender,2),item));
    assert(receiver.take(uploadQuery(sender,0),item) && item.id=="a");
    for (const char* reply : {R"({"sessionId":"s","files":{}})", R"({"sessionId":"s","files":{"x":"extra"}})",
                              R"({"sessionId":"s","files":{"a":"t","a":"t2"}})", R"({"sessionId":"s","files":{"a":null}})"}) {
        assert(sender.files.setToken(0,""));
        assert(!fromWire(reply,sender,false));
    }

    for (const char* path : {"/abs","C:/win","a/../b","a/./b","a//b","a/.file","a/","a\\b","a/b. ",
                             "a/\xc0\xaf", "a/\xed\xa0\x80", "a/b/c/d/e/f/g/h/i/j"})
        assert(!validPath(path));
    assert(validPath("a/b/c/d/e/f/g/h/i") && !validPath(string(181,'x')));
    assert(!validPath(string(110,'a')+"/"+string(110,'b')));
    auto offer = [&](const string& entries) {
        return "{\"files\":{"+entries+"},\"info\":"+describe(sender.sender)+"}";
    };
    const string first=R"("a":{"id":"a","fileName":"One/Two","size":0})";
    assert(fromWire(offer(first),receiver) && at(receiver,0).size==0);
    // 清单也允许分块传输，一次只收到一个字节时仍要识别完整字段。
    Memory chunks;
    chunks.packet = 1;
    chunks.bytes = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    for (char c : offer(first)) chunks.bytes += string("1\r\n")+c+"\r\n";
    chunks.bytes += "0\r\n\r\n";
    Message chunked(chunks);
    assert(chunked.headers() && readOffer(chunked,receiver) && at(receiver,0).name=="One/Two");
    Memory tooBig;
    assert(post(tooBig,"host","/",maxManifest+1));
    Message oversized(tooBig);
    assert(oversized.headers() && !readOffer(oversized,receiver));
    for (const char* second : {R"("a":{"id":"a","fileName":"other","size":0})",
                               R"("b":{"id":"b","fileName":"one/TWO","size":0})",
                               R"("b":{"id":"b","fileName":"one","size":0})",
                               R"("b":{"id":"b","fileName":"one/two/sub","size":0})",
                               R"("b":{"id":"b","fileName":"../file","size":0})",
                               R"("b":{"id":"b","fileName":"file","size":2147483648})",
                               R"("b":{"id":"b","fileName":"file","size":1.5})",
                               R"("b":{})",""})
        assert(!fromWire(offer(first+","+second),receiver));
    assert(!fromWire(offer(""),receiver));
    assert(!fromWire(offer(first)+"x",receiver));
    assert(!fromWire(offer(first+",\"b\":{\"id\":\"b\",\"fileName\":\"x\\u0000.txt\",\"size\":1}"),receiver));
    assert(!fromWire(offer(first).substr(0,50),receiver));
    assert(fromWire(offer(R"("x":{"id":"x","fileName":"\u4e2d,a.txt","size":0,"extra":[{"k":"\"}"}]})"),receiver));
    assert(at(receiver,0).name=="中,a.txt");
    Scratch body;
    sender.files.clear();
    assert(!prepare(sender,body));
    PathList paths;
    for (int i=0; i<65; ++i) assert(paths.add(std::to_string(i)));
    string name;
    assert(paths.erase(32) && paths.size()==64 && paths.slots()==65);
    assert(paths.read(32,name) && name.empty() && paths.read(64,name) && name=="64");
    paths.clear();
    assert(!paths.size() && !paths.slots());
}

int main() {
    testBatches();
    testLargeBatch();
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
