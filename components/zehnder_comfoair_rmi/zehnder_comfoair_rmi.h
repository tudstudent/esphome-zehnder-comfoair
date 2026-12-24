#pragma once
#include "rmi_consumer.h"
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/zehnder_comfoair_q/zehnder_comfoair_q.h"
#endif
#ifndef ZEHNDER_RMI_SESSION_CAPACITY
#define ZEHNDER_RMI_SESSION_CAPACITY 0
#define ZEHNDER_RMI_DESTINATION_CAPACITY 0
#define ZEHNDER_RMI_REPLY_CAPACITY 0
#endif
#ifndef ZEHNDER_RMI_READ_SESSION_CAPACITY
#define ZEHNDER_RMI_READ_SESSION_CAPACITY 0
#endif
#ifndef ZEHNDER_RMI_COMMAND_SESSION_CAPACITY
#define ZEHNDER_RMI_COMMAND_SESSION_CAPACITY 0
#endif
#ifndef ZEHNDER_RMI_CONSUMER_CAPACITY
#define ZEHNDER_RMI_CONSUMER_CAPACITY 0
#endif
namespace zehnder_comfoair_q {
class ZehnderComfoAirRead;
class ZehnderComfoAirCommand;
class ZehnderComfoAirRmi;
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
class ZehnderComfoAirRmi : public esphome::Component, public CanFrameListener {
 public:
    bool set_parent(ZehnderComfoAirQ *parent) {
        if (parent_ || !parent || started_) return false;
        parent_ = parent;
        return parent_->get_transport()->add_frame_listener(this);
    }
    bool bind_consumer(RmiConsumer *consumer, RmiConsumerKind kind, std::size_t budget) {
        if (!consumer || !budget || started_) return false;
        for (const auto &entry : consumers_) if (entry.consumer == consumer || (entry.consumer && entry.kind == kind)) return false;
        for (auto &entry : consumers_) if (!entry.consumer) { entry = {consumer, kind, budget}; return true; }
        return false;
    }
    void setup() override {
        started_ = true;
        bool complete = parent_ != nullptr;
        for (const auto &entry : consumers_) complete &= entry.consumer != nullptr;
        if (!complete) { mark_failed(); return; }
        engine_.set_own_node(parent_->get_local_node_id());
        if (!parent_->get_transport()->connect()) mark_failed();
    }
    void loop() override { poll(); }
    void poll() {
        if (!started_ || is_failed() || dispatching_) return;
        engine_.expire(esphome::millis()); drain_();
    }
    void on_can_frame(uint32_t id, bool extended, bool rtr, const std::vector<uint8_t> &data) override {
        if (!started_ || is_failed() || dispatching_) return;
        engine_.feed(id, extended, rtr, data.data(), data.size(), esphome::millis()); drain_();
    }
 private:
    friend class ZehnderComfoAirRead;
    friend class ZehnderComfoAirCommand;
    struct Consumer { RmiConsumer *consumer = nullptr; RmiConsumerKind kind = RmiConsumerKind::READ; std::size_t budget = 0; };
    struct Route { uint32_t transaction = 0; RmiConsumer *consumer = nullptr; };
    const Consumer *registered_(RmiConsumer *consumer) const {
        for (const auto &entry : consumers_) if (entry.consumer == consumer && consumer) return &entry;
        return nullptr;
    }
    bool ready_(RmiConsumer *consumer) const {
        return started_ && !is_failed() && !dispatching_ && registered_(consumer);
    }
    bool can_start_(RmiConsumer *consumer, RmiConsumerKind kind) const {
        if (!ready_(consumer)) return false;
        const auto *entry = registered_(consumer);
        if (entry->kind != kind) return false;
        std::size_t used = 0; bool free = false;
        for (const auto &route : routes_) { used += route.consumer == consumer; free |= !route.consumer; }
        return free && used < entry->budget;
    }
    bool allocate_transaction_(RmiConsumer *consumer, uint32_t &transaction) {
        if (!ready_(consumer)) return false;
        if (++transaction_ == 0) ++transaction_;
        transaction = transaction_; return true;
    }
    bool arm_(RmiConsumer *consumer, uint32_t transaction) {
        for (auto &route : routes_) if (!route.consumer) {
            route = {transaction, consumer};
            if (consumer->on_rmi_started(transaction)) return true;
            engine_.discard_prepared(transaction); route = {}; return false;
        }
        engine_.discard_prepared(transaction); return false;
    }
    bool start_get_(RmiConsumer *consumer, uint8_t peer, const RmiGetRequest &request,
                    Representation representation, uint8_t text_capacity, uint32_t transaction) {
        if (!can_start_(consumer, RmiConsumerKind::READ)) return false;
        RmiOutbound outbound;
        if (engine_.start_get(peer, request, representation, text_capacity, transaction, esphome::millis(), outbound) != RmiStartResult::STARTED) return false;
        if (!arm_(consumer, transaction)) return false;
        return transmit_(transaction, outbound, false);
    }
    bool start_multi_get_(RmiConsumer *consumer, uint8_t peer, const RmiMultiGetBinding &binding, uint32_t transaction) {
        if (!can_start_(consumer, RmiConsumerKind::READ)) return false;
        RmiOutbound outbound;
        if (engine_.start_multi_get(peer, binding, transaction, esphome::millis(), outbound) != RmiStartResult::STARTED) return false;
        if (!arm_(consumer, transaction)) return false;
        return transmit_(transaction, outbound, false);
    }
    bool start_error_bitmap_(RmiConsumer *consumer, uint8_t peer, const RmiErrorBitmapRequest &request,
                             uint32_t transaction) {
        if (!can_start_(consumer, RmiConsumerKind::READ)) return false;
        RmiOutbound outbound;
        if (engine_.start_error_bitmap(peer, request, transaction, esphome::millis(), outbound) != RmiStartResult::STARTED) return false;
        if (!arm_(consumer, transaction)) return false;
        return transmit_(transaction, outbound, false);
    }
    bool start_timer_evaluation_(RmiConsumer *consumer, const TimerTarget &target, uint32_t transaction) {
        if (!can_start_(consumer, RmiConsumerKind::READ)) return false;
        RmiOutbound outbound;
        if (engine_.start_timer_evaluation(target, transaction, esphome::millis(), outbound) !=
            RmiStartResult::STARTED) return false;
        if (!arm_(consumer, transaction)) return false;
        // Mutating retrieval uses read resources but a failed attempted TX is not
        // a harmless read cancellation or evidence that the device stayed unchanged.
        return transmit_(transaction, outbound, true);
    }
    bool start_log_(RmiConsumer *consumer, const LogTarget &target, uint8_t text_capacity, uint32_t transaction) {
        if (!can_start_(consumer,RmiConsumerKind::READ)) return false;
        RmiOutbound outbound;
        if (engine_.start_log(target,text_capacity,transaction,esphome::millis(),outbound)!=RmiStartResult::STARTED) return false;
        if (!arm_(consumer,transaction)) return false;
        return transmit_(transaction,outbound,true);
    }
    RmiStartResult start_set_(RmiConsumer *consumer, uint8_t peer, const RmiSetRequest &request,
                              const RepresentationValue &value, uint32_t transaction) {
        if (!can_start_(consumer, RmiConsumerKind::COMMAND)) return RmiStartResult::NO_SESSION;
        RmiOutbound outbound;
        const auto result = engine_.start_set(peer, request, value, transaction, esphome::millis(), outbound);
        if (result != RmiStartResult::STARTED) return result;
        if (!arm_(consumer, transaction)) return RmiStartResult::INVALID_BINDING;
        // Admission/start is distinct from transport or server completion.
        transmit_(transaction, outbound, true);
        return RmiStartResult::STARTED;
    }
    RmiStartResult prepare_action_(RmiConsumer *consumer, const TimerTarget &target, const TimerArguments &args,
                                   uint32_t transaction, RmiOutbound &outbound) {
        if (!can_start_(consumer, RmiConsumerKind::COMMAND)) return RmiStartResult::NO_SESSION;
        const auto result = engine_.start_action(target, args, transaction, esphome::millis(), outbound);
        if (result != RmiStartResult::STARTED) return result;
        for (auto &route : routes_) if (!route.consumer) { route = {transaction, consumer}; return result; }
        engine_.discard_prepared(transaction); return RmiStartResult::NO_SESSION;
    }
    RmiStartResult start_controller_action_(RmiConsumer *consumer, const ControllerActionTarget &target, uint32_t transaction) {
        if (!can_start_(consumer, RmiConsumerKind::COMMAND)) return RmiStartResult::NO_SESSION;
        RmiOutbound outbound;
        const auto result = engine_.start_controller_action(target, transaction, esphome::millis(), outbound);
        if (result != RmiStartResult::STARTED) return result;
        if (!arm_(consumer, transaction)) return RmiStartResult::INVALID_BINDING;
        transmit_(transaction, outbound, true);
        return RmiStartResult::STARTED;
    }
    void discard_action_(RmiConsumer *consumer, uint32_t transaction) {
        for (auto &route : routes_) if (route.consumer == consumer && route.transaction == transaction) {
            engine_.discard_prepared(transaction); route = {}; return;
        }
    }
    bool transmit_action_(RmiConsumer *consumer, uint32_t transaction, const RmiOutbound &outbound) {
        if (!consumer->on_rmi_started(transaction)) { discard_action_(consumer, transaction); return false; }
        return transmit_(transaction, outbound, true);
    }
    bool cancel_(RmiConsumer *consumer, uint32_t transaction) {
        if (!ready_(consumer)) return false;
        for (const auto &route : routes_) if (route.consumer == consumer && route.transaction == transaction) {
            engine_.expire(esphome::millis());
            const bool result = engine_.cancel(transaction); drain_(); return result;
        }
        return false;
    }
    bool transmit_(uint32_t transaction, const RmiOutbound &outbound, bool command) {
        for (std::size_t i = 0; i < outbound.count; ++i) {
            const auto &frame = outbound.frames[i];
            if (parent_->get_transport()->send_data(frame.can_id, true, false,
                std::vector<uint8_t>(frame.data, frame.data + frame.length)) != esphome::canbus::ERROR_OK) {
                if (command) engine_.transport_failed(transaction); else engine_.cancel(transaction);
                drain_(); return false;
            }
        }
        return true;
    }
    void drain_() {
        if (dispatching_) return;
        RmiOutcome outcome;
        while (engine_.peek_outcome(outcome)) {
            Route *route = nullptr;
            for (auto &entry : routes_) if (entry.consumer && entry.transaction == outcome.transaction) route = &entry;
            if (!route) break;
            std::size_t length = 0, count = 0;
            const auto *payload = engine_.completed_payload(outcome.session_index, length);
            const auto *values = engine_.completed_values(outcome.session_index, count);
            dispatching_ = true;
            const bool consumed = route->consumer->on_rmi_completed(outcome, payload, length, values, count);
            dispatching_ = false;
            if (!consumed) break;
            engine_.release(outcome.session_index); *route = {};
        }
    }
    ZehnderComfoAirQ *parent_ = nullptr;
    std::array<Consumer, ZEHNDER_RMI_CONSUMER_CAPACITY> consumers_{};
    std::array<Route, ZEHNDER_RMI_SESSION_CAPACITY> routes_{};
    RmiEngine<ZEHNDER_RMI_SESSION_CAPACITY, ZEHNDER_RMI_DESTINATION_CAPACITY, ZEHNDER_RMI_REPLY_CAPACITY, ZEHNDER_RMI_READ_SESSION_CAPACITY> engine_{};
    uint32_t transaction_ = 0;
    bool started_ = false, dispatching_ = false;
};
#endif
}
