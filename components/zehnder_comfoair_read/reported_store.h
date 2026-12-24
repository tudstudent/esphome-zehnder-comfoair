#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include "../zehnder_comfoair_rmi/representation.h"
#include "../zehnder_comfoair_rmi/rmi_read.h"
#include "../zehnder_comfoair_rmi/rmi_value.h"
#include "../zehnder_comfoair_rmi/rmi_timer.h"
#include "../zehnder_comfoair_rmi/rmi_log.h"

namespace zehnder_comfoair_q {
// A selected read is either an established property/descriptor operation or the
// one shared Q error bitmap operation. The tag keeps the two identities disjoint:
// a property can never equal a bitmap even with the same peer/unit/subunit/property.
enum class ReadOperationKind : uint8_t { PROPERTY = 0, ERROR_BITMAP = 1, TIMER_EVALUATION = 2, LOG = 3 };

struct PropertyTarget {
    ReadSource source{};
    RmiGetType part = RmiGetType::ACTUAL;
    bool operator==(const PropertyTarget &other) const {
        return source == other.source && part == other.part;
    }
};

// Fixed Q unit3/subunit1/op80 operation selected by an explicit peer only. There
// is no property, argument, representation, CN selector or raw opcode field.
struct ErrorBitmapTarget {
    uint8_t peer = 0;
    bool operator==(const ErrorBitmapTarget &other) const { return peer == other.peer; }
};

struct ReadTarget {
    ReadOperationKind operation = ReadOperationKind::PROPERTY;
    PropertyTarget property{};
    ErrorBitmapTarget error_bitmap{};
    TimerTarget timer_evaluation{};
    LogTarget log{};

    static ReadTarget for_property(const ReadSource &source, RmiGetType part) {
        ReadTarget target;
        target.operation = ReadOperationKind::PROPERTY;
        target.property = {source, part};
        return target;
    }
    static ReadTarget for_error_bitmap(uint8_t peer) {
        ReadTarget target;
        target.operation = ReadOperationKind::ERROR_BITMAP;
        target.error_bitmap = {peer};
        return target;
    }
    static ReadTarget for_timer_evaluation(const TimerTarget &value) {
        ReadTarget target;
        target.operation = ReadOperationKind::TIMER_EVALUATION;
        target.timer_evaluation = value;
        return target;
    }
    static ReadTarget for_log(const LogTarget &value) { ReadTarget target;target.operation=ReadOperationKind::LOG;target.log=value;return target; }
    bool operator==(const ReadTarget &other) const {
        if (operation != other.operation) return false;
        if (operation == ReadOperationKind::PROPERTY) return property == other.property;
        if (operation == ReadOperationKind::ERROR_BITMAP) return error_bitmap == other.error_bitmap;
        if (operation == ReadOperationKind::LOG) return log == other.log;
        return operation == ReadOperationKind::TIMER_EVALUATION && timer_evaluation == other.timer_evaluation;
    }
};

struct PropertyReadOptions {
    Representation representation = Representation::UNKNOWN;
    uint8_t text_capacity = 0;
};

// An obligation is not a host presence/readiness assertion. Server lookup stays
// required on every attempt, including after a successful timestamped sample.
enum class ReadObligation : uint8_t { NONE = 0, SERVER_LOOKUP_REQUIRED = 1, SERVER_CHECK_REQUIRED = 2 };

struct ReadSelection {
    ReadTarget target{};
    PropertyReadOptions property_options{};
    bool cache = false;
    bool expose = false;
    ReadObligation obligation = ReadObligation::NONE;
    uint8_t log_text_capacity = 0;

    static ReadSelection for_property(const ReadSource &source, Representation representation,
                                      uint8_t text_capacity, bool cache, bool expose, RmiGetType part,
                                      ReadObligation obligation = ReadObligation::NONE) {
        ReadSelection selection;
        selection.target = ReadTarget::for_property(source, part);
        selection.property_options = {representation, text_capacity};
        selection.cache = cache;
        selection.expose = expose;
        selection.obligation = obligation;
        return selection;
    }
    static ReadSelection for_timer_evaluation(const TimerTarget &target, bool cache, bool expose) {
        ReadSelection selection;
        selection.target = ReadTarget::for_timer_evaluation(target);
        selection.cache = cache; selection.expose = expose;
        selection.obligation = ReadObligation::SERVER_CHECK_REQUIRED;
        return selection;
    }
    static ReadSelection for_log(const LogTarget &target, uint8_t text_capacity, bool cache, bool expose) {
        ReadSelection selection;selection.target=ReadTarget::for_log(target);
        selection.log_text_capacity=text_capacity;selection.cache=cache;selection.expose=expose;
        selection.obligation=ReadObligation::SERVER_LOOKUP_REQUIRED;return selection;
    }
    static ReadSelection for_error_bitmap(uint8_t peer, bool cache, bool expose) {
        ReadSelection selection;
        selection.target = ReadTarget::for_error_bitmap(peer);
        selection.cache = cache;
        selection.expose = expose;
        return selection;
    }
};

inline bool read_obligation_valid(const ReadSelection &entry) {
    if (entry.target.operation == ReadOperationKind::LOG)
        return entry.obligation == ReadObligation::SERVER_LOOKUP_REQUIRED;
    if (entry.target.operation == ReadOperationKind::TIMER_EVALUATION)
        return entry.obligation == ReadObligation::SERVER_CHECK_REQUIRED;
    if (entry.target.operation != ReadOperationKind::PROPERTY)
        return entry.obligation == ReadObligation::NONE;
    const auto &target = entry.target.property;
    const bool log_getter = target.source.unit == 0x29 && target.source.subunit == 1 &&
                            target.source.property == 1;
    if (!log_getter) return entry.obligation == ReadObligation::NONE;
    return entry.obligation == ReadObligation::SERVER_LOOKUP_REQUIRED &&
           target.part == RmiGetType::ACTUAL &&
           entry.property_options.representation == Representation::UINT8 &&
           entry.property_options.text_capacity == 0;
}

// A group is validated against the exact selection array before any configuration
// state is published. It is pure C++ so both the reader and focused tests use one
// rule instead of duplicating group-shape logic.
struct ReadGroup { uint8_t peer = 0; uint16_t first = 0, count = 0; bool multi_get = false; };

inline bool read_group_valid(const ReadSelection *selection, std::size_t selection_count,
                             const ReadGroup &group) {
    if (selection == nullptr || group.count == 0 ||
        (group.multi_get && group.count > RMI_MAX_MULTI_GET_ITEMS) ||
        (!group.multi_get && group.count != 1) ||
        std::size_t(group.first) + group.count > selection_count) return false;
    const auto &first = selection[group.first];
    if (group.multi_get) {
        if (first.target.operation != ReadOperationKind::PROPERTY) return false;
        for (std::size_t j = group.first; j < std::size_t(group.first) + group.count; ++j) {
            const auto &entry = selection[j];
            if (entry.target.operation != ReadOperationKind::PROPERTY ||
                entry.obligation != ReadObligation::NONE ||
                entry.target.property.source.peer != group.peer ||
                entry.target.property.part != RmiGetType::ACTUAL) return false;
        }
    } else if (first.target.operation == ReadOperationKind::LOG) {
        if (first.target.log.peer != group.peer) return false;
    } else if (first.target.operation == ReadOperationKind::TIMER_EVALUATION) {
        if (first.target.timer_evaluation.peer != group.peer) return false;
    } else if (first.target.operation == ReadOperationKind::ERROR_BITMAP) {
        if (first.target.error_bitmap.peer != group.peer) return false;
    } else if (first.target.property.source.peer != group.peer) {
        return false;
    }
    return true;
}

// Selected public request parts are the individually established operations only.
// The lower wire type byte remains OR-able for formability and valid multi-field
// replies; a combined RANGE+STEP request is not an established selected operation,
// so it is denied here without an alias, fallback or metadata promotion.
inline bool read_part_supported(RmiGetType part) {
    return part == RmiGetType::ACTUAL || part == RmiGetType::RANGE || part == RmiGetType::STEP;
}

template<std::size_t Bytes> struct ReportedSample {
    ReadSource source{};
    Representation representation = Representation::UNKNOWN;
    WireValue value{};
    uint8_t text_length = 0;
    std::array<uint8_t, Bytes> encoded{};
    uint16_t length = 0;
    uint32_t received_ms = 0;
    uint32_t can_id = 0;
    uint64_t commit_id = 0;
    bool present = false;
    bool fresh(uint32_t now, uint32_t max_age) const {
        return present && uint32_t(now - received_ms) <= max_age;
    }
};

// Stores reported bytes only. No pending state, entities, clocks, TX or filters.
template<std::size_t Capacity, std::size_t Bytes> class ReportedStore {
 public:
    using Sample = ReportedSample<Bytes>;
    bool validate(const ReadSelection *selection, std::size_t count) const {
        if (count != Capacity || (count != 0 && selection == nullptr)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const auto &property = selection[i].target.property;
            const auto &options = selection[i].property_options;
            if (selection[i].target.operation != ReadOperationKind::PROPERTY || !selection[i].cache ||
                property.part != RmiGetType::ACTUAL || !representation_known(options.representation))
                return false;
            const auto width = options.representation == Representation::TEXT ? options.text_capacity
                : representation_width(options.representation);
            if (width == 0 || width > Bytes) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (selection[j].target.property == property) return false;
        }
        return true;
    }
    bool configure(const ReadSelection *selection, std::size_t count) {
        if (configured_ || !validate(selection, count)) return false;
        for (std::size_t i = 0; i < count; ++i) definitions_[i] = selection[i];
        configured_ = true;
        return true;
    }
    // Caller supplies the executor's already validated value and its exact bytes.
    // Byte/value consistency is that caller's precondition; this validates shape
    // and selection invariants without interpreting the wire a second time.
    bool commit(const ReadSource &source, const ValidatedReadValue &value, const uint8_t *bytes, std::size_t length,
                uint32_t now, uint32_t can_id, uint64_t commit_id) {
        if (!configured_ || bytes == nullptr || length > Bytes || commit_id == 0) return false;
        for (std::size_t i = 0; i < Capacity; ++i) {
            const auto &property = definitions_[i].target.property;
            const auto &options = definitions_[i].property_options;
            if (!(property.source == source)) continue;
            if (property.part != RmiGetType::ACTUAL || value.representation != options.representation ||
                value.encoded_length != length) return false;
            if (value.representation == Representation::TEXT) {
                if (length == 0 || length > options.text_capacity ||
                    std::size_t(value.text_length) + 1 != length || bytes[value.text_length] != 0) return false;
            } else if (length != representation_width(value.representation) || value.text_length != 0 ||
                       !representation_value_fits(value.representation, value.numeric)) return false;
            Sample next;
            next.source = source;
            next.representation = options.representation;
            next.value = value.numeric;
            next.text_length = value.text_length;
            for (std::size_t j = 0; j < length; ++j) next.encoded[j] = bytes[j];
            next.length = uint16_t(length);
            next.received_ms = now;
            next.can_id = can_id;
            next.commit_id = commit_id;
            next.present = true;
            samples_[i] = next;
            return true;
        }
        return false;
    }
    // Copy, never borrow: publication callbacks can synchronously re-enter.
    bool copy(const ReadSource &source, Sample &out) const {
        if (!configured_) return false;
        for (const auto &sample : samples_)
            if (sample.present && sample.source == source) { out = sample; return true; }
        return false;
    }
 private:
    bool configured_ = false;
    std::array<ReadSelection, Capacity> definitions_{};
    std::array<Sample, Capacity> samples_{};
};

// Serving/formatting uses retained typed state, not encoded bytes.
template<std::size_t Bytes> bool reported_numeric(const ReportedSample<Bytes> &sample, float &out) {
    if (!sample.present || !representation_is_fixed_width(sample.representation)) return false;
    if (sample.value.is_signed) {
        const auto value = sample.value.signed_value();
        if (value < -16777216 || value > 16777216) return false;
        out = static_cast<float>(value);
    } else {
        if (sample.value.raw > 16777216) return false;
        out = static_cast<float>(sample.value.raw);
    }
    return true;
}

template<std::size_t Bytes> struct DescriptorSample {
    ReadSource source{};
    RmiGetType read_part = RmiGetType::ACTUAL;
    Representation representation = Representation::UNKNOWN;
    WireValue actual{}, minimum{}, maximum{}, step{};
    std::array<uint8_t, Bytes> encoded{};
    uint16_t length = 0;
    uint32_t received_ms = 0, can_id = 0;
    uint64_t commit_id = 0;
    bool present = false;
};

// Descriptor results have a distinct identity and never enter ACTUAL storage.
template<std::size_t Capacity, std::size_t Bytes> class DescriptorStore {
 public:
    using Sample = DescriptorSample<Bytes>;
    bool validate(const ReadSelection *selection, std::size_t count) const {
        if (count != Capacity || (count && !selection)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const auto &property = selection[i].target.property;
            const auto &options = selection[i].property_options;
            if (selection[i].target.operation != ReadOperationKind::PROPERTY || !selection[i].cache ||
                selection[i].expose || property.part == RmiGetType::ACTUAL ||
                !read_part_supported(property.part) || !representation_is_fixed_width(options.representation) ||
                representation_width(options.representation) * 4 > Bytes) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (selection[j].target.property == property) return false;
        }
        return true;
    }
    bool configure(const ReadSelection *selection, std::size_t count) {
        if (configured_ || !validate(selection, count)) return false;
        for (std::size_t i = 0; i < count; ++i) definitions_[i] = selection[i];
        configured_ = true;
        return true;
    }
    bool commit(const ReadSource &source, RmiGetType part, const ValidatedReadValue *values, std::size_t count,
                const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id, uint64_t commit_id) {
        if (!configured_ || !values || count != 4 || !bytes || length > Bytes || commit_id == 0) return false;
        for (std::size_t i = 0; i < Capacity; ++i) {
            const auto &property = definitions_[i].target.property;
            if (!(property.source == source) || property.part != part) continue;
            const auto width = representation_width(definitions_[i].property_options.representation);
            if (length != width * 4) return false;
            for (std::size_t j = 0; j < 4; ++j)
                if (values[j].representation != definitions_[i].property_options.representation ||
                    values[j].encoded_offset != j * width || values[j].encoded_length != width ||
                    values[j].text_length != 0 ||
                    !representation_value_fits(definitions_[i].property_options.representation,
                                               values[j].numeric)) return false;
            Sample next;
            next.source = source; next.read_part = part;
            next.representation = definitions_[i].property_options.representation;
            next.actual = values[0].numeric; next.minimum = values[1].numeric;
            next.maximum = values[2].numeric; next.step = values[3].numeric;
            for (std::size_t j = 0; j < length; ++j) next.encoded[j] = bytes[j];
            next.length = uint16_t(length); next.received_ms = now; next.can_id = can_id;
            next.commit_id = commit_id; next.present = true;
            samples_[i] = next;
            return true;
        }
        return false;
    }
    bool copy(const ReadSource &source, RmiGetType part, Sample &out) const {
        if (!configured_) return false;
        for (const auto &sample : samples_)
            if (sample.present && sample.source == source && sample.read_part == part) { out = sample; return true; }
        return false;
    }
 private:
    bool configured_ = false;
    std::array<ReadSelection, Capacity> definitions_{};
    std::array<Sample, Capacity> samples_{};
};

// One cached error bitmap result: four exact UINT64 words in wire order plus the
// original 32 encoded bytes. There is no scalar-word or per-error representation.
template<std::size_t Bytes> struct BitmapSample {
    ErrorBitmapTarget target{};
    std::array<WireValue, 4> words{};
    std::array<uint8_t, Bytes == 0 ? 1 : Bytes> encoded{};
    uint16_t length = 0;
    uint32_t received_ms = 0, can_id = 0;
    uint64_t commit_id = 0;
    bool present = false;
    bool fresh(uint32_t now, uint32_t max_age) const {
        return present && uint32_t(now - received_ms) <= max_age;
    }
};

// Shared exact 4xUINT64/32-byte shape check for cached commit and cache:false
// completion. It validates boundaries/types only; it never decodes or writes.
inline bool bitmap_values_valid(const ValidatedReadValue *values, std::size_t count, const uint8_t *bytes,
                                std::size_t length) {
    if (values == nullptr || count != 4 || bytes == nullptr || length != 32) return false;
    for (std::size_t i = 0; i < 4; ++i) {
        if (values[i].representation != Representation::UINT64 || values[i].encoded_offset != i * 8 ||
            values[i].encoded_length != 8 || values[i].text_length != 0 ||
            !representation_value_fits(Representation::UINT64, values[i].numeric)) return false;
    }
    return true;
}

// Private typed bitmap partition. Capacity is the cached-bitmap count, not the
// selected-operation count; execution-only peers never allocate a slot here.
template<std::size_t Capacity, std::size_t Bytes> class BitmapPartition {
 public:
    using Sample = BitmapSample<Bytes>;
    bool validate(const ErrorBitmapTarget *targets, std::size_t count) const {
        if constexpr (Capacity != 0 && Bytes < 32) return false;
        if (count != Capacity || (count != 0 && targets == nullptr)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (targets[i].peer < 1 || targets[i].peer > 63) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (targets[j] == targets[i]) return false;
        }
        return true;
    }
    bool configure(const ErrorBitmapTarget *targets, std::size_t count) {
        if (configured_ || !validate(targets, count)) return false;
        for (std::size_t i = 0; i < count; ++i) definitions_[i] = targets[i];
        configured_ = true;
        return true;
    }
    bool commit(const ErrorBitmapTarget &target, const ValidatedReadValue *values, std::size_t count,
                const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id, uint64_t commit_id) {
        if (!configured_ || commit_id == 0 || !bitmap_values_valid(values, count, bytes, length)) return false;
        if constexpr (Bytes < 32) return false;
        if (length > Bytes) return false;
        for (std::size_t i = 0; i < Capacity; ++i) {
            if (!(definitions_[i] == target)) continue;
            Sample next;
            next.target = target;
            for (std::size_t j = 0; j < 4; ++j) next.words[j] = values[j].numeric;
            for (std::size_t j = 0; j < length; ++j) next.encoded[j] = bytes[j];
            next.length = uint16_t(length);
            next.received_ms = now;
            next.can_id = can_id;
            next.commit_id = commit_id;
            next.present = true;
            samples_[i] = next;
            return true;
        }
        return false;
    }
    bool copy(const ErrorBitmapTarget &target, Sample &out) const {
        if (!configured_) return false;
        for (const auto &sample : samples_)
            if (sample.present && sample.target == target) { out = sample; return true; }
        return false;
    }
 private:
    bool configured_ = false;
    std::array<ErrorBitmapTarget, Capacity> definitions_{};
    std::array<Sample, Capacity> samples_{};
};

template<std::size_t Bytes> struct TimerEvaluationSample {
    TimerTarget target{};
    uint8_t raw_byte = 0, value_byte = 0;
    std::array<uint32_t, 3> raw_words{};
    std::array<uint8_t, Bytes> encoded{};
    uint16_t length = 0;
    uint32_t received_ms = 0, can_id = 0;
    uint64_t commit_id = 0;
    bool present = false;
};

inline bool timer_evaluation_values_valid(const ValidatedReadValue *values, std::size_t count,
                                           const uint8_t *bytes, std::size_t length) {
    if (!values || count != 5 || !bytes || length != 14) return false;
    for (std::size_t i = 0; i < 5; ++i) {
        const bool byte = i == 0 || i == 4;
        const auto type = byte ? Representation::UINT8 : Representation::UINT32;
        const std::size_t offset = i == 0 ? 0 : (i == 4 ? 13 : 1 + (i - 1) * 4);
        if (values[i].representation != type || values[i].encoded_offset != offset ||
            values[i].encoded_length != (byte ? 1 : 4) || values[i].text_length != 0 ||
            !representation_value_fits(type, values[i].numeric)) return false;
    }
    return true;
}

template<std::size_t Capacity, std::size_t Bytes> class TimerEvaluationPartition {
 public:
    using Sample = TimerEvaluationSample<Bytes>;
    bool validate(const TimerTarget *targets, std::size_t count) const {
        if constexpr (Capacity != 0 && Bytes < 14) return false;
        if (count != Capacity || (count != 0 && !targets)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (!timer_target_valid(targets[i])) return false;
            for (std::size_t j = 0; j < i; ++j) if (targets[i] == targets[j]) return false;
        }
        return true;
    }
    bool configure(const TimerTarget *targets, std::size_t count) {
        if (configured_ || !validate(targets, count)) return false;
        for (std::size_t i = 0; i < count; ++i) definitions_[i] = targets[i];
        configured_ = true;
        return true;
    }
    bool commit(const TimerTarget &target, const ValidatedReadValue *values, std::size_t count,
                const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id, uint64_t commit_id) {
        if (!configured_ || !commit_id || length > Bytes ||
            !timer_evaluation_values_valid(values, count, bytes, length)) return false;
        for (std::size_t i = 0; i < Capacity; ++i) {
            if (!(definitions_[i] == target)) continue;
            Sample next;
            next.target = target;
            next.raw_byte = uint8_t(values[0].numeric.raw);
            next.value_byte = uint8_t(values[4].numeric.raw);
            for (std::size_t j = 0; j < 3; ++j) next.raw_words[j] = uint32_t(values[j + 1].numeric.raw);
            for (std::size_t j = 0; j < length; ++j) next.encoded[j] = bytes[j];
            next.length = uint16_t(length); next.received_ms = now; next.can_id = can_id;
            next.commit_id = commit_id; next.present = true;
            samples_[i] = next;
            return true;
        }
        return false;
    }
    bool copy(const TimerTarget &target, Sample &out) const {
        if (!configured_) return false;
        for (const auto &sample : samples_)
            if (sample.present && sample.target == target) { out = sample; return true; }
        return false;
    }
 private:
    bool configured_ = false;
    std::array<TimerTarget, Capacity> definitions_{};
    std::array<Sample, Capacity> samples_{};
};

inline bool log_selection_valid(const ReadSelection &entry) {
    const auto &source=entry.target.property.source;const auto &timer=entry.target.timer_evaluation;
    return entry.target.operation==ReadOperationKind::LOG && log_binding_valid(entry.target.log,entry.log_text_capacity) &&
        read_obligation_valid(entry) && !source.peer && !source.unit && !source.subunit && !source.property &&
        entry.target.property.part==RmiGetType::ACTUAL && !entry.target.error_bitmap.peer &&
        !timer.peer && !timer.subunit && !timer.index && entry.property_options.representation==Representation::UNKNOWN &&
        !entry.property_options.text_capacity && (!entry.expose || entry.cache);
}
// Shape validation consumes executor-owned typed boundaries. It never decodes
// integers or scans text; exact returned bytes remain the companion source data.
inline bool log_values_valid(const LogTarget &target, uint8_t text_capacity, const ValidatedReadValue *values,
                              std::size_t count, const uint8_t *bytes, std::size_t length) {
    if (!log_binding_valid(target,text_capacity) || !values || !bytes) return false;
    const bool record=target.operation==LogOperation::RECORD;
    if (count!=(record?4u:1u) || (!record && length!=4) || (record && (length<8 || length>7u+text_capacity))) return false;
    const Representation types[]={Representation::UINT32,Representation::UINT16,Representation::UINT8,Representation::TEXT};
    const uint16_t offsets[]={0,4,6,7};
    for (std::size_t i=0;i<count;++i) {
        const auto &value=values[i];
        if (value.representation!=types[i] || value.encoded_offset!=offsets[i]) return false;
        if (i==3) {
            if (std::size_t(value.text_length)+1!=value.encoded_length || value.encoded_length>text_capacity ||
                7u+value.encoded_length>length || bytes[7u+value.text_length]!=0) return false;
        } else if (value.encoded_length!=representation_width(types[i]) || value.text_length || !representation_value_fits(types[i],value.numeric)) return false;
    }
    return true;
}
template<std::size_t Bytes> struct LogSample {
    LogTarget target{};
    uint32_t field0=0; // COUNT: record count; RECORD: unlabelled first field.
    uint16_t field4=0;
    uint8_t field6=0,text_length=0;
    std::array<uint8_t,Bytes> encoded{};
    uint16_t length=0;
    uint32_t received_ms=0,can_id=0;
    uint64_t commit_id=0;
    bool present=false;
    bool fresh(uint32_t now,uint32_t max_age) const { return present && uint32_t(now-received_ms)<=max_age; }
};
struct LogDefinition { LogTarget target{};uint8_t text_capacity=0; };
template<std::size_t Capacity,std::size_t Bytes> class LogPartition {
 public:
    using Sample=LogSample<Bytes>;
    bool validate(const LogDefinition *definitions,std::size_t count) const {
        if (count!=Capacity || (count && !definitions)) return false;
        for (std::size_t i=0;i<count;++i) {
            const auto &d=definitions[i];
            if (!log_binding_valid(d.target,d.text_capacity) || Bytes<(d.target.operation==LogOperation::COUNT?4u:7u+d.text_capacity)) return false;
            for (std::size_t j=0;j<i;++j) if (definitions[j].target==d.target) return false;
        }
        return true;
    }
    bool configure(const LogDefinition *definitions,std::size_t count) {
        if (configured_ || !validate(definitions,count)) return false;
        for (std::size_t i=0;i<count;++i) definitions_[i]=definitions[i];
        configured_=true;return true;
    }
    bool commit(const LogTarget &target,const ValidatedReadValue *values,std::size_t count,const uint8_t *bytes,
                std::size_t length,uint32_t now,uint32_t can_id,uint64_t commit) {
        if (!configured_ || !commit || length>Bytes) return false;
        for (std::size_t i=0;i<Capacity;++i) if (definitions_[i].target==target) {
            if (!log_values_valid(target,definitions_[i].text_capacity,values,count,bytes,length)) return false;
            Sample next;next.target=target;next.field0=uint32_t(values[0].numeric.raw);
            if (target.operation==LogOperation::RECORD) {
                next.field4=uint16_t(values[1].numeric.raw);next.field6=uint8_t(values[2].numeric.raw);next.text_length=values[3].text_length;
            }
            for (std::size_t j=0;j<length;++j) next.encoded[j]=bytes[j];
            next.length=uint16_t(length);next.received_ms=now;next.can_id=can_id;next.commit_id=commit;next.present=true;
            samples_[i]=next;return true;
        }
        return false;
    }
    bool copy(const LogTarget &target,Sample &out) const {
        if (!configured_) return false;
        for (const auto &sample:samples_) if (sample.present && sample.target==target) { out=sample;return true; }
        return false;
    }
 private:
    bool configured_=false;
    std::array<LogDefinition,Capacity> definitions_{};
    std::array<Sample,Capacity> samples_{};
};

// The single canonical reported-result lifecycle. It owns private property,
// descriptor and bitmap partitions; there is no independent feature-store bypass.
template<std::size_t PropertyCapacity, std::size_t PropertyBytes, std::size_t DescriptorCapacity,
         std::size_t DescriptorBytes, std::size_t BitmapCapacity, std::size_t BitmapBytes,
         std::size_t TimerCapacity = 0, std::size_t TimerBytes = 0,
         std::size_t LogCapacity = 0, std::size_t LogBytes = 0>
class ReportedResultStore {
 public:
    using Property = ReportedSample<PropertyBytes>;
    using Descriptor = DescriptorSample<DescriptorBytes>;
    using Bitmap = BitmapSample<BitmapBytes>;
    using TimerEvaluation = TimerEvaluationSample<TimerBytes>;
    using Log = LogSample<LogBytes>;
    bool configure(const ReadSelection *selection, std::size_t count) {
        if (configured_ || (count != 0 && selection == nullptr)) return false;
        std::array<ReadSelection, PropertyCapacity> properties{};
        std::array<ReadSelection, DescriptorCapacity> descriptors{};
        std::array<ErrorBitmapTarget, BitmapCapacity> bitmaps{};
        std::array<TimerTarget, TimerCapacity> timers{};
        std::array<LogDefinition,LogCapacity> logs{};
        std::size_t log_count=0;
        std::size_t timer_count = 0;
        std::size_t property_count = 0, descriptor_count = 0, bitmap_count = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto &entry = selection[i];
            if (entry.expose && !entry.cache) return false;
            if (entry.target.operation==ReadOperationKind::LOG) {
                if (!log_selection_valid(entry)) return false;
                if (!entry.cache) continue;
                if (log_count>=LogCapacity) return false;
                logs[log_count++]={entry.target.log,entry.log_text_capacity};continue;
            }
            if (!(entry.target.log==LogTarget{}) || entry.log_text_capacity) return false;
            const auto &timer = entry.target.timer_evaluation;
            if (entry.target.operation == ReadOperationKind::TIMER_EVALUATION) {
                const auto &source = entry.target.property.source;
                if (!timer_target_valid(timer) || !read_obligation_valid(entry) ||
                    source.peer || source.unit || source.subunit || source.property ||
                    entry.target.property.part != RmiGetType::ACTUAL || entry.target.error_bitmap.peer ||
                    entry.property_options.representation != Representation::UNKNOWN ||
                    entry.property_options.text_capacity) return false;
                if (!entry.cache) continue;
                if (timer_count >= TimerCapacity) return false;
                timers[timer_count++] = timer;
                continue;
            }
            if (timer.peer || timer.subunit || timer.index) return false;
            if (entry.target.operation == ReadOperationKind::ERROR_BITMAP) {
                const auto &source = entry.target.property.source;
                if (source.peer != 0 || source.unit != 0 || source.subunit != 0 || source.property != 0 ||
                    entry.target.property.part != RmiGetType::ACTUAL ||
                    entry.property_options.representation != Representation::UNKNOWN ||
                    entry.property_options.text_capacity != 0 || entry.target.error_bitmap.peer < 1 ||
                    entry.target.error_bitmap.peer > 63) return false;
                if (!entry.cache) continue;
                if (bitmap_count >= BitmapCapacity) return false;
                bitmaps[bitmap_count++] = entry.target.error_bitmap;
            } else {
                if (entry.target.error_bitmap.peer != 0) return false;
                const auto &source = entry.target.property.source;
                if (source.peer < 1 || source.peer > 63) return false;
                if (!entry.cache) continue;
                if (entry.target.property.part == RmiGetType::ACTUAL) {
                    if (property_count >= PropertyCapacity) return false;
                    properties[property_count++] = entry;
                } else {
                    if (descriptor_count >= DescriptorCapacity) return false;
                    descriptors[descriptor_count++] = entry;
                }
            }
        }
        if (property_count != PropertyCapacity || descriptor_count != DescriptorCapacity ||
            bitmap_count != BitmapCapacity || timer_count != TimerCapacity || log_count!=LogCapacity) return false;
        // Validate every private partition before publishing any of them. A late
        // partition failure therefore leaves the whole canonical store unusable.
        if (!property_.validate(properties.data(), property_count)) return false;
        if (!descriptor_.validate(descriptors.data(), descriptor_count)) return false;
        if (!bitmap_.validate(bitmaps.data(), bitmap_count)) return false;
        if (!timer_.validate(timers.data(), timer_count)) return false;
        if (!log_.validate(logs.data(),log_count)) return false;
        if (!property_.configure(properties.data(), property_count)) return false;
        if (!descriptor_.configure(descriptors.data(), descriptor_count)) return false;
        if (!bitmap_.configure(bitmaps.data(), bitmap_count)) return false;
        if (!timer_.configure(timers.data(), timer_count)) return false;
        if (!log_.configure(logs.data(),log_count)) return false;
        configured_ = true;
        return true;
    }
    bool commit_property(const PropertyTarget &target, const ValidatedReadValue &value, const uint8_t *bytes,
                         std::size_t length, uint32_t now, uint32_t can_id, uint64_t commit_id) {
        if (!configured_ || target.part != RmiGetType::ACTUAL) return false;
        return property_.commit(target.source, value, bytes, length, now, can_id, commit_id);
    }
    bool commit_descriptor(const PropertyTarget &target, const ValidatedReadValue *values, std::size_t count,
                           const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id,
                           uint64_t commit_id) {
        if (!configured_ || target.part == RmiGetType::ACTUAL || !read_part_supported(target.part)) return false;
        return descriptor_.commit(target.source, target.part, values, count, bytes, length, now, can_id,
                                  commit_id);
    }
    bool commit_bitmap(const ErrorBitmapTarget &target, const ValidatedReadValue *values, std::size_t count,
                       const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id,
                       uint64_t commit_id) {
        if (!configured_) return false;
        return bitmap_.commit(target, values, count, bytes, length, now, can_id, commit_id);
    }
    bool commit_timer_evaluation(const TimerTarget &target, const ValidatedReadValue *values, std::size_t count,
                                 const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id,
                                 uint64_t commit_id) {
        return configured_ && timer_.commit(target, values, count, bytes, length, now, can_id, commit_id);
    }
    bool copy_timer_evaluation(const TimerTarget &target, TimerEvaluation &out) const {
        return configured_ && timer_.copy(target, out);
    }
    bool commit_log(const LogTarget &target,const ValidatedReadValue *values,std::size_t count,const uint8_t *bytes,
                    std::size_t length,uint32_t now,uint32_t can_id,uint64_t commit) {
        return configured_ && log_.commit(target,values,count,bytes,length,now,can_id,commit);
    }
    bool copy_log(const LogTarget &target,Log &out) const { return configured_ && log_.copy(target,out); }
    bool copy_property(const PropertyTarget &target, Property &out) const {
        if (!configured_ || target.part != RmiGetType::ACTUAL) return false;
        return property_.copy(target.source, out);
    }
    bool copy_descriptor(const PropertyTarget &target, Descriptor &out) const {
        if (!configured_ || target.part == RmiGetType::ACTUAL || !read_part_supported(target.part)) return false;
        return descriptor_.copy(target.source, target.part, out);
    }
    bool copy_bitmap(const ErrorBitmapTarget &target, Bitmap &out) const {
        return configured_ && bitmap_.copy(target, out);
    }
 private:
    ReportedStore<PropertyCapacity, PropertyBytes> property_{};
    DescriptorStore<DescriptorCapacity, DescriptorBytes> descriptor_{};
    BitmapPartition<BitmapCapacity, BitmapBytes> bitmap_{};
    TimerEvaluationPartition<TimerCapacity, TimerBytes> timer_{};
    LogPartition<LogCapacity,LogBytes> log_{};
    bool configured_ = false;
};
}  // namespace zehnder_comfoair_q
