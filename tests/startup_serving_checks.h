#pragma once

#include <cmath>
#include <cstdint>

namespace p4_startup_serving {
// Raw publication counters for the primary configured entity of each existing-46 row.
inline uint32_t raw_publishes[46] = {};

inline bool near(float actual, float expected, float tolerance = 0.02f) {
    return std::abs(actual - expected) <= tolerance;
}
}  // namespace p4_startup_serving
