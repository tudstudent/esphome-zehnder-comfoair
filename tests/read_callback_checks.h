#pragma once

#include <cstdint>

// Test-only callback observation state for the real ESPHome host read client.
namespace zehnder_read_test {
inline uint16_t callback_indices[16]{};
inline uint64_t callback_ids[16]{};
inline unsigned callback_count = 0;
inline uint64_t first_id = 0;
inline bool reentry_request_result = true;
inline bool reentry_cancel_result = true;
inline uint32_t timeout_start_ms = 0;

inline void record_callback(uint16_t index, uint64_t commit_id) {
    if (callback_count < 16) {
        callback_indices[callback_count] = index;
        callback_ids[callback_count] = commit_id;
        ++callback_count;
    }
}
}  // namespace zehnder_read_test
