#pragma once
#include "rmi_engine.h"

namespace zehnder_comfoair_q {
// Borrowed execution result, valid only during this call. The client must copy
// its typed values/member bytes before accepting consumption. No entity is needed.
enum class RmiConsumerKind : uint8_t { READ, COMMAND };

class RmiConsumer {
 public:
    virtual ~RmiConsumer() = default;
    virtual bool on_rmi_started(uint32_t transaction) = 0;
    virtual bool on_rmi_completed(const RmiOutcome &outcome, const uint8_t *payload, std::size_t length,
                                      const ValidatedReadValue *values, std::size_t count) = 0;
};

}
