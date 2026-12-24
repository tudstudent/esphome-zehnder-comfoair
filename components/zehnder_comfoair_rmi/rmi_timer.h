#pragma once
#include "rmi_read.h"

namespace zehnder_comfoair_q {
struct TimerTarget {
    uint8_t peer = 0, subunit = 0, index = 0;
    bool operator==(const TimerTarget &other) const {
        return peer == other.peer && subunit == other.subunit && index == other.index;
    }
};
enum class TimerEvaluationIntent : uint8_t {
    NOT_AUTHORIZED = 0, ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY = 1
};
inline bool timer_evaluation_intent_valid(TimerEvaluationIntent intent) {
    return intent == TimerEvaluationIntent::ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY;
}
struct RmiTimerEvaluationReply {
    uint8_t raw_byte = 0, value_byte = 0;
    std::array<uint32_t, 3> raw_words{};
};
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
inline RmiCodecStatus encode_rmi_timer_evaluation(const TimerTarget &target, uint8_t *output,
                                                 std::size_t capacity, std::size_t &written) {
    written = 0;
    if (!output || !timer_target_valid(target)) return RmiCodecStatus::INVALID;
    if (capacity < 4) return RmiCodecStatus::TOO_LARGE;
    output[0] = 0x83; output[1] = 0x15; output[2] = target.subunit; output[3] = target.index;
    written = 4;
    return RmiCodecStatus::OK;
}
inline RmiCodecStatus decode_rmi_timer_evaluation_reply(const uint8_t *payload, std::size_t length,
                                                       RmiTimerEvaluationReply &out) {
    if (!payload || length != 14) return RmiCodecStatus::INVALID;
    RmiTimerEvaluationReply next;
    next.raw_byte = payload[0]; next.value_byte = payload[13];
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t j = 0; j < 4; ++j)
            next.raw_words[i] |= uint32_t(payload[1 + i * 4 + j]) << (j * 8);
    out = next;
    return RmiCodecStatus::OK;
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
