#include "zehnder_comfoair_q.h"

namespace zehnder_comfoair_q
{
    void ZehnderComfoAirQ::setup()
    {
        started_ = true;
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
        this->send_pdo_request_((pdo_id << 14) + 0x40 + this->local_node_id_);
    }

    PdoReceiveResult ZehnderComfoAirQ::receive_pdo(uint16_t endpoint_id,
                                                   const std::vector<uint8_t> &encoded,
                                                   uint32_t can_id, bool extended,
                                                   bool remote_transmission_request)
    {
        // A callback must not replace borrowed samples before later callbacks run.
        // Reject synchronously before the pipeline can decode or mutate any state.
        if (dispatching_pdo_commit_)
            return PdoReceiveResult::REJECTED_REENTRANT;
        const uint32_t now = millis();
        const auto result = pdo_pipeline_.receive(endpoint_id, encoded, now,
            {can_id, extended, remote_transmission_request});
        if (result == PdoReceiveResult::STORED) {
            PdoFrameIdentity actual;
            parse_pdo_can_id(can_id, actual);
            StateIdentity selector;
            if (pdo_pipeline_.resolve_selection_identity(endpoint_id, actual.node, selector)) {
                const auto *sample = pdo_pipeline_.get_raw_state(selector);
                const uint64_t commit_id = sample->commit_id;
                dispatching_pdo_commit_ = true;
                for (std::size_t i = 0; i < callback_count_; ++i)
                    callbacks_[i].callback(callbacks_[i].context, endpoint_id, selector.any_node,
                        selector.node, actual.node, actual.group, now, commit_id);
                dispatching_pdo_commit_ = false;
            }
        }
        return result;
    }

    void ZehnderComfoAirQ::send_pdo_request_(uint32_t can_id)
    {
        auto error = this->transport_.send_data(can_id, true, true, {});
        if (error != canbus::ERROR_OK)
            ESP_LOGW(TAG, "PDO request failed with error %d", static_cast<int>(error));
    }
}
