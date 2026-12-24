#pragma once
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/automation.h"
#include "esphome/components/zehnder_comfoair_q/zehnder_comfoair_q.h"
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
            if (group.count == 0 || (group.multi_get && group.count > RMI_MAX_MULTI_GET_ITEMS) ||
                (!group.multi_get && group.count != 1) ||
                std::size_t(group.first) + group.count > selections_.size()) return false;
            for (std::size_t j = group.first; j < std::size_t(group.first) + group.count; ++j)
                if (selections_[j].source.peer != group.peer ||
                    (group.multi_get && selections_[j].read_part != RmiGetType::ACTUAL)) return false;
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
    uint8_t reserve_command_sequence(uint8_t preferred, uint32_t now) override {
        uint8_t sequence = preferred;
        // Capacity includes the actual legacy destination and reserves its lane.
        const bool ok = engine_.sequence_allocator().reserve_legacy(1, preferred, now, sequence);
        if (!ok) { mark_failed(); }
        return sequence;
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
        const uint32_t transaction = ++transaction_;
        RmiOutbound outbound;
        RmiStartResult result;
        if (!group.multi_get) {
            const auto &selection = selections_[group.first];
            const auto &source = selection.source;
            result = engine_.start_get(group.peer, {source.unit, source.subunit, source.property, selection.read_part},
                selection.representation, selection.text_capacity, transaction, esphome::millis(), outbound);
        } else {
            RmiMultiGetBinding binding;
            binding.count = uint8_t(group.count);
            for (std::size_t i = 0; i < group.count; ++i) {
                const auto &selection = selections_[group.first + i];
                binding.items[i] = {selection.source.unit, selection.source.subunit, selection.source.property,
                    selection.representation, uint8_t(RmiGetType::ACTUAL), selection.text_capacity};
            }
            result = engine_.start_multi_get(group.peer, binding, transaction, esphome::millis(), outbound);
        }
        if (result != RmiStartResult::STARTED) return false;
        *slot = {true, transaction, group_index};
        for (std::size_t i = 0; i < outbound.count; ++i) {
            const auto &frame = outbound.frames[i];
            if (parent_->get_transport()->send_data(frame.can_id, true, false,
                    std::vector<uint8_t>(frame.data, frame.data + frame.length)) != esphome::canbus::ERROR_OK) {
                engine_.cancel(transaction);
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
        return index < selections_.size() && selections_[index].cache && selections_[index].read_part == RmiGetType::ACTUAL &&
            store_.copy(selections_[index].source, out);
    }
    bool copy_descriptor(uint16_t index, Descriptor &out) const {
        return index < selections_.size() && selections_[index].cache && selections_[index].read_part != RmiGetType::ACTUAL &&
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
    void drain_() {
        if (dispatching_) return;
        RmiOutcome outcome;
        while (engine_.pop_outcome(outcome)) {
            Active *active = nullptr;
            for (auto &entry : active_) if (entry.used && entry.transaction == outcome.transaction) active = &entry;
            if (active && outcome.status == RmiOutcomeStatus::OK) {
                const auto &group = groups_[active->group];
                std::size_t length = 0;
                const auto *payload = engine_.completed_payload(outcome.session_index, length);
                std::size_t count = 0;
                const auto *values = engine_.completed_values(outcome.session_index, count);
                const auto &first = selections_[group.first];
                bool valid = payload && values && count == (first.read_part == RmiGetType::ACTUAL ? group.count : 4);
                for (std::size_t i = 0; valid && i < count; ++i)
                    valid = std::size_t(values[i].encoded_offset) + values[i].encoded_length <= length;
                if (!valid) {
                    outcome.status = RmiOutcomeStatus::ERROR;
                    outcome.error = RmiError::MALFORMED;
                } else {
                    const uint64_t commit = ++commit_id_;
                    if (first.read_part != RmiGetType::ACTUAL) {
                        if (first.cache)
                            descriptor_store_.commit(first.source, first.read_part, values, count, payload, length,
                                outcome.received_ms, outcome.can_id, commit);
                    } else for (std::size_t i = 0; i < group.count; ++i) {
                        const auto &selection = selections_[group.first + i];
                        // Boundaries and typed values come from the one executor decode.
                        const auto &value = values[i];
                        if (selection.cache)
                            store_.commit(selection.source, value, payload + value.encoded_offset, value.encoded_length,
                                outcome.received_ms, outcome.can_id, commit);
                    }
                    dispatching_ = true;
                    for (std::size_t i = 0; i < group.count; ++i)
                        if (selections_[group.first + i].expose)
                            for (std::size_t j = 0; j < callback_count_; ++j)
                                callbacks_[j].callback(callbacks_[j].context, uint16_t(group.first + i), commit);
                    dispatching_ = false;
                }
            }
            if (active) {
                outcomes_[active->group] = {true, outcome};
                *active = Active{};
            }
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
    uint64_t commit_id_ = 0;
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
