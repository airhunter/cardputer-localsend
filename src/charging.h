#pragma once

#include <cstdint>

namespace ui {
// Cardputer ADV 不能直接读取充电状态。闪电只提示电压上升，不能用来判断充电器是否正常。
class ChargeHint {
public:
    // 每 5 秒采样一次。满电或读数无效时传 0，长时间未采样也要重新建立基准。
    constexpr bool update(int mv, uint32_t now) {
        if (mv <= 0 || previous <= 0 || now - sampledAt > 30000) {
            lit = false;
            reference = mv;
        } else if (!lit) {
            // 基准下降和升压确认都要求连续两次读数，避免单次波动点亮闪电。
            if (mv < reference && previous < reference) {
                reference = mv > previous ? mv : previous;
            }
            if (mv >= reference + 30 && previous >= reference + 30) {
                lit = true;
                reference = mv;
                lastRise = now;
            }
        } else if (mv <= reference - 40 || now - lastRise >= 120000) {
            // 拔线后电压通常会回落。若一直没有继续上升，也不保留旧提示。
            lit = false;
            reference = mv;
        } else if (mv >= reference + 10) {
            reference = mv;
            lastRise = now;
        }
        previous = mv;
        sampledAt = now;
        return lit;
    }

private:
    int previous = 0, reference = 0;
    uint32_t sampledAt = 0, lastRise = 0;
    bool lit = false;
};
}  // namespace ui
