#pragma once
#include "transport.h"
#include <IPAddress.h>

namespace ls {
/// 附近设备的记录。ip 来自收到数据的连接，seen 是本机最后一次见到它时的 millis()。
struct Device {
    Peer info;
    IPAddress ip;
    uint32_t seen = 0;
};

/// 保存一次接收申请的状态，让后续连接能找到用户刚刚批准的文件。
struct Receiver {
    Batch batch;
    size_t saved = 0;
    uint64_t savedBytes = 0;
    IPAddress source;
    uint32_t acceptedAt = 0;
    // 主页显示的接收状态或最近一次操作结果。
    string event;

    /// 已有令牌表示用户已同意接收，正在等待发送方上传。
    bool pending() const { return !batch.session.empty(); }
    /// 一个批次会跨越多条上传连接。等待首个或下一个文件时仍保留传输页。
    bool receivingBatch() const { return pending() && batch.files.size() > 1; }
    /// 撤销许可、清空申请信息，并将原因显示在主页上。
    void reset(const string& reason);
    /// 回收已批准但超过等待时限仍未开始上传的会话。
    void expire();
    /// 仅在文件保存成功后通知设备列表，未确认的申请和失败的上传不产生记录。
    void handle(Message& request, Connection& stream, IPAddress ip,
                void (*onSaved)(const Peer&, IPAddress));
};

/// 一次申请，按对方实际许可逐个发文件。
string sendFiles(Identity& identity, const Peer& self, const Device& target,
                 const string& base, PathList& names);
}  // namespace ls
