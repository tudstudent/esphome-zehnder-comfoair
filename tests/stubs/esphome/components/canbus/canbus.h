#pragma once

// Host-only fake of the public ESPHome Canbus API used by CanTransport.
// Signatures mirror esphome/components/canbus/canbus.h; it is not a driver and
// is never compiled into firmware. The real API is compiled by the firmware
// cross-build and exercised by the Linux ESPHome host suite.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace esphome::canbus
{

    enum Error : uint8_t
    {
        ERROR_OK = 0,
        ERROR_FAIL = 1,
        ERROR_ALLTXBUSY = 2,
        ERROR_FAILINIT = 3,
        ERROR_FAILTX = 4,
        ERROR_NOMSG = 5,
    };

    static const uint8_t CAN_MAX_DATA_LENGTH = 8;

    struct SentFrame
    {
        uint32_t can_id;
        bool extended;
        bool remote_transmission_request;
        std::vector<uint8_t> data;
    };

    class Canbus
    {
    public:
        using FrameCallback = void(uint32_t can_id, bool extended_id, bool rtr, const std::vector<uint8_t> &data);

        Error send_data(uint32_t can_id, bool use_extended_id, bool remote_transmission_request,
                        const std::vector<uint8_t> &data)
        {
            this->sent.push_back(SentFrame{can_id, use_extended_id, remote_transmission_request, data});
            return this->send_result;
        }

        template <typename F> void add_callback(F &&callback)
        {
            this->callback_registrations++;
            this->callback_ = std::forward<F>(callback);
        }

        void deliver(uint32_t can_id, bool extended_id, bool rtr, const std::vector<uint8_t> &data)
        {
            this->callback_(can_id, extended_id, rtr, data);
        }

        Error send_result{ERROR_OK};
        size_t callback_registrations{0};
        std::vector<SentFrame> sent;

    protected:
        std::function<FrameCallback> callback_{};
    };
}
