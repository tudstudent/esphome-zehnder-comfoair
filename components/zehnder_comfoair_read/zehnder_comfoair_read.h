#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/automation.h"
#include "../zehnder_comfoair_q/zehnder_comfoair_q.h"
#include "read_engine.h"
#include "reported_store.h"

#ifndef ZEHNDER_READ_SELECTION_CAPACITY
#define ZEHNDER_READ_SELECTION_CAPACITY 0
#define ZEHNDER_READ_GROUP_CAPACITY 0
#define ZEHNDER_READ_SESSION_CAPACITY 0
#define ZEHNDER_READ_DESTINATION_CAPACITY 0
#define ZEHNDER_READ_REPLY_CAPACITY 0
#define ZEHNDER_READ_CACHE_CAPACITY 0
#define ZEHNDER_READ_SAMPLE_CAPACITY 0
#define ZEHNDER_READ_CALLBACK_CAPACITY 0
#define ZEHNDER_READ_BATCH_CAPACITY 0
#endif
#ifndef ZEHNDER_READ_DESCRIPTOR_CAPACITY
#define ZEHNDER_READ_DESCRIPTOR_CAPACITY 0
#define ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY 0
#endif

namespace zehnder_comfoair_q {
struct ReadGroup { uint8_t peer = 0; uint16_t first = 0, count = 0; bool multi_get = false; };

class ZehnderComfoAirRead : public esphome::Component, public CanFrameListener, public CommandSequenceGuard {
 public:
    using Sample = ReportedSample<ZEHNDER_READ_SAMPLE_CAPACITY>;
    using Descriptor = DescriptorSample<ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY>;
    using Callback = void (*)(void *, uint16_t, uint64_t);
    void set_parent(ZehnderComfoAirQ *parent) { parent_ = parent; }
    bool set_timeout_ms(uint32_t duration) { return !started_ && read_timeout_supported(duration); }
    bool configure(const std::vector<ReadSelection> &selection, const std::vector<ReadGroup> &groups) {
        if (configured_ || selection.size() != selections_.size() || groups.size() != groups_.size()) return false;
        std::array<ReadSelection, ZEHNDER_READ_CACHE_CAPACITY> cached{};
        std::array<ReadSelection, ZEHNDER_READ_DESCRIPTOR_CAPACITY> descriptors{};
        std::size_t cache_count = 0;
        std::size_t descriptor_count = 0;
        for (std::size_t i = 0; i < selection.size(); ++i) {
            if (!read_part_supported(selection[i].read_part)) return false;
            if (selection[i].expose && !selection[i].cache) return false;
            if (selection[i].cache && selection[i].read_part == RmiGetType::ACTUAL) {
                if (cache_count >= cached.size()) return false;
                cached[cache_count++] = selection[i];
            } else if (selection[i].cache) {
                if (descriptor_count >= descriptors.size()) return false;
                descriptors[descriptor_count++] = selection[i];
            }
            selections_[i] = selection[i];
        }
        if (!store_.configure(cached.data(), cache_count)) return false;
        if (!descriptor_store_.configure(descriptors.data(), descriptor_count)) return false;
        for (std::size_t i = 0; i < groups.size(); ++i) {
            const auto &group = groups[i];
            if (group.count == 0 || group.count > 32 ||
                (!group.multi_get && group.count != 1) ||
                std::size_t(group.first) + group.count > selections_.size()) return false;
            if (group.multi_get &&
                (group.count > ZEHNDER_READ_BATCH_CAPACITY ||
                 selections_[group.first].read_part != RmiGetType::ACTUAL)) return false;
            for (std::size_t j = group.first; j < std::size_t(group.first) + group.count; ++j) {
                if (selections_[j].source.peer != group.peer) return false;
                if (group.multi_get && selections_[j].read_part != RmiGetType::ACTUAL) return false;
            }
            groups_[i] = group;
        }
        configured_ = true;
        if (!groups_.empty() && (parent_ == nullptr || !parent_->get_transport()->add_frame_listener(this))) {
            configured_ = false;
            return false;
        }
        return true;
    }
    bool add_reported_callback(Callback callback, void *context) {
        if (started_ || callback == nullptr || callback_count_ == callbacks_.size()) return false;
        callbacks_[callback_count_++] = {callback, context};
        return true;
    }
    void setup() override {
        started_ = true;
        if (configured_ && groups_.empty()) return;
        if (!configured_ || parent_ == nullptr || !parent_->set_command_sequence_guard(this)) {
            mark_failed();
            return;
        }
        engine_.set_own_node(parent_->get_local_node_id());
        parent_->get_transport()->connect();
    }
    void loop() override {
        if (!dispatching_) { engine_.expire(esphome::millis()); drain_(); }
    }
    bool reserve_command_sequence(uint8_t preferred, uint32_t now, uint8_t &sequence) override {
        // Capacity includes the actual legacy destination and reserves its lane.
        // Failure leaves no sequence held/consumed; the legacy caller must skip
        // transmission rather than using a colliding fallback.
        return engine_.sequence_allocator().reserve_legacy(1, preferred, now, sequence);
    }
    bool request(uint16_t group_index) {
        if (!started_ || is_failed() || dispatching_ || group_index >= groups_.size()) return false;
        engine_.expire(esphome::millis());
        drain_();
        const auto &group = groups_[group_index];
        for (const auto &active : active_)
            if (active.used && active.group == group_index) return false;
        Active *slot = nullptr;
        for (auto &active : active_) if (!active.used) { slot = &active; break; }
        if (slot == nullptr) return false;
        uint32_t transaction = ++transaction_;
        if (transaction == 0) transaction = ++transaction_;
        RmiOutbound outbound;
        RmiStartResult result;
        if (!group.multi_get) {
            const auto &selection = selections_[group.first];
            const auto &source = selection.source;
            RmiGetRequest request_value;
            request_value.unit = source.unit;
            request_value.subunit = source.subunit;
            request_value.property = source.property;
            request_value.type = static_cast<uint8_t>(selection.read_part);
            result = engine_.start_get(group.peer, request_value, selection.representation,
                                       selection.text_capacity, transaction, esphome::millis(), outbound);
        } else {
            std::array<RmiMultiGetBindingItem, 32> items{};
            RmiMultiGetBinding binding;
            binding.items = items.data();
            binding.count = group.count;
            for (std::size_t i = 0; i < group.count; ++i) {
                const auto &selection = selections_[group.first + i];
                items[i].unit = selection.source.unit;
                items[i].subunit = selection.source.subunit;
                items[i].property = selection.source.property;
                items[i].representation = selection.representation;
                items[i].type_flags = static_cast<uint8_t>(RmiGetType::ACTUAL);
                items[i].text_capacity = selection.text_capacity;
            }
            result = engine_.start_multi_get(group.peer, binding, transaction, esphome::millis(), outbound);
        }
        if (result != RmiStartResult::STARTED) return false;
        *slot = {true, transaction, group_index};
        for (std::size_t i = 0; i < outbound.count; ++i) {
            const auto &frame = outbound.frames[i];
            if (parent_->get_transport()->send_data(frame.can_id, true, false,
                    std::vector<uint8_t>(frame.data, frame.data + frame.length)) != esphome::canbus::ERROR_OK) {
                engine_.local_failure(transaction, RmiLocalCause::TRANSPORT_SEND_FAILED);
                drain_();
                return false;
            }
        }
        return true;
    }
    bool cancel(uint16_t group_index) {
        if (dispatching_) return false;
        for (const auto &active : active_) if (active.used && active.group == group_index) {
            engine_.expire(esphome::millis());
            const bool cancelled = engine_.cancel(active.transaction);
            drain_();
            return cancelled;
        }
        return false;
    }
    void on_can_frame(uint32_t can_id, bool extended, bool rtr, const std::vector<uint8_t> &data) override {
        if (!started_ || is_failed() || dispatching_) return;
        engine_.feed(can_id, extended, rtr, data.data(), data.size(), esphome::millis());
        drain_();
    }
    bool copy_reported(uint16_t index, Sample &out) const {
        return index < selections_.size() && selections_[index].cache &&
            selections_[index].read_part == RmiGetType::ACTUAL && store_.copy(selections_[index].source, out);
    }
    bool copy_descriptor(uint16_t index, Descriptor &out) const {
        return index < selections_.size() && selections_[index].cache &&
            selections_[index].read_part != RmiGetType::ACTUAL &&
            descriptor_store_.copy(selections_[index].source, selections_[index].read_part, out);
    }
    bool copy_for_serve(uint16_t index, uint64_t commit_id, Sample &out) const {
        return index < selections_.size() && selections_[index].expose && copy_reported(index, out) &&
            commit_id != 0 && out.commit_id == commit_id;
    }
    bool copy_outcome(uint16_t group_index, RmiOutcome &out) const {
        if (group_index >= outcomes_.size() || !outcomes_[group_index].present) return false;
        out = outcomes_[group_index].value;
        return true;
    }

 private:
    static void mark_local_failure_(RmiOutcome &outcome, RmiLocalCause cause) {
        outcome.status = RmiOutcomeStatus::ERROR;
        outcome.origin = RmiOutcomeOrigin::LOCAL;
        outcome.local_cause = cause;
        outcome.remote_error_known = false;
        outcome.remote_error = RmiWireError::UNKNOWN_OPCODE;
        outcome.remote_error_code = 0;
    }

    void drain_() {
        if (dispatching_) return;
        RmiOutcome outcome;
        while (engine_.pop_outcome(outcome)) {
            Active *active = nullptr;
            for (auto &entry : active_) if (entry.used && entry.transaction == outcome.transaction) active = &entry;
            std::array<uint64_t, 32> accepted_ids{};
            std::array<bool, 32> accepted{};
            uint16_t callback_first = 0;
            uint16_t callback_count = 0;
            if (active) {
                const auto &group = groups_[active->group];
                const auto &first = selections_[group.first];
                if (outcome.status == RmiOutcomeStatus::OK) {
                    std::size_t length = 0;
                    const auto *payload = engine_.completed_payload(outcome.session_index, length);
                    std::size_t count = 0;
                    const auto *values = engine_.completed_values(outcome.session_index, count);
                    const std::size_t expected_count = first.read_part == RmiGetType::ACTUAL ? group.count : 4;
                    bool valid = payload != nullptr && values != nullptr && count == expected_count;
                    for (std::size_t i = 0; valid && i < count; ++i) {
                        valid = values[i].encoded_length != 0 &&
                            values[i].encoded_offset <= length &&
                            values[i].encoded_length <= length - values[i].encoded_offset;
                    }
                    const RawStateOrigin origin{outcome.can_id, outcome.extended, outcome.remote_transmission_request};
                    if (!valid) {
                        mark_local_failure_(outcome, RmiLocalCause::MALFORMED_REPLY);
                    } else if (first.read_part != RmiGetType::ACTUAL) {
                        if (first.cache) {
                            std::array<RepresentationValue, 4> descriptor_values{};
                            for (std::size_t j = 0; j < 4; ++j)
                                descriptor_values[j] = copy_read_value(values[j], payload);
                            const auto result = descriptor_store_.commit(
                                {first.source, first.read_part}, descriptor_values, outcome.received_ms, origin);
                            if (!result.stored())
                                mark_local_failure_(outcome, store_commit_is_exhausted(result.status)
                                    ? RmiLocalCause::IDENTITY_EXHAUSTED : RmiLocalCause::STORE_REJECTED);
                        }
                    } else {
                        bool persistence_failed = false;
                        RmiLocalCause failure_cause = RmiLocalCause::STORE_REJECTED;
                        for (std::size_t i = 0; i < group.count; ++i) {
                            const auto &selection = selections_[group.first + i];
                            if (!selection.cache) continue;
                            const RepresentationValue canonical = copy_read_value(values[i], payload);
                            const auto result = store_.commit(selection.source, canonical, outcome.received_ms, origin);
                            if (result.stored() && result.commit_id != 0) {
                                accepted[i] = true;
                                accepted_ids[i] = result.commit_id;
                            } else {
                                persistence_failed = true;
                                if (store_commit_is_exhausted(result.status))
                                    failure_cause = RmiLocalCause::IDENTITY_EXHAUSTED;
                            }
                        }
                        if (persistence_failed) mark_local_failure_(outcome, failure_cause);
                        callback_first = group.first;
                        callback_count = group.count;
                    }
                }
                outcomes_[active->group] = {true, outcome};
            }
            if (callback_count != 0) {
                dispatching_ = true;
                for (std::size_t i = 0; i < callback_count; ++i) {
                    if (!accepted[i]) continue;
                    const auto &selection = selections_[callback_first + i];
                    if (!selection.expose) continue;
                    for (std::size_t j = 0; j < callback_count_; ++j)
                        callbacks_[j].callback(callbacks_[j].context, uint16_t(callback_first + i), accepted_ids[i]);
                }
                dispatching_ = false;
            }
            if (active) *active = Active{};
            engine_.release(outcome.session_index);
        }
    }

    struct Active { bool used = false; uint32_t transaction = 0; uint16_t group = 0; };
    struct CallbackEntry { Callback callback = nullptr; void *context = nullptr; };
    struct RetainedOutcome { bool present = false; RmiOutcome value{}; };
    ZehnderComfoAirQ *parent_ = nullptr;
    RmiEngine<ZEHNDER_READ_SESSION_CAPACITY, ZEHNDER_READ_DESTINATION_CAPACITY, ZEHNDER_READ_REPLY_CAPACITY> engine_{};
    ReportedStore<ZEHNDER_READ_CACHE_CAPACITY, ZEHNDER_READ_SAMPLE_CAPACITY> store_{};
    DescriptorStore<ZEHNDER_READ_DESCRIPTOR_CAPACITY, ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY> descriptor_store_{};
    std::array<ReadSelection, ZEHNDER_READ_SELECTION_CAPACITY> selections_{};
    std::array<ReadGroup, ZEHNDER_READ_GROUP_CAPACITY> groups_{};
    std::array<Active, ZEHNDER_READ_SESSION_CAPACITY> active_{};
    std::array<RetainedOutcome, ZEHNDER_READ_GROUP_CAPACITY> outcomes_{};
    std::array<CallbackEntry, ZEHNDER_READ_CALLBACK_CAPACITY> callbacks_{};
    std::size_t callback_count_ = 0;
    uint32_t transaction_ = 0;
    bool configured_ = false, started_ = false, dispatching_ = false;
};

class ReportedTrigger : public esphome::Trigger<uint16_t, uint64_t> {
 public:
    explicit ReportedTrigger(ZehnderComfoAirRead *parent) {
        parent->add_reported_callback([](void *context, uint16_t index, uint64_t commit) {
            static_cast<ReportedTrigger *>(context)->trigger(index, commit);
        }, this);
    }
};
}  // namespace zehnder_comfoair_q
