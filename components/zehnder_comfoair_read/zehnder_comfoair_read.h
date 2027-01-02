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

#if defined(ZEHNDER_RAW_STATE_TEST_ACCESS)
// Test-build-only privileged fixture bridge for the configured read component.
// The guard must be defined for every translation unit of the test executable
// before any header inclusion and must never be defined by production/SDK.
struct ReadPrivilegedTestFixture;
#endif

class ZehnderComfoAirRead : public esphome::Component, public CanFrameListener, public CommandSequenceGuard {
 public:
    using Sample = ReportedSample<ZEHNDER_READ_SAMPLE_CAPACITY>;
    using Descriptor = DescriptorSample<ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY>;
    using Callback = void (*)(void *, uint16_t, uint64_t);
    void set_parent(ZehnderComfoAirQ *parent) { parent_ = parent; }
    bool set_timeout_ms(uint32_t duration) { return !started_ && read_timeout_supported(duration); }
    bool configure(const std::vector<ReadSelection> &selection, const std::vector<ReadGroup> &groups) {
        if (configured_ || started_ || is_failed() || selection.size() != selections_.size() ||
            groups.size() != groups_.size())
            return false;
        // Validate every public selection and group against the shared runtime
        // admission projection before touching stores, listeners or active state.
        for (std::size_t i = 0; i < selection.size(); ++i) {
            if (!ReadSourcePolicy::valid(selection[i].source) ||
                !read_part_supported(selection[i].read_part) ||
                (selection[i].expose && !selection[i].cache))
                return false;
            if (!read_operation_admitted(selection[i].source.unit, selection[i].source.subunit,
                                         selection[i].source.property, selection[i].representation,
                                         static_cast<uint8_t>(selection[i].read_part), selection[i].text_capacity))
                return false;
            if (selection[i].read_part != RmiGetType::ACTUAL && selection[i].expose) return false;
            for (std::size_t other = 0; other < i; ++other) {
                if (selection[other].source == selection[i].source &&
                    selection[other].read_part == selection[i].read_part)
                    return false;
            }
        }
        std::size_t expected_first = 0;
        for (std::size_t i = 0; i < groups.size(); ++i) {
            const auto &group = groups[i];
            if (group.peer < 1 || group.peer > 0x3F || group.count == 0 || group.count > READ_GROUP_MEMBER_LIMIT ||
                (!group.multi_get && group.count != 1) || group.first != expected_first ||
                std::size_t(group.first) + group.count > selection.size())
                return false;
            expected_first += group.count;
            if (group.multi_get) {
                if (group.count > ZEHNDER_READ_BATCH_CAPACITY) return false;
                std::array<uint8_t, READ_GROUP_MEMBER_LIMIT> units{};
                std::array<uint8_t, READ_GROUP_MEMBER_LIMIT> subunits{};
                std::array<uint8_t, READ_GROUP_MEMBER_LIMIT> properties{};
                for (std::size_t j = group.first; j < std::size_t(group.first) + group.count; ++j) {
                    const auto &item = selection[j];
                    if (item.source.peer != group.peer || item.read_part != RmiGetType::ACTUAL) return false;
                    if (!read_multi_get_member_admitted(item.source.unit, item.source.subunit, item.source.property,
                                                        item.representation,
                                                        static_cast<uint8_t>(RmiGetType::ACTUAL),
                                                        item.text_capacity))
                        return false;
                    const std::size_t offset = j - group.first;
                    units[offset] = item.source.unit;
                    subunits[offset] = item.source.subunit;
                    properties[offset] = item.source.property;
                }
                if (!read_multi_get_scope_admitted(units.data(), subunits.data(), properties.data(), group.count))
                    return false;
            } else if (selection[group.first].source.peer != group.peer) {
                return false;
            }
        }
        if (expected_first != selection.size()) return false;
        std::array<ReadSelection, ZEHNDER_READ_CACHE_CAPACITY> cached{};
        std::array<ReadSelection, ZEHNDER_READ_DESCRIPTOR_CAPACITY> descriptors{};
        std::size_t cache_count = 0;
        std::size_t descriptor_count = 0;
        for (std::size_t i = 0; i < selection.size(); ++i) {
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
        for (std::size_t i = 0; i < groups.size(); ++i) groups_[i] = groups[i];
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
            std::array<RmiMultiGetBindingItem, READ_GROUP_MEMBER_LIMIT> items{};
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
                engine_.local_failure(transaction, RmiLocalCause::TRANSPORT_SEND_FAILED, esphome::millis());
                drain_();
                return false;
            }
        }
        return true;
    }
    bool cancel(uint16_t group_index) {
        if (dispatching_) return false;
        for (const auto &active : active_) if (active.used && active.group == group_index) {
            const uint32_t now_ms = esphome::millis();
            engine_.expire(now_ms);
            const bool cancelled = engine_.cancel(active.transaction, now_ms);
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
#if defined(ZEHNDER_RAW_STATE_TEST_ACCESS)
    // Explicit test-build opt-in only: the P5 fixture bridge may reach the
    // configured ReportedStore and its wrapped shared P3 RawStateStore for
    // setup/observation; no production/default build defines the guard.
    friend struct ReadPrivilegedTestFixture;
#endif
    static void mark_local_failure_(RmiOutcome &outcome, RmiLocalCause cause, uint32_t completed_ms) {
        outcome.status = RmiOutcomeStatus::ERROR;
        outcome.origin = RmiOutcomeOrigin::LOCAL;
        outcome.local_cause = cause;
        outcome.remote_error_known = false;
        outcome.remote_error = RmiWireError::UNKNOWN_OPCODE;
        outcome.remote_error_code = 0;
        outcome.completed_ms = completed_ms;
    }

    void drain_() {
        if (dispatching_) return;
        RmiOutcome outcome;
        while (engine_.pop_outcome(outcome)) {
            Active *active = nullptr;
            for (auto &entry : active_) if (entry.used && entry.transaction == outcome.transaction) active = &entry;
            std::array<uint64_t, READ_GROUP_MEMBER_LIMIT> accepted_ids{};
            std::array<bool, READ_GROUP_MEMBER_LIMIT> accepted{};
            uint16_t callback_first = 0;
            uint16_t callback_count = 0;
            if (active) {
                const auto &group = groups_[active->group];
                const auto &first = selections_[group.first];
                if (outcome.status == RmiOutcomeStatus::OK) {
                    const RawStateOrigin origin{outcome.can_id, outcome.extended, outcome.remote_transmission_request};
                    if (!group.multi_get && outcome.kind == RmiRequestKind::GET) {
                        // Single GET: consume the canonical Type-selected reply
                        // presence/layout, never a 4-field placeholder.
                        RmiGetReply reply;
                        bool valid = engine_.decode_completed_get(outcome.session_index, reply) == RmiCodecStatus::OK &&
                            reply.read_part == static_cast<uint8_t>(first.read_part);
                        if (valid && first.read_part == RmiGetType::ACTUAL) {
                            valid = reply.has_actual && !reply.has_range && !reply.has_step &&
                                reply.actual.representation == first.representation;
                            if (valid && first.cache) {
                                const auto result =
                                    store_.commit(first.source, reply.actual, outcome.received_ms, origin);
                                if (result.stored() && result.commit_id != 0) {
                                    accepted[0] = true;
                                    accepted_ids[0] = result.commit_id;
                                    callback_first = group.first;
                                    callback_count = 1;
                                } else {
                                    mark_local_failure_(outcome, store_commit_is_exhausted(result.status)
                                        ? RmiLocalCause::IDENTITY_EXHAUSTED : RmiLocalCause::STORE_REJECTED,
                                        esphome::millis());
                                }
                            }
                        } else if (valid) {
                            const bool expect_range = first.read_part == RmiGetType::RANGE;
                            const bool expect_step = first.read_part == RmiGetType::STEP;
                            valid = !reply.has_actual && reply.has_range == expect_range &&
                                reply.has_step == expect_step &&
                                (expect_range
                                    ? (reply.minimum.representation == first.representation &&
                                       reply.maximum.representation == first.representation)
                                    : (reply.step.representation == first.representation));
                            if (valid && first.cache) {
                                const auto result = descriptor_store_.commit(
                                    {first.source, first.read_part}, reply, outcome.received_ms, origin);
                                if (!result.stored())
                                    mark_local_failure_(outcome, store_commit_is_exhausted(result.status)
                                        ? RmiLocalCause::IDENTITY_EXHAUSTED : RmiLocalCause::STORE_REJECTED,
                                        esphome::millis());
                            }
                        }
                        if (!valid) mark_local_failure_(outcome, RmiLocalCause::MALFORMED_REPLY, esphome::millis());
                    } else if (group.multi_get && outcome.kind == RmiRequestKind::MULTI_GET) {
                        std::size_t length = 0;
                        const auto *payload = engine_.completed_payload(outcome.session_index, length);
                        std::size_t count = 0;
                        const auto *values = engine_.completed_values(outcome.session_index, count);
                        bool valid = payload != nullptr && values != nullptr && count == group.count;
                        for (std::size_t i = 0; valid && i < count; ++i) {
                            valid = values[i].encoded_length != 0 &&
                                values[i].encoded_offset <= length &&
                                values[i].encoded_length <= length - values[i].encoded_offset;
                        }
                        if (!valid) {
                            mark_local_failure_(outcome, RmiLocalCause::MALFORMED_REPLY, esphome::millis());
                        } else {
                            std::array<ReadSource, READ_GROUP_MEMBER_LIMIT> cached_sources{};
                            std::array<RepresentationValue, READ_GROUP_MEMBER_LIMIT> cached_values{};
                            std::array<std::size_t, READ_GROUP_MEMBER_LIMIT> cached_indices{};
                            std::size_t cached_count = 0;
                            for (std::size_t i = 0; i < group.count; ++i) {
                                const auto &selection = selections_[group.first + i];
                                if (!selection.cache) continue;
                                cached_sources[cached_count] = selection.source;
                                cached_values[cached_count] = copy_read_value(values[i], payload);
                                cached_indices[cached_count] = i;
                                ++cached_count;
                            }
                            if (cached_count != 0) {
                                std::array<uint64_t, READ_GROUP_MEMBER_LIMIT> group_ids{};
                                const auto result = store_.commit_group(cached_sources.data(), cached_values.data(),
                                    cached_count, outcome.received_ms, origin, group_ids.data());
                                if (result.stored()) {
                                    for (std::size_t i = 0; i < cached_count; ++i) {
                                        accepted[cached_indices[i]] = true;
                                        accepted_ids[cached_indices[i]] = group_ids[i];
                                    }
                                    callback_first = group.first;
                                    callback_count = group.count;
                                } else {
                                    mark_local_failure_(outcome,
                                        store_commit_is_exhausted(result.status) ? RmiLocalCause::IDENTITY_EXHAUSTED
                                                                                : RmiLocalCause::STORE_REJECTED,
                                        esphome::millis());
                                }
                            }
                        }
                    } else {
                        mark_local_failure_(outcome, RmiLocalCause::MALFORMED_REPLY, esphome::millis());
                    }
                }
                outcomes_[active->group] = {true, outcome};
            }
            if (callback_count != 0 && outcome.status == RmiOutcomeStatus::OK) {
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
