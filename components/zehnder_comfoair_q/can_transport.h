#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "esphome/components/canbus/canbus.h"

namespace zehnder_comfoair_q
{
    /// Receives raw classic CAN frames. data is borrowed for the duration of the
    /// call only; a listener that keeps the payload has to copy it.
    class CanFrameListener
    {
    public:
        virtual ~CanFrameListener() = default;
        virtual void on_can_frame(uint32_t can_id, bool extended, bool remote_transmission_request,
                                  const std::vector<uint8_t> &data) = 0;
    };

    /// Raw identifier filter, equivalent to an ESPHome canbus on_frame entry:
    /// the masked identifier and the extended flag always have to match, the RTR
    /// flag only when a condition was configured. It assigns no protocol meaning.
    struct CanFrameFilter
    {
        uint32_t can_id;
        uint32_t can_id_mask;
        bool use_extended_id;
        bool has_remote_transmission_request;
        bool remote_transmission_request;

        bool matches(uint32_t frame_can_id, bool frame_extended_id, bool frame_remote_transmission_request) const
        {
            return this->can_id == (frame_can_id & this->can_id_mask) && this->use_extended_id == frame_extended_id &&
                   (!this->has_remote_transmission_request ||
                    this->remote_transmission_request == frame_remote_transmission_request);
        }
    };

    /// Owns the single ESPHome Canbus connection of the component. It registers
    /// the native receive callback once, fans raw frames out to its listeners and
    /// forwards raw sends to the bus, preserving identifier, flags, bytes and the
    /// returned esphome::canbus::Error. It knows nothing about Zehnder identifiers, PDOs,
    /// declared types, units, entities or request scheduling.
    class CanTransport
    {
    public:
        void set_parent(esphome::canbus::Canbus *parent) { this->parent_ = parent; }

        /// Connect the native receive callback at most once. Repeated calls after
        /// a connection return true without registering another callback; returns
        /// false when no canbus parent was configured. The first call locks listener
        /// registration even when it fails, so reserve/add are refused afterwards.
        /// A later call may still connect if a canbus parent is supplied.
        bool connect();

        /// Reserve the exact configured listener budget before adding listeners.
        /// A zero budget is valid. Before connect, repeated equal or larger
        /// reservations replace the budget and shrinking is refused. Returns false
        /// without changing state after connect has been attempted.
        bool reserve_frame_listeners(std::size_t capacity);

        /// Add a raw frame consumer within the reserved budget. Listeners run in
        /// registration order, every matching listener receives the frame, and they
        /// must outlive the transport. Null pointers, duplicates, over-budget adds
        /// and any add after connect() are refused without changing the registry.
        /// Registration is configuration-time only and never happens from a receive
        /// callback.
        bool add_frame_listener(CanFrameListener *listener);

        /// Send one classic CAN frame. Unbound transports fail with
        /// canbus::ERROR_FAILINIT. Frames classic CAN cannot carry are rejected
        /// with canbus::ERROR_FAIL without transmitting instead of being
        /// truncated: more than eight data bytes, a standard identifier above
        /// 0x7ff or an extended identifier above 0x1fffffff. Successful sends
        /// return the bus result unchanged; no retry is attempted.
        esphome::canbus::Error send_data(uint32_t can_id, bool extended, bool remote_transmission_request,
                                         const std::vector<uint8_t> &data);

    protected:
        static bool is_valid_frame_(uint32_t can_id, bool extended, size_t size);
        void dispatch_(uint32_t can_id, bool extended, bool remote_transmission_request,
                       const std::vector<uint8_t> &data);

        esphome::canbus::Canbus *parent_{nullptr};
        bool connected_{false};
        bool listeners_locked_{false};
        std::size_t listener_capacity_{0};
        std::vector<CanFrameListener *> listeners_{};
    };
}
