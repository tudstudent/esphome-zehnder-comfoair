#pragma once

#include <esphome.h>
#include "esphome/core/defines.h"
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#include "airflow_constraints.h"
#include "can_transport.h"
#include "representation.h"
#include "raw_state_store.h"
#include <cmath>
#include <type_traits>

using namespace esphome; // needed for ESP_LOGx to work
using namespace esphome::canbus;

namespace zehnder_comfoair_q
{
    static const char *const TAG = "comfoairq";

    namespace detail
    {
        // Entity publication helpers exist only for compiled entity kinds.
        template <class T>
        struct is_publishable_numeric_entity
            : std::bool_constant<
#ifdef USE_SENSOR
                  std::is_base_of<sensor::Sensor, T>::value ||
#endif
#ifdef USE_BINARY_SENSOR
                  std::is_base_of<binary_sensor::BinarySensor, T>::value ||
#endif
                  false>
        {
        };

        template <class T>
        struct is_publishable_text_entity
            : std::bool_constant<
#ifdef USE_TEXT_SENSOR
                  std::is_base_of<text_sensor::TextSensor, T>::value ||
#endif
                  false>
        {
        };
    } // namespace detail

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

    // PR3 explicitly selects exactly the two existing duration sources. This is
    // not a general endpoint table; broader source selection belongs to later work.
    // The shared store core is keyed by explicit uint16 endpoint identity with the
    // classic CAN eight-byte encoded bound; PDO identity policy and larger source
    // capacities belong to their consuming layers.
    using DurationRawStateStore = RawStateStore<uint16_t, 2, 8>;
    using DurationRawStateSample = RawStateSample<uint16_t, 8>;
    inline constexpr std::array<DurationRawStateStore::Selection, 2> DURATION_RAW_STATE_SELECTIONS{{
        {81, Representation::UINT32, 0},
        {82, Representation::UINT32, 0},
    }};

    class ZehnderComfoAirQ : public PollingComponent
    {
    public:
        void setup() override;
        void update() override;

        void set_parent(Canbus *parent) { transport_.set_parent(parent); }
        CanTransport *get_transport() { return &transport_; }
        /// Reserve the listener budget before raw triggers construct and register.
        /// P1 accounts only for configured on_frame triggers; the root itself is not
        /// a listener.
        bool configure_frame_listeners(std::size_t capacity) { return this->transport_.reserve_frame_listeners(capacity); }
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

        // keep template functions in here to make sure they get implemented for all required types by being used from lambdas inside yaml

        template <class T, typename U,
                  typename std::enable_if<detail::is_publishable_numeric_entity<T>::value, bool>::type = true>
        static void publish_state(T *state_id, U state_value)
        {
            id(state_id).publish_state(state_value);
        }
        template <class T, typename U,
                  typename std::enable_if<detail::is_publishable_text_entity<T>::value, bool>::type = true>
        static void publish_state(T *state_id, U state_value)
        {
            id(state_id).publish_state(to_string(state_value));
        }

        template <class T>
        static void publish_state(T state_id, const std::vector<uint8_t> &can_message, bool is_unsigned = false)
        {
            const auto size = can_message.size();
            if (size != 1 && size != 2 && size != 4)
            {
                ESP_LOGW("comfoair", "Unable to infer type from can message size: %zu", size);
                return;
            }
            uint32_t value = 0;
            for (size_t i = 0; i < size; i++)
                value |= uint32_t(can_message[i]) << (8 * i);
            if (size == 1 || is_unsigned)
                publish_state(state_id, value);
            else
            {
                int64_t signed_value = value;
                if (value & (uint32_t(1) << (size * 8 - 1)))
                    signed_value -= int64_t(1) << (size * 8);
                publish_state(state_id, signed_value);
            }
        }

        static __attribute((always_inline)) inline uint16_t get_pdo_id_from_can_id(uint32_t can_id)
        {
            return can_id >> 14;
        }

        // Real consumer read API for the exact raw store. Returns nullptr when
        // the endpoint is unselected or no valid sample has arrived yet.
        const DurationRawStateSample *get_raw_state(uint16_t endpoint_id) const
        {
            return raw_state_store_.get_raw_state(endpoint_id);
        }

        // Entity-free duration receive path. The frame is decoded once through
        // the shared P2 representation codec as the declared four-byte
        // little-endian UINT32, then committed to the selected raw store with
        // its origin and bridge receipt time. Returns the store outcome; only
        // STORED changes stored state. No serving entity or processing component
        // is required or referenced.
        RawStateCommit receive_duration_state(const std::vector<uint8_t> &message, uint16_t endpoint_id,
                                             uint32_t can_id, bool extended,
                                             bool remote_transmission_request);

#if defined(USE_SENSOR) && defined(USE_TEXT_SENSOR)
        // Optional serving consumer of the accepted stored sample. Available
        // only when sensor and text_sensor components are compiled; entity-free
        // configurations call receive_duration_state() and read get_raw_state().
        // Both entity pointers must be non-null.
        void publish_duration_state(sensor::Sensor *raw, text_sensor::TextSensor *formatted,
                                    const std::vector<uint8_t> &message, uint16_t endpoint_id,
                                    uint32_t can_id, bool extended, bool remote_transmission_request);
#endif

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

        DurationRawStateStore raw_state_store_{};
#if defined(USE_SENSOR) && defined(USE_TEXT_SENSOR)
        void publish_stored_duration_(uint16_t endpoint_id, sensor::Sensor *raw,
                                      text_sensor::TextSensor *formatted);
#endif

        std::vector<uint16_t> request_ids_{};
        uint32_t request_delay_;
        int request_next_pdo_pos_ = 0;
        void request_next_pdo_();

        uint8_t local_node_id_ = 0x2a;

        uint8_t get_command_next_sequence_number_();
        uint8_t command_sequence_number_ = 0;

        void send_can_message_(uint32_t can_id, bool remote_transmission_request, const std::vector<uint8_t> &data = {});
    };
}

#define comfoair_on_frame_case(pdo_id, comfoair_component, sensor_id, unsigned) \
    case pdo_id:                                                                \
        comfoair_component->publish_state(sensor_id, x, unsigned);              \
        break;
