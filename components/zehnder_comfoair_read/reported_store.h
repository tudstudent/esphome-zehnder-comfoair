#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include "representation.h"
#include "rmi_read.h"
#include "read_value.h"

namespace zehnder_comfoair_q {
struct ReadSource {
    uint8_t peer = 0, unit = 0, subunit = 0, property = 0;
    bool operator==(const ReadSource &other) const {
        return peer == other.peer && unit == other.unit && subunit == other.subunit && property == other.property;
    }
};
struct ReadSelection {
    ReadSource source{};
    Representation representation = Representation::UNKNOWN;
    uint8_t text_capacity = 0;
    bool cache = false;
    bool expose = false;
    RmiGetType read_part = RmiGetType::ACTUAL;
};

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
    bool configure(const ReadSelection *selection, std::size_t count) {
        if (configured_ || count != Capacity || (count != 0 && selection == nullptr)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (!selection[i].cache || selection[i].read_part != RmiGetType::ACTUAL ||
                !representation_known(selection[i].representation)) return false;
            const auto width = selection[i].representation == Representation::TEXT ? selection[i].text_capacity
                : representation_width(selection[i].representation);
            if (width == 0 || width > Bytes) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (selection[j].source == selection[i].source) return false;
        }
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
            if (!(definitions_[i].source == source)) continue;
            if (definitions_[i].read_part != RmiGetType::ACTUAL || value.representation != definitions_[i].representation ||
                value.encoded_length != length) return false;
            if (value.representation == Representation::TEXT) {
                if (length == 0 || length > definitions_[i].text_capacity ||
                    std::size_t(value.text_length) + 1 != length || bytes[value.text_length] != 0) return false;
            } else if (length != representation_width(value.representation) || value.text_length != 0 ||
                       !representation_value_fits(value.representation, value.numeric)) return false;
            Sample next;
            next.source = source;
            next.representation = definitions_[i].representation;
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
    bool configure(const ReadSelection *selection, std::size_t count) {
        if (configured_ || count != Capacity || (count && !selection)) return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (!selection[i].cache || selection[i].expose || selection[i].read_part == RmiGetType::ACTUAL ||
                !read_part_supported(selection[i].read_part) ||
                !representation_is_fixed_width(selection[i].representation) ||
                representation_width(selection[i].representation) * 4 > Bytes) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (selection[j].source == selection[i].source && selection[j].read_part == selection[i].read_part) return false;
        }
        for (std::size_t i = 0; i < count; ++i) definitions_[i] = selection[i];
        configured_ = true;
        return true;
    }
    bool commit(const ReadSource &source, RmiGetType part, const ValidatedReadValue *values, std::size_t count,
                const uint8_t *bytes, std::size_t length, uint32_t now, uint32_t can_id, uint64_t commit_id) {
        if (!configured_ || !values || count != 4 || !bytes || length > Bytes || commit_id == 0) return false;
        for (std::size_t i = 0; i < Capacity; ++i) {
            const auto &definition = definitions_[i];
            if (!(definition.source == source) || definition.read_part != part) continue;
            const auto width = representation_width(definition.representation);
            if (length != width * 4) return false;
            for (std::size_t j = 0; j < 4; ++j)
                if (values[j].representation != definition.representation || values[j].encoded_offset != j * width ||
                    values[j].encoded_length != width || values[j].text_length != 0 ||
                    !representation_value_fits(definition.representation, values[j].numeric)) return false;
            Sample next;
            next.source = source; next.read_part = part; next.representation = definition.representation;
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
        for (const auto &sample : samples_)
            if (sample.present && sample.source == source && sample.read_part == part) { out = sample; return true; }
        return false;
    }
 private:
    bool configured_ = false;
    std::array<ReadSelection, Capacity> definitions_{};
    std::array<Sample, Capacity> samples_{};
};
}  // namespace zehnder_comfoair_q
