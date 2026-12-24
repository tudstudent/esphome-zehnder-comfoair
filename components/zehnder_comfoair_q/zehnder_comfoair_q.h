#pragma once

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "can_transport.h"
#include "pdo_pipeline.h"
#include "pdo_request.h"
#include "pdo_commit_trigger.h"

using namespace esphome; // needed for ESP_LOGx to work
using namespace esphome::canbus;

namespace zehnder_comfoair_q
{
    static const char *const TAG = "comfoairq";

    enum VentilationLevel : uint8_t
    {
        VENTILATION_LEVEL_AWAY = 0,
        VENTILATION_LEVEL_LOW = 1,
        VENTILATION_LEVEL_MEDIUM = 2,
        VENTILATION_LEVEL_HIGH = 3,
    };
    enum TemperatureProfile : uint8_t
    {
        TEMP_PROFILE_NORMAL = 0,
        TEMP_PROFILE_COOL = 1,
        TEMP_PROFILE_WARM = 2,
    };

    enum BypassMode : uint8_t
    {
        BYPASS_AUTO = 0,
        BYPASS_ACTIVATE = 1,
        BYPASS_DEACTIVATE = 2,
    };

    enum OffAutoOn : uint8_t
    {
        OAO_OFF = 0,
        OAO_AUTO = 1,
        OAO_ON = 2,
    };

    enum BalanceMode : uint8_t
    {
        BALANCE_MODE_BALANCED = 0,
        BALANCE_MODE_SUPPLY_ONLY = 1,
        BALANCE_MODE_EXHAUST_ONLY = 2,
    };

#ifndef ZEHNDER_PDO_RX_CAPACITY
#define ZEHNDER_PDO_RX_CAPACITY 0
#endif
#ifndef ZEHNDER_PDO_CACHE_CAPACITY
#define ZEHNDER_PDO_CACHE_CAPACITY 0
#endif
#ifndef ZEHNDER_PDO_COMMIT_CALLBACK_CAPACITY
#define ZEHNDER_PDO_COMMIT_CALLBACK_CAPACITY 0
#endif

    class ZehnderComfoAirQ : public PollingComponent, public CanFrameListener
    {
    public:
        void setup() override;
        void update() override;

        void set_parent(Canbus *parent) { transport_.set_parent(parent); }
        CanTransport *get_transport() { return &transport_; }
        bool configure_frame_listeners(std::size_t capacity) {
            return !started_ && transport_.reserve_frame_listeners(capacity) && transport_.add_frame_listener(this);
        }
        uint8_t get_local_node_id() const { return local_node_id_; }
        // Install the complete build-time checked request table once, before setup.
        PdoRequestStatus set_request_definitions(
            const PdoRequestDefinition *definitions, std::size_t count);
        // Validate the complete ordered list before replacing the previous one.
        // On failure the previous request configuration is unchanged.
        PdoRequestStatus set_request_ids(const std::vector<uint16_t> &request_ids);
        void set_request_delay(uint32_t request_delay) { request_delay_ = request_delay; }
        // Reject node 0 and values above 0x3F without changing the previous valid
        // node. Normal generated setup and real runtime callers consume the status.
        PdoRequestStatus set_local_node_id(uint8_t local_node_id);

        void request_all_pdos();
        // Checked direct-request API. Returns the admission status; no frame is sent
        // unless it is OK. The old unchecked void signature is not retained.
        PdoRequestStatus request_pdo(uint16_t pdo_id);

        using PdoCommitCallback = void (*)(void *, uint16_t, bool, uint8_t, uint8_t, uint8_t, uint32_t, uint64_t);
        bool set_pdo_selection(const std::vector<PdoSelection> &selection) {
            return !configured_ && !started_ &&
                (configured_ = pdo_pipeline_.configure(selection.data(), selection.size()));
        }
        bool add_pdo_commit_callback(PdoCommitCallback callback, void *context) {
            if (started_ || dispatching_pdo_commit_ || callback == nullptr || callback_count_ == callbacks_.size()) return false;
            callbacks_[callback_count_++] = {callback, context};
            return true;
        }
        // Borrowed until the next successful commit or component destruction.
        // Synchronous dispatch rejects nested receive; delayed consumers keep event
        // values/commit_id, never a borrowed sample pointer.
        const RawStateSample *get_raw_state(const StateIdentity &selector) const {
            return pdo_pipeline_.get_raw_state(selector);
        }
        const RawStateSample *sample_for_serve(const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) const {
            const auto *sample = get_raw_state(selector);
            return pdo_pipeline_.is_exposed(selector) && sample && commit_id != 0 &&
                sample->commit_id == commit_id && sample->received_ms == received_ms ? sample : nullptr;
        }
        PdoReceiveResult receive_pdo(uint16_t endpoint_id, const std::vector<uint8_t> &encoded,
            uint32_t can_id, bool extended, bool remote_transmission_request);
        void on_can_frame(uint32_t can_id, bool extended, bool rtr, const std::vector<uint8_t> &data) override {
            receive_pdo(pdo_id_from_can_id(can_id), data, can_id, extended, rtr);
        }

        static std::string seconds_to_human_readable(int64_t seconds)
        {
            if (seconds < 0 || seconds == 0xffffffffLL)
                return "n/a";

            std::string output;
            if (output.length() > 0 || seconds >= 86400)
            {
                auto days = seconds / 86400;
                output += to_string(days) + "d";
                seconds -= days * 86400;
            }
            if (output.length() > 0 || seconds >= 3600)
            {
                auto hours = seconds / 3600;
                output += to_string(hours) + "h";
                seconds -= hours * 3600;
            }
            if (output.length() > 0 || seconds >= 60)
            {
                auto minutes = seconds / 60;
                output += to_string(minutes) + "m";
                seconds -= minutes * 60;
            }
            output += to_string(seconds) + "s";

            return output;
        }

    protected:
        CanTransport transport_;

        PdoPipeline<ZEHNDER_PDO_RX_CAPACITY, ZEHNDER_PDO_CACHE_CAPACITY> pdo_pipeline_{};
        struct Callback { PdoCommitCallback callback = nullptr; void *context = nullptr; };
        std::array<Callback, ZEHNDER_PDO_COMMIT_CALLBACK_CAPACITY> callbacks_{};
        std::size_t callback_count_ = 0;
        bool configured_ = false;
        bool started_ = false;
        bool dispatching_pdo_commit_ = false;

        std::vector<uint16_t> request_ids_{};
        const PdoRequestDefinition *request_definitions_{nullptr};
        std::size_t request_definition_count_ = 0;
        uint32_t request_delay_;
        std::size_t request_next_pdo_pos_ = 0;
        bool request_cycle_active_ = false;
        void request_next_pdo_();

        uint8_t local_node_id_ = 0x2a;

        void send_pdo_request_(uint32_t can_id);
    };
}
