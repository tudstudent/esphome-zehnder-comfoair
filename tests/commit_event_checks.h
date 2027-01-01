#pragma once
#include <cstdint>
inline uint64_t dispatch_token = 0;
inline uint64_t dispatch_value = 0;
inline uint8_t dispatch_node = 0;
inline uint8_t dispatch_group = 0;
inline uint32_t dispatch_time = 0;
inline uint64_t outer_token = 0;
inline uint64_t nested_token = 0;
inline bool nested_injected = false;
inline unsigned synchronous_callbacks = 0;
inline unsigned first_callbacks = 0;
inline unsigned outer_later_callbacks = 0;
inline unsigned nested_later_callbacks = 0;
inline unsigned delayed_stale_events = 0;
inline unsigned delayed_current_events = 0;
inline uint64_t stale_commit_id = 0;
inline uint32_t stale_received_ms = 0;
