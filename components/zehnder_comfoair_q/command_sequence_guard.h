#pragma once
#include <cstdint>

namespace zehnder_comfoair_q {
// Optional read client owns correlation leases; PDO-only instances have no pool.
// Returns true only when a non-colliding sequence was reserved into `sequence`.
// On false no sequence was allocated/held and the caller must not transmit.
class CommandSequenceGuard {
 public:
    virtual ~CommandSequenceGuard() = default;
    virtual bool reserve_command_sequence(uint8_t preferred, uint32_t now_ms, uint8_t &sequence) = 0;
};
}  // namespace zehnder_comfoair_q
