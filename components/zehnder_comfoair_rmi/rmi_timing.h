#pragma once
#include <cstdint>

namespace zehnder_comfoair_q {
// Only the established duration is supported. No silent timeout/retention split.
inline constexpr uint32_t READ_TIMEOUT_MS = 1000;
constexpr bool read_timeout_supported(uint32_t duration) { return duration == READ_TIMEOUT_MS; }
}
