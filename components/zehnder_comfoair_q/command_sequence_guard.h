#pragma once
#include <cstdint>

namespace zehnder_comfoair_q {
// Optional read client owns correlation leases; PDO-only instances have no pool.
class CommandSequenceGuard {
 public:
    virtual ~CommandSequenceGuard() = default;
    virtual uint8_t reserve_command_sequence(uint8_t preferred, uint32_t now_ms) = 0;
};
}
