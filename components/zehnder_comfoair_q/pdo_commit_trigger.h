#pragma once
#include "esphome/core/automation.h"
namespace zehnder_comfoair_q {
class PdoCommitTrigger : public esphome::Trigger<uint16_t, bool, uint8_t, uint8_t, uint8_t, uint32_t, uint64_t> {
 public:
    static void callback(void *context, uint16_t endpoint, bool any_node, uint8_t node,
                         uint8_t actual_node, uint8_t group, uint32_t received_ms, uint64_t commit_id) {
        static_cast<PdoCommitTrigger *>(context)->trigger(endpoint, any_node, node, actual_node, group, received_ms, commit_id);
    }
};
}
