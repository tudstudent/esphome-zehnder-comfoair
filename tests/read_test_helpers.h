#pragma once

#include <cstdint>

// Test-only expected reply identifier builder for exercising the RMI read path.
// It mirrors the wire fields (base/sequence/counter preserved, request cleared,
// source/destination swapped) without adding an unused production helper to the
// shared P2 codec. Error/multi bits are supplied by the test frame.
namespace zehnder_read_test {
inline uint32_t response_id(uint32_t request_id) {
    const uint32_t preserved =
        request_id & ~(uint32_t(0x3F) | (uint32_t(0x3F) << 6) | (uint32_t(1) << 14) |
                       (uint32_t(1) << 15) | (uint32_t(1) << 16));
    const uint32_t peer = (request_id >> 6) & 0x3F;
    const uint32_t own = request_id & 0x3F;
    return preserved | peer | (own << 6);
}
}  // namespace zehnder_read_test
