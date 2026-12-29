#pragma once

#include "protocol.h"
#include <array>

namespace ls {
// 每轮主动通告只处理短时间内实际连过来的设备。记录已处理的 IP，避免重复回查。
class DiscoveryWindow {
public:
    struct Candidate {
        uint32_t address = 0;
        string fingerprint;
    };

    void begin(uint32_t now) {
        started = now;
        open = true;
        used = next = 0;
    }

    void stop() { open = false; }
    bool listening(uint32_t now) const { return open && now - started < 2000; }

    // 收到连接的时间比握手结束时间更能说明它是否在回应本轮通告。
    bool interrupted(uint32_t acceptedAt, uint32_t address, const string& fingerprint) {
        if (!listening(acceptedAt) || !address || used == queue.size()) return false;
        for (size_t i = 0; i < used; ++i) if (queue[i].address == address) return false;
        queue[used++] = {address, fingerprint};
        return true;
    }

    // 传输或菜单可能占用主循环很久，过期的查询无需补做。无符号减法兼容 millis() 回绕。
    const Candidate* take(uint32_t now) {
        if (now - started >= 8000) stop();
        return open && next < used ? &queue[next++] : nullptr;
    }

private:
    std::array<Candidate, 4> queue{};
    size_t used = 0, next = 0;
    uint32_t started = 0;
    bool open = false;
};
}  // namespace ls
