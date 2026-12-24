#include "zehnder_comfoair_q.h"

namespace zehnder_comfoair_q
{
    namespace
    {
        // One named continuation owns the delay between requests in a cycle.
        // Cancelling it is the single way a configuration change invalidates an
        // already scheduled step; there is no hidden queue or second timer.
        constexpr const char *REQUEST_CONTINUATION = "pdo_request_continuation";
    }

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
        ESP_LOGD(TAG, "Requesting all registered PDOs (count: %zu)", request_ids_.size());

        if (request_cycle_active_)
        {
            ESP_LOGW(TAG, "Skipping PDO request cycle as last cycle is still in progress.");
            return;
        }
        if (request_ids_.empty())
            return;
        request_cycle_active_ = true;
        request_next_pdo_pos_ = 0;
        request_next_pdo_();
    }

    void ZehnderComfoAirQ::request_next_pdo_()
    {
        if (!request_cycle_active_)
            return;
        if (request_next_pdo_pos_ >= request_ids_.size())
        {
            request_cycle_active_ = false;
            request_next_pdo_pos_ = 0;
            return;
        }

        const uint16_t endpoint = request_ids_[request_next_pdo_pos_];
        const PdoRequestStatus status = this->request_pdo(endpoint);
        if (status != PdoRequestStatus::OK)
            ESP_LOGW(TAG, "Skipping rejected PDO request %d (status %d)",
                     endpoint, static_cast<int>(status));
        request_next_pdo_pos_++;
        if (request_next_pdo_pos_ < request_ids_.size())
        {
            this->set_timeout(REQUEST_CONTINUATION, this->request_delay_, [this]()
                              { this->request_next_pdo_(); });
        }
        else
        {
            request_cycle_active_ = false;
            request_next_pdo_pos_ = 0;
        }
    }

    PdoRequestStatus ZehnderComfoAirQ::set_request_definitions(
        const PdoRequestDefinition *definitions, std::size_t count)
    {
        if (started_ || request_definitions_ != nullptr)
            return PdoRequestStatus::CONFIGURATION_LOCKED;
        if (!pdo_request_table_valid(definitions, count))
            return PdoRequestStatus::INVALID_DEFINITION;
        request_definitions_ = definitions;
        request_definition_count_ = count;
        return PdoRequestStatus::OK;
    }

    PdoRequestStatus ZehnderComfoAirQ::set_request_ids(
        const std::vector<uint16_t> &request_ids)
    {
        const PdoRequestStatus status = pdo_request_validate_ids(
            request_definitions_, request_definition_count_,
            request_ids.data(), request_ids.size(), local_node_id_);
        if (status != PdoRequestStatus::OK)
            return status;
        // A successful same-list setter is a no-op: it must not restart an
        // active cycle or invalidate the one pending continuation.
        if (request_ids == request_ids_)
            return PdoRequestStatus::OK;
        // A different valid configuration closes the old cycle without sending.
        // The old pending step is invalidated before the list is installed. An
        // inactive cycle has no continuation to cancel.
        if (request_cycle_active_)
        {
            this->cancel_timeout(REQUEST_CONTINUATION);
            request_cycle_active_ = false;
        }
        request_next_pdo_pos_ = 0;
        std::vector<uint16_t> checked(request_ids);
        request_ids_.swap(checked);
        return PdoRequestStatus::OK;
    }

    PdoRequestStatus ZehnderComfoAirQ::set_local_node_id(uint8_t local_node_id)
    {
        if (local_node_id < PDO_REQUEST_NODE_MIN ||
            local_node_id > PDO_REQUEST_NODE_MAX)
            return PdoRequestStatus::INVALID_NODE;
        local_node_id_ = local_node_id;
        return PdoRequestStatus::OK;
    }

    PdoRequestStatus ZehnderComfoAirQ::request_pdo(uint16_t pdo_id)
    {
        uint32_t can_id = 0;
        const PdoRequestStatus status = pdo_request_can_id(
            request_definitions_, request_definition_count_, pdo_id,
            local_node_id_, can_id);
        if (status != PdoRequestStatus::OK)
        {
            ESP_LOGW(TAG, "Rejected PDO request %d (status %d)", pdo_id,
                     static_cast<int>(status));
            return status;
        }
        // ZehnderComfoAirQ does not care for the data length on transmission
        // requests; the request carries no data and the checked identity.
        this->send_pdo_request_(can_id);
        return PdoRequestStatus::OK;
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
