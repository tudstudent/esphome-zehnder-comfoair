#pragma once

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "can_transport.h"
#include "command_sequence_guard.h"
#include "pdo_pipeline.h"
#include "pdo_commit_trigger.h"
#include <cmath>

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
    private:
        struct PdoEventSnapshot {
            StateIdentity selector{};
            PdoStateSample sample{};
        };

    public:
        void setup() override;
        void update() override;

        void set_parent(Canbus *parent) { transport_.set_parent(parent); }
        CanTransport *get_transport() { return &transport_; }
        /// Configure the complete transport listener budget and register this
        /// selected-PDO root before connect. listener_count includes this root's
        /// unconditional one slot plus the configured raw on_frame diagnostics.
        /// Refused reservation/registration returns false without silently
        /// presenting a working root.
        bool configure_frame_listeners(std::size_t listener_count) {
            if (listener_count == 0 || this->root_listener_registered_) return false;
            if (!this->transport_.reserve_frame_listeners(listener_count)) return false;
            if (!this->transport_.add_frame_listener(this)) return false;
            this->root_listener_registered_ = true;
            return true;
        }
        uint8_t get_local_node_id() const { return local_node_id_; }
        bool set_command_sequence_guard(CommandSequenceGuard *guard) {
            if (sequence_guard_ != nullptr || guard == nullptr) return false;
            sequence_guard_ = guard;
            return true;
        }
        void set_request_ids(const std::vector<uint16_t> &request_ids) { request_ids_ = request_ids; }
        void set_request_delay(uint32_t request_delay) { request_delay_ = request_delay; }
        void set_local_node_id(uint8_t local_node_id) { local_node_id_ = local_node_id; }

        void request_all_pdos();
        void request_pdo(uint16_t pdo_id);

        void set_level(uint8_t level);
        void set_level_float(float state);

        void set_boost(uint32_t duration_secs) { send_command_set_timer(duration_secs > 0, 0x01, 0x06, 3, duration_secs); }
        void set_manual_mode(bool enable) { send_command_set_timer(enable, 0x08, 0x01, enable ? 1 : 0); }
        void set_ventilation_level(VentilationLevel ventilation_level) { set_level(ventilation_level); }
        void set_temp_profile(TemperatureProfile temp_profile) { send_command_set_timer(true, 0x03, 0x01, temp_profile, 0xffffffff); }
        void set_bypass_mode(BypassMode bypass_mode, uint32_t duration_secs) { send_command_set_timer(bypass_mode != BYPASS_AUTO, 0x02, 0x01, bypass_mode, duration_secs); }
        void set_temperature_passive(OffAutoOn oao) { send_command_set_property(0x1d /* TEMPHUMCONTROL */, 0x01, 0x04, oao); }
        void set_humidity_comfort(OffAutoOn oao) { send_command_set_property(0x1d /* TEMPHUMCONTROL */, 0x01, 0x06, oao); }
        void set_humidity_protection(OffAutoOn oao) { send_command_set_property(0x1d /* TEMPHUMCONTROL */, 0x01, 0x07, oao); }
        void set_away(bool enable) { send_command_set_timer(enable, 0x01, 0x0B, 0x00, 0xffffffff); }
        void set_supply_only(bool enable) { send_command_set_timer(enable, 0x06, 0x01, 0x00, 0xffffffff); }
        void set_extract_only(bool enable) { send_command_set_timer(enable, 0x07, 0x01, 0x00, 0xffffffff); }
        void set_balance_mode(BalanceMode balance_mode)
        {
            if (balance_mode == BALANCE_MODE_BALANCED)
            {
                set_supply_only(false);
                set_extract_only(false);
            }
            else if (balance_mode == BALANCE_MODE_SUPPLY_ONLY)
            {
                set_supply_only(true);
                set_extract_only(false);
            }
            else if (balance_mode == BALANCE_MODE_EXHAUST_ONLY)
            {
                set_supply_only(false);
                set_extract_only(true);
            }
            else
            {
                ESP_LOGW(TAG, "Unknown balance mode: %d", balance_mode);
            }
        }

        void send_command_set_timer(bool enable, uint8_t subunit_id, uint8_t property_id, uint8_t property_value = 0x00,
                                    uint32_t duration_secs = 1 /* seems to be the constant for timers with pre-defined durations */);
        void send_command_set_property(uint8_t unit_id, uint8_t subunit_id, uint8_t property_id, uint8_t property_value);
        void send_command_set_property_uint16(uint8_t unit_id, uint8_t subunit_id, uint8_t property_id, uint16_t value)
        {
            send_command({0x03, unit_id, subunit_id, property_id, uint8_t(value), uint8_t(value >> 8)});
        }
        bool set_filter_lifetime(float days)
        {
            if (!std::isfinite(days) || days < 0 || days > 65535 || std::floor(days) != days)
                return false;
            send_command_set_property_uint16(0x1c, 0x01, 0x03, uint16_t(days));
            return true; // Valid request sent, not a device acknowledgement.
        }
        void send_command(const std::vector<uint8_t> &command);

        using PdoCommitCallback = void (*)(void *, uint16_t, bool, uint8_t, uint8_t, uint8_t, uint32_t, uint64_t);
        bool set_pdo_selection(const std::vector<PdoSelection> &selection) {
            return !configured_ && !started_ &&
                (configured_ = pdo_pipeline_.configure(selection.data(), selection.size()));
        }
        bool add_pdo_commit_callback(PdoCommitCallback callback, void *context) {
            if (started_ || callback == nullptr || callback_count_ == callbacks_.size()) return false;
            callbacks_[callback_count_++] = {callback, context};
            return true;
        }
        // Borrowed read of the latest committed sample in the store slot selected
        // by `selector`. The pointer is valid until the next successful commit to
        // that selector, a successful store reconfigure (set_pdo_selection is
        // setup-only here), or component destruction. Copy PdoStateSample
        // immediately for retained use; do not retain this pointer across
        // callbacks or commits.
        const PdoStateSample *get_raw_state(const StateIdentity &selector) const {
            return pdo_pipeline_.get_raw_state(selector);
        }
        // Result-gated serving access for an exact accepted event. Pointer
        // lifetime has two distinct modes:
        // 1. Inside synchronous on_pdo/commit callback dispatch (including a
        //    nested receive_pdo dispatch), this returns a pointer to the copied
        //    PdoEventSnapshot owned by the current receive_pdo stack frame. It is
        //    valid ONLY until that receive_pdo call returns, even if no later
        //    commit occurs. Nested dispatch restores the outer frame's snapshot
        //    for remaining outer callbacks. Copy PdoStateSample immediately before
        //    crossing dispatch or retaining it.
        // 2. Outside synchronous dispatch, this returns the mutable store-slot
        //    borrow from get_raw_state(selector) after enforcing expose, nonzero
        //    commit id, exact timestamp and retained commit match. That borrow is
        //    valid until the next successful commit/configure/component
        //    destruction. Copy before callbacks or retention.
        // Optional serving helpers copy the accepted sample before publication;
        // delayed consumers pass value metadata/commit_id and never retain a
        // sample pointer.
        const PdoStateSample *sample_for_serve(const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) const {
            if (!pdo_pipeline_.is_exposed(selector) || commit_id == 0) return nullptr;
            if (active_event_ != nullptr &&
                state_key_equal(active_event_->selector, selector) &&
                active_event_->sample.commit_id == commit_id &&
                active_event_->sample.received_ms == received_ms)
                return &active_event_->sample;
            const auto *sample = get_raw_state(selector);
            return sample && sample->commit_id == commit_id && sample->received_ms == received_ms ? sample : nullptr;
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
        const PdoEventSnapshot *active_event_ = nullptr;
        bool root_listener_registered_ = false;
        bool configured_ = false;
        bool started_ = false;

        std::vector<uint16_t> request_ids_{};
        uint32_t request_delay_;
        int request_next_pdo_pos_ = 0;
        void request_next_pdo_();

        uint8_t local_node_id_ = 0x2a;

        uint8_t get_command_next_sequence_number_();
        uint8_t command_sequence_number_ = 0;
        CommandSequenceGuard *sequence_guard_ = nullptr;

        void send_can_message_(uint32_t can_id, bool remote_transmission_request, const std::vector<uint8_t> &data = {});
    };
}
