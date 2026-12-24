#pragma once
#include <vector>
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/automation.h"
#include "esphome/components/zehnder_comfoair_rmi/zehnder_comfoair_rmi.h"
#include "reported_store.h"

#ifndef ZEHNDER_READ_SELECTION_CAPACITY
#define ZEHNDER_READ_SELECTION_CAPACITY 0
#define ZEHNDER_READ_GROUP_CAPACITY 0
#define ZEHNDER_READ_CACHE_CAPACITY 0
#define ZEHNDER_READ_SAMPLE_CAPACITY 0
#define ZEHNDER_READ_CALLBACK_CAPACITY 0
#endif
#ifndef ZEHNDER_READ_DESCRIPTOR_CAPACITY
#define ZEHNDER_READ_DESCRIPTOR_CAPACITY 0
#define ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY 0
#endif
#ifndef ZEHNDER_READ_BITMAP_CAPACITY
#define ZEHNDER_READ_BITMAP_CAPACITY 0
#define ZEHNDER_READ_BITMAP_BYTES_CAPACITY 0
#endif

#ifndef ZEHNDER_READ_TIMER_EVALUATION_CAPACITY
#define ZEHNDER_READ_TIMER_EVALUATION_CAPACITY 0
#define ZEHNDER_READ_TIMER_EVALUATION_BYTES_CAPACITY 0
#endif

#ifndef ZEHNDER_READ_LOG_CAPACITY
#define ZEHNDER_READ_LOG_CAPACITY 0
#define ZEHNDER_READ_LOG_BYTES_CAPACITY 0
#endif

namespace zehnder_comfoair_q {
struct ReadOperationOutcome {
    ReadTarget target{};
    RmiOutcome result{};
    ReadObligation obligation = ReadObligation::NONE;
    bool attempted = false;
};

class ZehnderComfoAirRead : public esphome::Component, public RmiConsumer {
 public:
    using Sample = ReportedSample<ZEHNDER_READ_SAMPLE_CAPACITY>;
    using Descriptor = DescriptorSample<ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY>;
    using Bitmap = BitmapSample<ZEHNDER_READ_BITMAP_BYTES_CAPACITY>;
    using TimerEvaluation = TimerEvaluationSample<ZEHNDER_READ_TIMER_EVALUATION_BYTES_CAPACITY>;
    using Log = LogSample<ZEHNDER_READ_LOG_BYTES_CAPACITY>;
    using Callback = void (*)(void *, uint16_t, uint64_t);
    void set_parent(ZehnderComfoAirRmi *parent) { parent_ = parent; }
    bool set_timeout_ms(uint32_t duration) { return !started_ && read_timeout_supported(duration); }
    bool configure(const std::vector<ReadSelection> &selection, const std::vector<ReadGroup> &groups) {
        if (configured_ || selection.size() != selections_.size() || groups.size() != groups_.size()) return false;
        // Validate the complete configuration before publishing selections, groups,
        // outcomes or partition state. A failure leaves the reader untouched.
        for (std::size_t i = 0; i < selection.size(); ++i) {
            if (!valid_selection_(selection[i])) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (selection[i].target == selection[j].target) return false;
        }
        for (std::size_t i = 0; i < groups.size(); ++i)
            if (!read_group_valid(selection.data(), selection.size(), groups[i])) return false;
        if (!results_.configure(selection.data(), selection.size())) return false;
        for (std::size_t i = 0; i < selection.size(); ++i) selections_[i] = selection[i];
        for (std::size_t i = 0; i < groups.size(); ++i) groups_[i] = groups[i];
        configured_ = true;
        if (!groups_.empty()) {
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
            if (parent_ == nullptr || !parent_->bind_consumer(this, RmiConsumerKind::READ, ZEHNDER_RMI_READ_SESSION_CAPACITY)) {
                configured_ = false;
                return false;
            }
#else
            configured_ = false;
            return false;
#endif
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
        if (!configured_ || !parent_) mark_failed();
    }
    void loop() override {
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (parent_ && !dispatching_) parent_->poll();
#endif
    }
    // Existing property-only group overload. It never starts a bitmap group.
    bool request(uint16_t group_index) {
        if (!property_group_(group_index)) return false;
        return request_group_(group_index);
    }
    // Tagged selection/identity entry points. No zero-argument or first-bitmap
    // helper exists; every bitmap request names a typed peer target or selection.
    bool request_selection(uint16_t selection_index) {
        uint16_t group = 0;
        return find_group_for_selection_(selection_index, group) && request_group_(group);
    }
    bool request(const ReadTarget &target) {
        uint16_t group = 0;
        return find_group_for_target_(target, group) && request_group_(group);
    }
    // Identity requests never infer a grouped operation from a selected member.
    bool request(const ReadSource &source, RmiGetType part) {
        uint16_t group = 0;
        return find_single_group_(source, part, group) && request_group_(group);
    }
    bool request_error_bitmap(const ErrorBitmapTarget &target) {
        return request(ReadTarget::for_error_bitmap(target.peer));
    }
    bool request_timer_evaluation(const TimerTarget &target, TimerEvaluationIntent intent) {
        if (!timer_evaluation_intent_valid(intent)) return false;
        uint16_t group = 0;
        return find_group_for_target_(ReadTarget::for_timer_evaluation(target), group) &&
               request_group_(group, intent);
    }
    bool request_log(const LogTarget &target, LogTraversalIntent intent) {
        if (intent!=LogTraversalIntent::ACKNOWLEDGE_POSSIBLE_MARKER_WRITE) return false;
        uint16_t group=0;
        return find_group_for_target_(ReadTarget::for_log(target),group) &&
            request_group_(group,TimerEvaluationIntent::NOT_AUTHORIZED,intent);
    }
    bool cancel_log(const LogTarget &target) {
        uint16_t group=0;return find_group_for_target_(ReadTarget::for_log(target),group) && cancel(group);
    }
    bool copy_log(const LogTarget &target, Log &out) const {
        uint16_t index=0;
        return find_target_selection_(ReadTarget::for_log(target),index) && selections_[index].cache && results_.copy_log(target,out);
    }
    bool copy_log_for_serve(uint16_t index,uint64_t commit,Log &out) const {
        return index<selections_.size() && selections_[index].target.operation==ReadOperationKind::LOG &&
            selections_[index].cache && selections_[index].expose && commit &&
            results_.copy_log(selections_[index].target.log,out) && out.commit_id==commit;
    }
    bool cancel_timer_evaluation(const TimerTarget &target) {
        uint16_t group = 0;
        return find_group_for_target_(ReadTarget::for_timer_evaluation(target), group) && cancel(group);
    }
    bool copy_timer_evaluation(const TimerTarget &target, TimerEvaluation &out) const {
        uint16_t index = 0;
        return find_target_selection_(ReadTarget::for_timer_evaluation(target), index) &&
               selections_[index].cache && results_.copy_timer_evaluation(target, out);
    }
    bool copy_timer_evaluation_for_serve(uint16_t index, uint64_t commit, TimerEvaluation &out) const {
        return index < selections_.size() && selections_[index].target.operation == ReadOperationKind::TIMER_EVALUATION &&
               selections_[index].cache && selections_[index].expose && commit != 0 &&
               results_.copy_timer_evaluation(selections_[index].target.timer_evaluation, out) && out.commit_id == commit;
    }
    bool copy_reported(const ReadSource &source, Sample &out) const {
        uint16_t index = 0;
        return find_selection_(source, RmiGetType::ACTUAL, index) && copy_reported(index, out);
    }
    bool copy_descriptor(const ReadSource &source, RmiGetType part, Descriptor &out) const {
        uint16_t index = 0;
        return part != RmiGetType::ACTUAL && find_selection_(source, part, index) && copy_descriptor(index, out);
    }
    bool copy_outcome(const ReadSource &source, RmiGetType part, RmiOutcome &out) const {
        uint16_t group = 0;
        return find_single_group_(source, part, group) && copy_outcome_group_(group, out);
    }
    bool cancel(uint16_t group_index) {
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (!parent_ || dispatching_) return false;
        for (const auto &active : active_)
            if (active.used && active.group == group_index) return parent_->cancel_(this, active.transaction);
#endif
        (void) group_index;
        return false;
    }
    bool copy_reported(uint16_t index, Sample &out) const {
        if (index >= selections_.size()) return false;
        const auto &entry = selections_[index];
        if (entry.target.operation != ReadOperationKind::PROPERTY || !entry.cache ||
            entry.target.property.part != RmiGetType::ACTUAL) return false;
        return results_.copy_property(entry.target.property, out);
    }
    bool copy_descriptor(uint16_t index, Descriptor &out) const {
        if (index >= selections_.size()) return false;
        const auto &entry = selections_[index];
        if (entry.target.operation != ReadOperationKind::PROPERTY || !entry.cache ||
            entry.target.property.part == RmiGetType::ACTUAL) return false;
        return results_.copy_descriptor(entry.target.property, out);
    }
    bool copy_for_serve(uint16_t index, uint64_t commit_id, Sample &out) const {
        return index < selections_.size() && selections_[index].expose && copy_reported(index, out) &&
            commit_id != 0 && out.commit_id == commit_id;
    }
    bool copy_error_bitmap(const ErrorBitmapTarget &target, Bitmap &out) const {
        uint16_t index = 0;
        if (!find_target_selection_(ReadTarget::for_error_bitmap(target.peer), index)) return false;
        if (!selections_[index].cache) return false;
        return results_.copy_bitmap(target, out);
    }
    bool copy_error_bitmap(const ErrorBitmapTarget &target, uint64_t commit_id, Bitmap &out) const {
        return commit_id != 0 && copy_error_bitmap(target, out) && out.commit_id == commit_id;
    }
    bool copy_error_bitmap_for_serve(uint16_t selection_index, uint64_t commit_id, Bitmap &out) const {
        if (selection_index >= selections_.size() || commit_id == 0) return false;
        const auto &entry = selections_[selection_index];
        if (entry.target.operation != ReadOperationKind::ERROR_BITMAP || !entry.cache || !entry.expose)
            return false;
        return results_.copy_bitmap(entry.target.error_bitmap, out) && out.commit_id == commit_id;
    }
    // Generic tagged outcome accessor plus the property-only group overload.
    bool copy_outcome(const ReadTarget &target, RmiOutcome &out) const {
        uint16_t group = 0;
        return find_group_for_target_(target, group) && copy_outcome_group_(group, out);
    }
    bool copy_outcome(uint16_t group_index, RmiOutcome &out) const {
        if (!property_group_(group_index)) return false;
        return copy_outcome_group_(group_index, out);
    }
    bool copy_error_bitmap_outcome(const ErrorBitmapTarget &target, RmiOutcome &out) const {
        return copy_outcome(ReadTarget::for_error_bitmap(target.peer), out);
    }
    bool copy_selection(uint16_t index, ReadSelection &out) const {
        if (!configured_ || index >= selections_.size()) return false;
        out = selections_[index];
        return true;
    }
    // Returns the selected contract even when the last attempt failed. Success
    // never discharges SERVER_LOOKUP_REQUIRED or latches a known-ready state.
    bool copy_operation_outcome(const ReadTarget &target, ReadOperationOutcome &out) const {
        uint16_t index = 0;
        RmiOutcome result;
        if (!configured_ || !find_target_selection_(target, index) || !copy_outcome(target, result)) return false;
        uint16_t group=0;if (!find_group_for_target_(target,group)) return false;
        out = {target, result, selections_[index].obligation, outcomes_[group].attempted};
        return true;
    }
 private:
    static bool valid_selection_(const ReadSelection &entry) {
        if (!read_obligation_valid(entry)) return false;
        if (entry.expose && !entry.cache) return false;
        if (entry.target.operation==ReadOperationKind::LOG) return log_selection_valid(entry);
        if (!(entry.target.log==LogTarget{}) || entry.log_text_capacity) return false;
        if (entry.target.operation == ReadOperationKind::TIMER_EVALUATION) {
            const auto &source = entry.target.property.source;
            return timer_target_valid(entry.target.timer_evaluation) && !source.peer && !source.unit &&
                   !source.subunit && !source.property && entry.target.property.part == RmiGetType::ACTUAL &&
                   !entry.target.error_bitmap.peer && entry.property_options.representation == Representation::UNKNOWN &&
                   !entry.property_options.text_capacity;
        }
        const auto &timer = entry.target.timer_evaluation;
        if (timer.peer || timer.subunit || timer.index) return false;
        if (entry.target.operation == ReadOperationKind::ERROR_BITMAP) {
            const auto &source = entry.target.property.source;
            return source.peer == 0 && source.unit == 0 && source.subunit == 0 && source.property == 0 &&
                   entry.target.property.part == RmiGetType::ACTUAL &&
                   entry.property_options.representation == Representation::UNKNOWN &&
                   entry.property_options.text_capacity == 0 && entry.target.error_bitmap.peer >= 1 &&
                   entry.target.error_bitmap.peer <= 63;
        }
        if (entry.target.error_bitmap.peer != 0) return false;
        if (entry.target.operation!=ReadOperationKind::PROPERTY) return false;
        const auto &source = entry.target.property.source;
        if (source.peer < 1 || source.peer > 63) return false;
        const auto part = entry.target.property.part;
        if (!read_part_supported(part)) return false;
        const auto representation = entry.property_options.representation;
        if (!representation_known(representation)) return false;
        if (representation == Representation::TEXT) {
            return part == RmiGetType::ACTUAL && entry.property_options.text_capacity != 0;
        }
        if (entry.property_options.text_capacity != 0 || representation_width(representation) == 0) return false;
        return part == RmiGetType::ACTUAL ||
               !entry.cache || representation_width(representation) * 4 <= ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY;
    }
    bool property_group_(uint16_t group_index) const {
        if (group_index >= groups_.size()) return false;
        const auto &group = groups_[group_index];
        if (group.count == 0 || std::size_t(group.first) + group.count > selections_.size()) return false;
        for (std::size_t j = group.first; j < std::size_t(group.first) + group.count; ++j)
            if (selections_[j].target.operation != ReadOperationKind::PROPERTY) return false;
        return true;
    }
    bool request_group_(uint16_t group_index, TimerEvaluationIntent intent = TimerEvaluationIntent::NOT_AUTHORIZED,
                        LogTraversalIntent log_intent = LogTraversalIntent::NOT_AUTHORIZED) {
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (!started_ || is_failed() || dispatching_ || group_index >= groups_.size()) return false;
        const auto &group = groups_[group_index];
        if (selections_[group.first].target.operation==ReadOperationKind::LOG &&
            log_intent!=LogTraversalIntent::ACKNOWLEDGE_POSSIBLE_MARKER_WRITE) return false;
        if (selections_[group.first].target.operation == ReadOperationKind::TIMER_EVALUATION &&
            !timer_evaluation_intent_valid(intent)) return false;
        parent_->poll();
        for (const auto &active : active_)
            if (active.used && active.group == group_index) return false;
        Active *slot = nullptr;
        for (auto &active : active_) if (!active.used) { slot = &active; break; }
        if (slot == nullptr) return false;
        uint32_t transaction = 0;
        if (!parent_->allocate_transaction_(this, transaction)) return false;
        // Arm local group routing before the owner can transmit or call completion.
        *slot = {true, transaction, group_index};
        bool result;
        if (group.multi_get) {
            RmiMultiGetBinding binding;
            binding.count = uint8_t(group.count);
            for (std::size_t i = 0; i < group.count; ++i) {
                const auto &entry = selections_[group.first + i];
                const auto &source = entry.target.property.source;
                binding.items[i] = {source.unit, source.subunit, source.property,
                    entry.property_options.representation, uint8_t(RmiGetType::ACTUAL),
                    entry.property_options.text_capacity};
            }
            result = parent_->start_multi_get_(this, group.peer, binding, transaction);
        } else {
            const auto &entry = selections_[group.first];
            if (entry.target.operation == ReadOperationKind::LOG) {
                result = parent_->start_log_(this,entry.target.log,entry.log_text_capacity,transaction);
            } else if (entry.target.operation == ReadOperationKind::TIMER_EVALUATION) {
                result = parent_->start_timer_evaluation_(this, entry.target.timer_evaluation, transaction);
            } else if (entry.target.operation == ReadOperationKind::ERROR_BITMAP) {
                result = parent_->start_error_bitmap_(this, group.peer, RmiErrorBitmapRequest{}, transaction);
            } else {
                const auto &source = entry.target.property.source;
                result = parent_->start_get_(this, group.peer,
                    {source.unit, source.subunit, source.property, entry.target.property.part},
                    entry.property_options.representation, entry.property_options.text_capacity, transaction);
            }
        }
        if (!result) *slot = Active{};
        return result;
#else
        (void) group_index;
        (void) intent;
        (void) log_intent;
        return false;
#endif
    }
    bool find_selection_(const ReadSource &source, RmiGetType part, uint16_t &out) const {
        if (!read_part_supported(part)) return false;
        bool found = false;
        uint16_t selected = 0;
        for (std::size_t i = 0; i < selections_.size(); ++i) {
            const auto &entry = selections_[i];
            if (entry.target.operation != ReadOperationKind::PROPERTY ||
                !(entry.target.property.source == source) || entry.target.property.part != part) continue;
            if (found) return false;
            found = true; selected = uint16_t(i);
        }
        if (found) out = selected;
        return found;
    }
    bool find_single_group_(const ReadSource &source, RmiGetType part, uint16_t &out) const {
        uint16_t selected = 0;
        if (!find_selection_(source, part, selected)) return false;
        bool found = false;
        uint16_t group = 0;
        for (std::size_t i = 0; i < groups_.size(); ++i) {
            if (groups_[i].multi_get || groups_[i].count != 1 || groups_[i].first != selected) continue;
            if (found) return false;
            found = true; group = uint16_t(i);
        }
        if (found) out = group;
        return found;
    }
    bool find_target_selection_(const ReadTarget &target, uint16_t &out) const {
        bool found = false;
        uint16_t selected = 0;
        for (std::size_t i = 0; i < selections_.size(); ++i) {
            if (!(selections_[i].target == target)) continue;
            if (found) return false;
            found = true; selected = uint16_t(i);
        }
        if (found) out = selected;
        return found;
    }
    bool find_group_for_selection_(uint16_t selection_index, uint16_t &out) const {
        if (selection_index >= selections_.size()) return false;
        bool found = false;
        uint16_t group = 0;
        for (std::size_t i = 0; i < groups_.size(); ++i) {
            if (groups_[i].multi_get || groups_[i].count != 1 || groups_[i].first != selection_index) continue;
            if (found) return false;
            found = true; group = uint16_t(i);
        }
        if (found) out = group;
        return found;
    }
    bool find_group_for_target_(const ReadTarget &target, uint16_t &out) const {
        uint16_t selection = 0;
        return find_target_selection_(target, selection) && find_group_for_selection_(selection, out);
    }
    bool copy_outcome_group_(uint16_t group_index, RmiOutcome &out) const {
        if (group_index >= outcomes_.size() || !outcomes_[group_index].present) return false;
        out = outcomes_[group_index].value;
        return true;
    }
    bool on_rmi_started(uint32_t transaction) override {
        for (auto &active : active_) if (active.used && active.transaction == transaction) { active.attempted=true;return true; }
        return false;
    }
    bool on_rmi_completed(const RmiOutcome &incoming, const uint8_t *payload, std::size_t length,
                               const ValidatedReadValue *values, std::size_t count) override {
        if (dispatching_) return false;
        RmiOutcome outcome = incoming;
        Active *active = nullptr;
        for (auto &entry : active_) if (entry.used && entry.transaction == outcome.transaction) active = &entry;
        if (!active) return false;
        if (outcome.status == RmiOutcomeStatus::OK) {
            const auto &group = groups_[active->group];
            const auto &first = selections_[group.first];
            const bool bitmap = first.target.operation == ReadOperationKind::ERROR_BITMAP;
            const bool timer = first.target.operation == ReadOperationKind::TIMER_EVALUATION;
            const bool log = first.target.operation == ReadOperationKind::LOG;
            bool valid = payload != nullptr && values != nullptr;
            if (valid && log) {
                valid=log_values_valid(first.target.log,first.log_text_capacity,values,count,payload,length);
            } else if (valid && timer) {
                valid = timer_evaluation_values_valid(values, count, payload, length);
            } else if (valid && bitmap) {
                valid = bitmap_values_valid(values, count, payload, length);
            } else if (valid) {
                valid = count == (first.target.property.part == RmiGetType::ACTUAL ? group.count : 4);
                for (std::size_t i = 0; valid && i < count; ++i)
                    valid = std::size_t(values[i].encoded_offset) + values[i].encoded_length <= length;
            }
            if (!valid) {
                outcome.status = RmiOutcomeStatus::ERROR;
                outcome.origin = RmiOutcomeOrigin::LOCAL;
                outcome.error = RmiError::MALFORMED;
            } else {
                const uint64_t commit = ++commit_id_;
                bool bitmap_committed = true;
                if (log) {
                    if (first.cache) bitmap_committed=results_.commit_log(first.target.log,values,count,payload,length,
                        outcome.received_ms,outcome.can_id,commit);
                } else if (timer) {
                    if (first.cache)
                        bitmap_committed = results_.commit_timer_evaluation(first.target.timer_evaluation, values, count,
                            payload, length, outcome.received_ms, outcome.can_id, commit);
                } else if (bitmap) {
                    if (first.cache)
                        bitmap_committed = results_.commit_bitmap(first.target.error_bitmap, values, count,
                            payload, length, outcome.received_ms, outcome.can_id, commit);
                } else if (first.target.property.part != RmiGetType::ACTUAL) {
                    if (first.cache)
                        results_.commit_descriptor(first.target.property, values, count, payload, length,
                            outcome.received_ms, outcome.can_id, commit);
                } else for (std::size_t i = 0; i < group.count; ++i) {
                    const auto &entry = selections_[group.first + i];
                    // Boundaries and typed values come from the one executor decode.
                    const auto &value = values[i];
                    if (entry.cache)
                        results_.commit_property(entry.target.property, value,
                            payload + value.encoded_offset, value.encoded_length,
                            outcome.received_ms, outcome.can_id, commit);
                }
                dispatching_ = true;
                if (bitmap || timer || log) {
                    // A successful cached bitmap commit notifies raw consumers
                    // independently of expose; expose gates serving only. Cache:false,
                    // error and uncommitted results never notify.
                    if (first.cache && bitmap_committed)
                        for (std::size_t j = 0; j < callback_count_; ++j)
                            callbacks_[j].callback(callbacks_[j].context, group.first, commit);
                } else {
                    for (std::size_t i = 0; i < group.count; ++i)
                        if (selections_[group.first + i].expose)
                            for (std::size_t j = 0; j < callback_count_; ++j)
                                callbacks_[j].callback(callbacks_[j].context, uint16_t(group.first + i), commit);
                }
                dispatching_ = false;
            }
        }
        if (active) {
            outcomes_[active->group] = {true, outcome, active->attempted};
            *active = Active{};
        }
        return true;
    }
    struct Active { bool used = false; uint32_t transaction = 0; uint16_t group = 0; bool attempted=false; };
    struct CallbackEntry { Callback callback = nullptr; void *context = nullptr; };
    struct RetainedOutcome { bool present = false; RmiOutcome value{}; bool attempted=false; };
    ZehnderComfoAirRmi *parent_ = nullptr;
    ReportedResultStore<ZEHNDER_READ_CACHE_CAPACITY, ZEHNDER_READ_SAMPLE_CAPACITY,
                        ZEHNDER_READ_DESCRIPTOR_CAPACITY, ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY,
                        ZEHNDER_READ_BITMAP_CAPACITY, ZEHNDER_READ_BITMAP_BYTES_CAPACITY,
                        ZEHNDER_READ_TIMER_EVALUATION_CAPACITY, ZEHNDER_READ_TIMER_EVALUATION_BYTES_CAPACITY,
                        ZEHNDER_READ_LOG_CAPACITY, ZEHNDER_READ_LOG_BYTES_CAPACITY> results_{};
    std::array<ReadSelection, ZEHNDER_READ_SELECTION_CAPACITY> selections_{};
    std::array<ReadGroup, ZEHNDER_READ_GROUP_CAPACITY> groups_{};
    std::array<Active, ZEHNDER_RMI_READ_SESSION_CAPACITY> active_{};
    std::array<RetainedOutcome, ZEHNDER_READ_GROUP_CAPACITY> outcomes_{};
    std::array<CallbackEntry, ZEHNDER_READ_CALLBACK_CAPACITY> callbacks_{};
    std::size_t callback_count_ = 0;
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
