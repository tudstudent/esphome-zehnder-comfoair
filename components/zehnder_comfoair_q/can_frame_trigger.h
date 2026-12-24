#pragma once

#include <cstdint>
#include <vector>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"

#include "can_transport.h"

namespace zehnder_comfoair_q
{
    /// Bridges raw transport frames to an ESPHome trigger with the same arguments
    /// as an ESPHome canbus on_frame automation: (x, can_id,
    /// remote_transmission_request). Only raw identifier/RTR filtering happens
    /// here; the frame is not decoded.
    class CanFrameTrigger : public esphome::Trigger<std::vector<uint8_t>, uint32_t, bool>,
                            public esphome::Component,
                            public CanFrameListener
    {
    public:
        /// Registers with the transport during construction, before component setup
        /// connects the transport. A missing parent or refused registration marks
        /// this trigger component failed.
        CanFrameTrigger(CanTransport *parent, uint32_t can_id, uint32_t can_id_mask, bool use_extended_id)
            : filter_{can_id, can_id_mask, use_extended_id, false, false}, parent_(parent)
        {
            if (this->parent_ == nullptr || !this->parent_->add_frame_listener(this))
                mark_failed();
        }

        void set_remote_transmission_request(bool remote_transmission_request)
        {
            this->filter_.has_remote_transmission_request = true;
            this->filter_.remote_transmission_request = remote_transmission_request;
        }

        void on_can_frame(uint32_t can_id, bool extended, bool remote_transmission_request,
                          const std::vector<uint8_t> &data) override
        {
            if (!this->filter_.matches(can_id, extended, remote_transmission_request))
                return;

            this->trigger(data, can_id, remote_transmission_request);
        }

    protected:
        CanFrameFilter filter_;
        CanTransport *parent_{nullptr};
    };
}
