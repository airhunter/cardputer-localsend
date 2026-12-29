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
    Offer offer;
    Ticket ticket;
    IPAddress source;
    uint32_t acceptedAt = 0;
    // 主页显示的接收状态或最近一次操作结果。
    string event;

    /// 已有令牌表示用户已同意接收，正在等待发送方上传。
    bool pending() const { return !ticket.token.empty(); }
    /// 撤销许可、清空申请信息，并将原因显示在主页上。
    void reset(const string& reason);
    /// 回收已批准但超过等待时限仍未开始上传的会话。
    void expire();
    /// 仅在文件保存成功后通知设备列表，未确认的申请和失败的上传不产生记录。
    void handle(Message& request, Connection& stream, IPAddress ip,
                void (*onSaved)(const Peer&, IPAddress));
};

/// 发送 TF 卡上的单个文件。等待对方确认和传输结果后，返回适合在主页显示的提示。
string sendFile(Identity& identity, const Peer& self, const Device& target, const string& path);
}  // namespace ls
