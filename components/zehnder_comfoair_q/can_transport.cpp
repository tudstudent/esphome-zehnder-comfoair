#include "can_transport.h"

namespace zehnder_comfoair_q
{
    bool CanTransport::connect()
    {
        this->listeners_locked_ = true;
        if (this->connected_)
            return true;

        if (this->parent_ == nullptr)
            return false;

        this->parent_->add_callback([this](uint32_t can_id, bool extended, bool remote_transmission_request,
                                          const std::vector<uint8_t> &data)
                                    { this->dispatch_(can_id, extended, remote_transmission_request, data); });
        this->connected_ = true;
        return true;
    }

    bool CanTransport::reserve_frame_listeners(std::size_t capacity)
    {
        if (this->listeners_locked_ || capacity < this->listener_capacity_)
            return false;

        this->listeners_.reserve(capacity);
        this->listener_capacity_ = capacity;
        return true;
    }

    bool CanTransport::add_frame_listener(CanFrameListener *listener)
    {
        if (this->listeners_locked_ || listener == nullptr || this->listeners_.size() >= this->listener_capacity_)
            return false;

        for (auto *registered : this->listeners_)
        {
            if (registered == listener)
                return false;
        }
        this->listeners_.push_back(listener);
        return true;
    }

    esphome::canbus::Error CanTransport::send_data(uint32_t can_id, bool extended, bool remote_transmission_request,
                                                   const std::vector<uint8_t> &data)
    {
        if (this->parent_ == nullptr)
            return esphome::canbus::ERROR_FAILINIT;

        if (!is_valid_frame_(can_id, extended, data.size()))
            return esphome::canbus::ERROR_FAIL;

        return this->parent_->send_data(can_id, extended, remote_transmission_request, data);
    }

    bool CanTransport::is_valid_frame_(uint32_t can_id, bool extended, size_t size)
    {
        if (size > esphome::canbus::CAN_MAX_DATA_LENGTH)
            return false;
        return extended ? can_id <= 0x1FFFFFFF : can_id <= 0x7FF;
    }

    void CanTransport::dispatch_(uint32_t can_id, bool extended, bool remote_transmission_request,
                                 const std::vector<uint8_t> &data)
    {
        for (auto *listener : this->listeners_)
            listener->on_can_frame(can_id, extended, remote_transmission_request, data);
    }
}
