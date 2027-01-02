#include "zehnder_comfoair_q.h"
#include "rmi_codec.h"

namespace zehnder_comfoair_q
{
    void ZehnderComfoAirQ::setup()
    {
        started_ = true;
        if (!this->root_listener_registered_) {
            ESP_LOGE(TAG, "PDO receive listener is not configured");
            this->mark_failed();
            return;
        }
        if (!this->transport_.connect())
        {
            ESP_LOGE(TAG, "CAN transport has no canbus component to connect to");
            this->mark_failed();
            return;
        }
    }

    PdoReceiveResult ZehnderComfoAirQ::receive_pdo(uint16_t endpoint_id,
                                                   const std::vector<uint8_t> &encoded,
                                                   uint32_t can_id, bool extended,
                                                   bool remote_transmission_request)
    {
        const uint32_t now = millis();
        const auto result = pdo_pipeline_.receive(endpoint_id, encoded, now,
            {can_id, extended, remote_transmission_request});
        if (result == PdoReceiveResult::STORED) {
            PdoFrameIdentity actual;
            parse_pdo_can_id(can_id, actual);
            StateIdentity selector;
            if (pdo_pipeline_.resolve_selection_identity(endpoint_id, actual.node, selector)) {
                const auto *sample = pdo_pipeline_.get_raw_state(selector);
                if (sample != nullptr) {
                    // Own a copy of the accepted event for the whole callback
                    // dispatch. A nested receive may advance the store and serve
                    // its own event, then restores this outer snapshot so every
                    // remaining callback still serves the original value/token.
                    PdoEventSnapshot event;
                    event.selector = selector;
                    event.sample = *sample;
                    const PdoEventSnapshot *previous_event = active_event_;
                    active_event_ = &event;
                    for (std::size_t i = 0; i < callback_count_; ++i)
                        callbacks_[i].callback(callbacks_[i].context, endpoint_id, selector.any_node,
                            selector.node, actual.node, actual.group, event.sample.received_ms,
                            event.sample.commit_id);
                    active_event_ = previous_event;
                }
            }
        }
        return result;
    }
    void ZehnderComfoAirQ::set_level(uint8_t level)
    {
        send_command_set_timer(true, 0x01, 0x01, level);
    }

    void ZehnderComfoAirQ::set_level_float(float state)
    {
        uint8_t level;
        if (state >= 1)
            level = 3;
        else if (state >= 0.5)
            level = 2;
        else if (state > 0)
            level = 1;
        else
            level = 0;
        ESP_LOGD(TAG, "send_cmd_level_float: state: %f, level: %d", state, level);

        set_level(level);
    }

    bool ZehnderComfoAirQ::send_command_set_timer(bool enable, uint8_t subunit_id, uint8_t property_id, uint8_t property_value, uint32_t duration_secs)
    {
        std::vector<uint8_t> command = {(uint8_t)(enable ? 0x84 : 0x85), 0x15 /* SCHEDULE */, subunit_id, property_id};
        if (enable)
            command.insert(command.end(), {0x00, 0x00, 0x00, 0x00, (uint8_t)(duration_secs), (uint8_t)(duration_secs >> 8),
                                           (uint8_t)(duration_secs >> 16), (uint8_t)(duration_secs >> 24), property_value});
        return send_command(command);
    }

    bool ZehnderComfoAirQ::send_command_set_property(uint8_t unit_id, uint8_t subunit_id, uint8_t property_id, uint8_t property_value)
    {
        return send_command({0x03, unit_id, subunit_id, property_id, property_value});
    }

    bool ZehnderComfoAirQ::send_command(const std::vector<uint8_t> &command)
    {
        auto is_multi_message_command = command.size() > 8;
        RmiIdentifier identifier;
        identifier.source = this->local_node_id_;
        identifier.destination = 0x01; // the ComfoAir Q unit
        identifier.sequence = get_command_next_sequence_number_();
        if (identifier.sequence == 0xFF)
            return false;
        identifier.request = true;
        identifier.multi = is_multi_message_command;
        uint32_t can_id = 0;
        if (!make_rmi_identifier(identifier, can_id))
        {
            ESP_LOGE(TAG, "Invalid command RMI identifier fields");
            return false;
        }

        if (is_multi_message_command)
        {
            std::vector<uint8_t> message_buffer;
            int message_counter = 0;
            for (size_t offset = 0; offset < command.size(); offset += 7)
            {
                auto length = std::min(size_t(7), command.size() - offset);
                auto command_pos = command.begin() + offset;
                auto is_last_message = offset + length == command.size();
                message_buffer.clear();
                message_buffer.push_back(message_counter | (is_last_message ? 0x80 : 0));
                message_buffer.insert(message_buffer.end(), command_pos, command_pos + length);
                send_can_message_(can_id, false, message_buffer);

                message_counter++;
            }
        }
        else
        {
            send_can_message_(can_id, false, command);
        }
        return true;
    }

    uint8_t ZehnderComfoAirQ::get_command_next_sequence_number_()
    {
        const uint8_t preferred = (this->command_sequence_number_ + 1) & 0x3;
        if (sequence_guard_ != nullptr)
        {
            uint8_t reserved = 0;
            if (!sequence_guard_->reserve_command_sequence(preferred, millis(), reserved))
            {
                ESP_LOGW(TAG, "No free RMI command sequence; command not sent");
                return 0xFF;
            }
            this->command_sequence_number_ = reserved & 0x3;
            return this->command_sequence_number_;
        }
        this->command_sequence_number_ = preferred;
        return this->command_sequence_number_;
    }

    void ZehnderComfoAirQ::send_can_message_(uint32_t can_id, bool remote_transmission_request, const std::vector<uint8_t> &data)
    {
        ESP_LOGD(TAG, "Send can message: id: 0x%08lx (pdo_id: %ld), rtr: %d, size: %d, content: %s", can_id, can_id >> 14,
                 remote_transmission_request, data.size(), format_hex_pretty(data).c_str());

        // Every Zehnder frame is an extended frame, independent of the identifier
        // of the physical canbus component.
        auto error = this->transport_.send_data(can_id, true, remote_transmission_request, data);
        if (error != canbus::ERROR_OK)
            ESP_LOGW(TAG, "CAN send failed with error %d", static_cast<int>(error));
    }
}
