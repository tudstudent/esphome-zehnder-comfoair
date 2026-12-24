#pragma once
#include "rmi_read.h"

namespace zehnder_comfoair_q {
struct TimerTarget { uint8_t peer = 0, subunit = 0, index = 0; };
struct TimerArguments {
    bool enabled = false;
    uint32_t start_delay = 0, duration = 0;
    uint8_t value = 0;
    static TimerArguments enable(uint8_t value, uint32_t duration = 1, uint32_t start_delay = 0) {
        return {true, start_delay, duration, value};
    }
    static TimerArguments disable() { return {}; }
};
// Declared general ACTION WIRE domains, not constructor caller-index transforms.
inline constexpr uint8_t TIMER_INDEX_MAX[] = {11,1,1,1,1,1,1,1,2,1};
inline constexpr uint8_t TIMER_VALUE_MAX[] = {3,2,2,1,1,1,1,1,1,3};
inline bool timer_target_valid(const TimerTarget &target) {
    return target.peer >= 1 && target.peer <= 63 && target.subunit >= 1 && target.subunit <= 10 &&
        target.index >= 1 && target.index <= TIMER_INDEX_MAX[target.subunit - 1];
}
inline bool timer_arguments_valid(const TimerTarget &target, const TimerArguments &args) {
    return timer_target_valid(target) && (args.enabled ? args.value <= TIMER_VALUE_MAX[target.subunit - 1] :
        args.start_delay == 0 && args.duration == 0 && args.value == 0);
}
inline RmiCodecStatus encode_rmi_timer(const TimerTarget &target, const TimerArguments &args,
                                      uint8_t *output, std::size_t capacity, std::size_t &written) {
    written = 0;
    if (!output || !timer_arguments_valid(target, args)) return RmiCodecStatus::INVALID;
    const std::size_t length = args.enabled ? 13 : 4;
    if (capacity < length) return RmiCodecStatus::TOO_LARGE;
    output[0] = args.enabled ? 0x84 : 0x85; output[1] = 0x15;
    output[2] = target.subunit; output[3] = target.index;
    if (args.enabled) {
        for (unsigned i = 0; i < 4; ++i) {
            output[4 + i] = uint8_t(args.start_delay >> (8 * i));
            output[8 + i] = uint8_t(args.duration >> (8 * i));
        }
        output[12] = args.value;
    }
    written = length; return RmiCodecStatus::OK;
}
}
