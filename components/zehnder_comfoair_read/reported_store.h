#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "../zehnder_comfoair_q/raw_state_store.h"
#include "../zehnder_comfoair_q/representation.h"
#include "../zehnder_comfoair_q/rmi_codec.h"

namespace zehnder_comfoair_q {

// P5 RMI result identity extension. The shared P3 RawStateStore owns the generic
// persistent-source mechanics (configure atomicity, canonical value/byte
// validation, accepted commit identity and exhaustion, receipt/origin metadata,
// age/status and owned snapshots). P5 supplies only RMI source/read-part
// identity, descriptor partition schema and copy-only public access.
struct ReadSource {
    uint8_t peer = 0, unit = 0, subunit = 0, property = 0;
    bool operator==(const ReadSource &other) const {
        return peer == other.peer && unit == other.unit && subunit == other.subunit && property == other.property;
    }
};

struct ReadSelection {
    ReadSource source{};
    Representation representation = Representation::UNKNOWN;
    std::size_t text_capacity = 0;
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

struct ReadSourcePolicy {
    static bool valid(const ReadSource &source) { return source.peer >= 1 && source.peer <= 0x3F; }
    static bool equal(const ReadSource &left, const ReadSource &right) { return left == right; }
    static bool match(const ReadSource &selected, const ReadSource &candidate) { return selected == candidate; }
    static bool overlaps(const ReadSource &left, const ReadSource &right) { return left == right; }
};

struct ReadDescriptorKey {
    ReadSource source{};
    RmiGetType read_part = RmiGetType::ACTUAL;
    bool operator==(const ReadDescriptorKey &other) const {
        return source == other.source && read_part == other.read_part;
    }
};

struct ReadDescriptorPolicy {
    static bool valid(const ReadDescriptorKey &key) {
        return ReadSourcePolicy::valid(key.source) && read_part_supported(key.read_part) &&
               key.read_part != RmiGetType::ACTUAL;
    }
    static bool equal(const ReadDescriptorKey &left, const ReadDescriptorKey &right) { return left == right; }
    static bool match(const ReadDescriptorKey &selected, const ReadDescriptorKey &candidate) {
        return selected == candidate;
    }
    static bool overlaps(const ReadDescriptorKey &left, const ReadDescriptorKey &right) { return left == right; }
};

template <std::size_t Bytes> struct ReportedSample {
    ReadSource source{};
    Representation representation = Representation::UNKNOWN;
    WireValue value{};
    std::size_t text_length = 0;
    std::array<uint8_t, Bytes> encoded{};
    std::size_t length = 0;
    uint32_t received_ms = 0;
    uint32_t can_id = 0;
    bool extended = false;
    bool remote_transmission_request = false;
    uint64_t commit_id = 0;
    bool present = false;
    bool fresh(uint32_t now, uint32_t max_age) const {
        return present && raw_state_age_within(now, received_ms, max_age);
    }
};

struct ReadCommitResult {
    RawStateCommit status = RawStateCommit::UNSELECTED;
    uint64_t commit_id = 0;
    bool stored() const { return status == RawStateCommit::STORED; }
};

inline bool store_commit_is_exhausted(RawStateCommit result) {
    return result == RawStateCommit::IDENTITY_EXHAUSTED;
}

// Stores ACTUAL reported results in the accepted shared P3 core. No pending
// state, entities, clocks, TX, filters or second identity allocator live here.
// Public access is always a copy from the stored shared sample.
template <std::size_t Capacity, std::size_t Bytes> class ReportedStore {
 public:
    using Store = RawStateStore<ReadSource, Capacity, Bytes, ReadSourcePolicy>;
    using RawSelection = typename Store::Selection;
    using Sample = ReportedSample<Bytes>;

    bool configure(const ReadSelection *selection, std::size_t count) {
        if (count > Capacity || (count != 0 && selection == nullptr)) return false;
        std::array<RawSelection, Capacity> selections{};
        for (std::size_t i = 0; i < count; ++i) {
            if (!selection[i].cache || selection[i].read_part != RmiGetType::ACTUAL ||
                !representation_supported(selection[i].representation))
                return false;
            selections[i].identity = selection[i].source;
            selections[i].representation = selection[i].representation;
            selections[i].text_capacity = selection[i].text_capacity;
        }
        return store_.configure(selections);
    }

    // Consumes the executor's already validated canonical P2 value and exact
    // borrowed bytes. The shared core validates and atomically allocates a new
    // accepted commit identity; rejection leaves last-good and high-water intact.
    ReadCommitResult commit(const ReadSource &source, const RepresentationValue &value, uint32_t received_ms,
                            const RawStateOrigin &origin) {
        const RawStateCommit result = store_.commit(source, value, received_ms, origin);
        if (result != RawStateCommit::STORED) return {result, 0};
        const auto *sample = store_.get_raw_state(source);
        return {result, sample != nullptr ? sample->commit_id : 0};
    }

    // Copy, never borrow: publication callbacks can synchronously re-enter.
    bool copy(const ReadSource &source, Sample &out) const {
        const auto *sample = store_.get_raw_state(source);
        if (sample == nullptr) return false;
        out.source = sample->identity;
        out.representation = sample->representation;
        out.value = sample->value;
        out.text_length = sample->text_length;
        out.encoded = sample->encoded;
        out.length = sample->encoded_length;
        out.received_ms = sample->received_ms;
        out.can_id = sample->origin.can_id;
        out.extended = sample->origin.extended;
        out.remote_transmission_request = sample->origin.remote_transmission_request;
        out.commit_id = sample->commit_id;
        out.present = true;
        return true;
    }

    bool get_age_ms(const ReadSource &source, uint32_t now_ms, uint32_t &age_ms) const {
        return store_.get_age_ms(source, now_ms, age_ms);
    }

    RawStateStatus status(const ReadSource &source, uint32_t now_ms, uint32_t max_age_ms) const {
        return store_.status(source, now_ms, max_age_ms);
    }

 private:
    Store store_{};
};

// Serving/formatting uses retained typed state, not encoded bytes.
template <std::size_t Bytes> bool reported_numeric(const ReportedSample<Bytes> &sample, float &out) {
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

template <std::size_t Bytes> struct DescriptorSample {
    ReadSource source{};
    RmiGetType read_part = RmiGetType::ACTUAL;
    Representation representation = Representation::UNKNOWN;
    WireValue actual{}, minimum{}, maximum{}, step{};
    std::array<uint8_t, Bytes> encoded{};
    std::size_t length = 0;
    uint32_t received_ms = 0, can_id = 0;
    bool extended = false;
    bool remote_transmission_request = false;
    uint64_t commit_id = 0;
    bool present = false;
    bool fresh(uint32_t now, uint32_t max_age) const {
        return present && raw_state_age_within(now, received_ms, max_age);
    }
};

// Descriptor results have a distinct identity and never enter ACTUAL storage.
// Each of the four decoded descriptor fields is persisted by the shared P3 core
// with the same P5 descriptor identity and lockstep accepted commit identity; the
// copy API recomposes the exact typed snapshot after session release.
template <std::size_t Capacity, std::size_t Bytes> class DescriptorStore {
 public:
    using FieldStore = RawStateStore<ReadDescriptorKey, Capacity, Bytes, ReadDescriptorPolicy>;
    using RawSelection = typename FieldStore::Selection;
    using Sample = DescriptorSample<Bytes>;

    bool configure(const ReadSelection *selection, std::size_t count) {
        if (count > Capacity || (count != 0 && selection == nullptr)) return false;
        std::array<RawSelection, Capacity> selections{};
        for (std::size_t i = 0; i < count; ++i) {
            const ReadDescriptorKey key{selection[i].source, selection[i].read_part};
            if (!selection[i].cache || selection[i].expose || !ReadDescriptorPolicy::valid(key) ||
                !representation_supported(selection[i].representation) ||
                !representation_is_fixed_width(selection[i].representation))
                return false;
            const std::size_t width = representation_width(selection[i].representation);
            if (width == 0 || width * 4 > Bytes) return false;
            selections[i].identity = key;
            selections[i].representation = selection[i].representation;
            selections[i].text_capacity = 0;
        }
        bool accepted = true;
        for (FieldStore &store : fields_) accepted = store.configure(selections) && accepted;
        return accepted;
    }

    // P5 descriptor schema prevalidation plus shared-core commits. Prevalidation
    // of all four values keeps a malformed later field from partially updating the
    // first field; the four shared stores then validate and allocate in lockstep.
    ReadCommitResult commit(const ReadDescriptorKey &key, const std::array<RepresentationValue, 4> &values,
                            uint32_t received_ms, const RawStateOrigin &origin) {
        const Representation representation = values[0].representation;
        if (!representation_supported(representation) || !representation_is_fixed_width(representation))
            return {RawStateCommit::TYPE_MISMATCH, 0};
        const std::size_t width = representation_width(representation);
        if (width == 0 || width * 4 > Bytes) return {RawStateCommit::WIDTH_MISMATCH, 0};
        for (const RepresentationValue &value : values) {
            if (value.representation != representation) return {RawStateCommit::TYPE_MISMATCH, 0};
            if (value.encoded_length != width) return {RawStateCommit::WIDTH_MISMATCH, 0};
            if (value.encoded == nullptr) return {RawStateCommit::INVALID_INPUT, 0};
            if (value.text_length != 0 || !representation_value_fits(representation, value.numeric))
                return {RawStateCommit::INVALID_VALUE, 0};
        }
        uint64_t commit_id = 0;
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            const RawStateCommit result = fields_[i].commit(key, values[i], received_ms, origin);
            if (result != RawStateCommit::STORED) return {result, 0};
            const auto *sample = fields_[i].get_raw_state(key);
            if (sample == nullptr) return {RawStateCommit::INVALID_INPUT, 0};
            if (i == 0)
                commit_id = sample->commit_id;
            else if (sample->commit_id != commit_id)
                return {RawStateCommit::INVALID_INPUT, 0};
        }
        return {RawStateCommit::STORED, commit_id};
    }

    bool copy(const ReadSource &source, RmiGetType part, Sample &out) const {
        const ReadDescriptorKey key{source, part};
        std::array<const typename FieldStore::Sample *, 4> samples{};
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            samples[i] = fields_[i].get_raw_state(key);
            if (samples[i] == nullptr) return false;
        }
        if (samples[0]->commit_id == 0) return false;
        const std::size_t width = representation_width(samples[0]->representation);
        if (width == 0 || width * 4 > Bytes) return false;
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const auto *sample = samples[i];
            if (sample->representation != samples[0]->representation ||
                sample->encoded_length != width || sample->received_ms != samples[0]->received_ms ||
                sample->commit_id != samples[0]->commit_id ||
                sample->origin.can_id != samples[0]->origin.can_id ||
                sample->origin.extended != samples[0]->origin.extended ||
                sample->origin.remote_transmission_request != samples[0]->origin.remote_transmission_request)
                return false;
        }
        out.source = samples[0]->identity.source;
        out.read_part = samples[0]->identity.read_part;
        out.representation = samples[0]->representation;
        out.actual = samples[0]->value;
        out.minimum = samples[1]->value;
        out.maximum = samples[2]->value;
        out.step = samples[3]->value;
        for (std::size_t i = 0; i < samples.size(); ++i)
            for (std::size_t j = 0; j < width; ++j)
                out.encoded[i * width + j] = samples[i]->encoded[j];
        out.length = width * 4;
        out.received_ms = samples[0]->received_ms;
        out.can_id = samples[0]->origin.can_id;
        out.extended = samples[0]->origin.extended;
        out.remote_transmission_request = samples[0]->origin.remote_transmission_request;
        out.commit_id = samples[0]->commit_id;
        out.present = true;
        return true;
    }

    bool get_age_ms(const ReadSource &source, RmiGetType part, uint32_t now_ms, uint32_t &age_ms) const {
        return fields_[0].get_age_ms(ReadDescriptorKey{source, part}, now_ms, age_ms);
    }

    RawStateStatus status(const ReadSource &source, RmiGetType part, uint32_t now_ms, uint32_t max_age_ms) const {
        return fields_[0].status(ReadDescriptorKey{source, part}, now_ms, max_age_ms);
    }

 private:
    std::array<FieldStore, 4> fields_{};
};
}  // namespace zehnder_comfoair_q
