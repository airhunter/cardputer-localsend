// 只需编译此文件，所有场景都会在编译期验证，不需要连接开发板。
#include "charging.h"

namespace {
constexpr bool spikeAndRecovery() {
    ui::ChargeHint hint;
    return !hint.update(3700, 0) && !hint.update(3830, 5000) &&
           !hint.update(3700, 10000) && !hint.update(3560, 15000) &&
           !hint.update(3705, 20000) && !hint.update(3700, 25000);
}

constexpr bool riseAndDrop() {
    ui::ChargeHint hint;
    return !hint.update(3700, 0) && !hint.update(3710, 5000) &&
           !hint.update(3730, 10000) && hint.update(3735, 15000) &&
           hint.update(3750, 20000) && hint.update(3740, 25000) &&
           !hint.update(3700, 30000);
}

constexpr bool reset() {
    ui::ChargeHint hint;
    return !hint.update(3700, 0) && !hint.update(3850, 5000) && hint.update(3850, 10000) &&
           !hint.update(0, 15000) && !hint.update(3900, 20000) &&
           !hint.update(3950, 25000) && !hint.update(3950, 90000);
}

// 计时跨过 millis() 回绕点，长时间电压不变的情况下提示应在两分钟后消失。
constexpr bool plateau() {
    ui::ChargeHint hint;
    constexpr uint32_t start = UINT32_MAX - 20000;
    if (hint.update(3800, start) || hint.update(3900, start + 5000)) return false;
    for (uint32_t t = 10000; t < 130000; t += 5000) {
        if (!hint.update(3900, start + t)) return false;
    }
    return !hint.update(3900, start + 130000);
}

static_assert(spikeAndRecovery());
static_assert(riseAndDrop());
static_assert(reset());
static_assert(plateau());
}  // namespace
