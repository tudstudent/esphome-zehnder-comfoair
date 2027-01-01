#include "zehnder_comfoair_q.h"
#include "rmi_codec.h"

namespace zehnder_comfoair_q
{
    void ZehnderComfoAirQ::setup()
    {
        if (!this->raw_state_store_.configure(DURATION_RAW_STATE_SELECTIONS))
            ESP_LOGE(TAG, "Invalid duration raw-state selection");

        if (!this->transport_.connect())
            ESP_LOGE(TAG, "CAN transport has no canbus component to connect to");

        // do a first request of all PDOs some time after starting (helpful for long intervals)
        this->set_timeout(1000 * 10, [this]()
                          { this->update(); });
    }

    void ZehnderComfoAirQ::update()
    {
        if (request_ids_.size() > 0)
            request_all_pdos();
    }

    void ZehnderComfoAirQ::request_all_pdos()
    {
        ESP_LOGD(TAG, "Requesting all registered PDOs (count: %d)", request_ids_.size());

        if (request_next_pdo_pos_ == 0)
            request_next_pdo_();
        else
            ESP_LOGW(TAG, "Skipping PDO request cycle as last cycle is still in progress.");
    }

    void ZehnderComfoAirQ::request_next_pdo_()
    {
        if (request_next_pdo_pos_ >= request_ids_.size())
            return;

        this->request_pdo(request_ids_[request_next_pdo_pos_]);
        request_next_pdo_pos_++;
        if (request_next_pdo_pos_ < request_ids_.size())
        {
            this->set_timeout(this->request_delay_, [this]()
                              { this->request_next_pdo_(); });
        }
        else
        {
            request_next_pdo_pos_ = 0;
        }
    }

    void ZehnderComfoAirQ::request_pdo(uint16_t pdo_id)
    {
        // ZehnderComfoAirQ does not care for the data length to be set corectly on transmission requests, so there is no need to send any data
        this->send_can_message_((pdo_id << 14) + 0x40 + this->local_node_id_, true);
    }

    RawStateCommit ZehnderComfoAirQ::receive_duration_state(const std::vector<uint8_t> &message,
                                                            uint16_t endpoint_id, uint32_t can_id, bool extended,
                                                            bool remote_transmission_request)
    {
        // Exactly one decode of the declared UINT32 duration representation.
        RepresentationValue value;
        if (decode_representation(Representation::UINT32, message.data(), message.size(), 0, value) !=
            DecodeStatus::OK)
            return RawStateCommit::WIDTH_MISMATCH;

        RawStateOrigin origin;
        origin.can_id = can_id;
        origin.extended = extended;
        origin.remote_transmission_request = remote_transmission_request;

        // The bridge receipt time is captured only for a validly received frame.
        const uint32_t received_ms = millis();
        return raw_state_store_.commit(endpoint_id, value, received_ms, origin);
    }

#if defined(USE_SENSOR) && defined(USE_TEXT_SENSOR)
    void ZehnderComfoAirQ::publish_duration_state(sensor::Sensor *raw, text_sensor::TextSensor *formatted,
                                                  const std::vector<uint8_t> &message, uint16_t endpoint_id,
                                                  uint32_t can_id, bool extended, bool remote_transmission_request)
    {
        if (receive_duration_state(message, endpoint_id, can_id, extended, remote_transmission_request) !=
            RawStateCommit::STORED)
            return;

        // Serve from the authoritative stored sample, not the local decode.
        publish_stored_duration_(endpoint_id, raw, formatted);
    }

    void ZehnderComfoAirQ::publish_stored_duration_(uint16_t endpoint_id, sensor::Sensor *raw,
                                                    text_sensor::TextSensor *formatted)
    {
        const DurationRawStateSample *current = raw_state_store_.get_raw_state(endpoint_id);
        if (current == nullptr || current->representation != Representation::UINT32)
            return;
        // Own a snapshot for the whole publication. A reentrant receive in an
        // entity callback may replace the slot; this event keeps its own value.
        const DurationRawStateSample sample = *current;
        const uint32_t seconds = uint32_t(sample.value.raw);
        raw->publish_state(seconds);
        formatted->publish_state(seconds_to_human_readable(seconds));
    }
#endif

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

    void ZehnderComfoAirQ::send_command_set_timer(bool enable, uint8_t subunit_id, uint8_t property_id, uint8_t property_value, uint32_t duration_secs)
    {
        std::vector<uint8_t> command = {(uint8_t)(enable ? 0x84 : 0x85), 0x15 /* SCHEDULE */, subunit_id, property_id};
        if (enable)
            command.insert(command.end(), {0x00, 0x00, 0x00, 0x00, (uint8_t)(duration_secs), (uint8_t)(duration_secs >> 8),
                                           (uint8_t)(duration_secs >> 16), (uint8_t)(duration_secs >> 24), property_value});
        send_command(command);
    }

    void ZehnderComfoAirQ::send_command_set_property(uint8_t unit_id, uint8_t subunit_id, uint8_t property_id, uint8_t property_value)
    {
        send_command({0x03, unit_id, subunit_id, property_id, property_value});
    }

    void ZehnderComfoAirQ::send_command(const std::vector<uint8_t> &command)
    {
        auto is_multi_message_command = command.size() > 8;
        RmiIdentifier identifier;
        identifier.source = this->local_node_id_;
        identifier.destination = 0x01; // the ComfoAir Q unit
        identifier.sequence = get_command_next_sequence_number_();
        identifier.request = true;
        identifier.multi = is_multi_message_command;
        uint32_t can_id = 0;
        if (!make_rmi_identifier(identifier, can_id))
        {
            ESP_LOGE(TAG, "Invalid command RMI identifier fields");
            return;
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
    }

    uint8_t ZehnderComfoAirQ::get_command_next_sequence_number_()
    {
        this->command_sequence_number_ = (this->command_sequence_number_ + 1) & 0x3;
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
