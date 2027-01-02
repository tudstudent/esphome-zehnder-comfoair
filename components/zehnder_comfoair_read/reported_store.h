#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "../zehnder_comfoair_q/raw_state_store.h"
#include "../zehnder_comfoair_q/representation.h"
#include "../zehnder_comfoair_q/rmi_codec.h"

namespace zehnder_comfoair_q {

#if defined(ZEHNDER_RAW_STATE_TEST_ACCESS)
// Test-build-only privileged fixture bridge for the P5 reported store. P5 owns
// only this class's private store boundary; seeding/observation of the shared
// RawStateStore high-water is delegated to accepted P3
// RawStateStorePrivilegedTestFixture in test support. The guard must be defined
// for every translation unit of a test executable before any header inclusion
// and must never be defined by production or SDK builds.
struct ReadPrivilegedTestFixture;
#endif

// P5 RMI result identity extension. The shared P3 RawStateStore owns the generic
// persistent-source mechanics (configure atomicity, canonical value/byte
// validation, accepted commit identity and exhaustion, receipt/origin metadata,
// age/status and owned snapshots). P5 supplies only RMI source/read-part
// identity, descriptor partition schema, atomic cached-group staging over the
// shared store's public copy semantics and copy-only public access.

// Maximum members in one configured read group; matches the component's
// bounded group contract and avoids any dynamic staging storage.
inline constexpr std::size_t READ_GROUP_MEMBER_LIMIT = 32;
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

    // All-or-none cached group commit through the one shared P3 store authority.
    // Every supplied member is validated and allocated on a bounded local copy of
    // this store (public copy semantics; same P3 validation/allocator and cloned
    // high-water) and the copy replaces the live state only when every member is
    // accepted. Any rejection discards the copy, so retained/last-good samples,
    // receipt/origin metadata, serving tokens and the shared identity high-water
    // are unchanged and no member is published. `commit_ids` receives one
    // accepted id per member only on success (first member id also returned);
    // the temporary copy is stack-bounded by the compiled cache/sample
    // capacities and no heap allocation is introduced.
    ReadCommitResult commit_group(const ReadSource *sources, const RepresentationValue *values, std::size_t count,
                                  uint32_t received_ms, const RawStateOrigin &origin, uint64_t *commit_ids) {
        if (count == 0 || count > Capacity || count > READ_GROUP_MEMBER_LIMIT || sources == nullptr ||
            values == nullptr || commit_ids == nullptr)
            return {RawStateCommit::INVALID_INPUT, 0};
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t other = 0; other < i; ++other)
                if (sources[other] == sources[i]) return {RawStateCommit::INVALID_INPUT, 0};
        if (count == 1) {
            const ReadCommitResult single = commit(sources[0], values[0], received_ms, origin);
            if (single.stored() && single.commit_id != 0) commit_ids[0] = single.commit_id;
            return single;
        }
        Store trial = store_;
        for (std::size_t i = 0; i < count; ++i) {
            const RawStateCommit result = trial.commit(sources[i], values[i], received_ms, origin);
            if (result != RawStateCommit::STORED) return {result, 0};
        }
        std::array<uint64_t, READ_GROUP_MEMBER_LIMIT> staged_ids{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto *sample = trial.get_raw_state(sources[i]);
            if (sample == nullptr || sample->commit_id == 0) {
                return {RawStateCommit::INVALID_INPUT, 0};
            }
            staged_ids[i] = sample->commit_id;
        }
        store_ = trial;
        for (std::size_t i = 0; i < count; ++i) commit_ids[i] = staged_ids[i];
        return {RawStateCommit::STORED, staged_ids[0]};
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
#if defined(ZEHNDER_RAW_STATE_TEST_ACCESS)
    // Explicit test-build opt-in only: the P5 fixture bridge may reach this
    // wrapped shared store and delegate seed/observe to accepted P3 fixture
    // support. No production/default build defines the guard, so no privileged
    // access or mutable store handle exists there.
    friend struct ReadPrivilegedTestFixture;
#endif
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
    // Presence follows the request-Type selected fields. Unselected numeric
    // fields keep their default placeholder and must not be read as received
    // zero; has_actual/has_range/has_step are the explicit presence authority.
    bool has_actual = false;
    bool has_range = false;
    bool has_step = false;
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
// Only the canonical request-Type selected fields are persisted by the shared
// P3 core with the same P5 descriptor identity: RANGE stores minimum+maximum in
// lockstep and STEP stores step. No ACTUAL field is manufactured for a
// descriptor request and no 4*width placeholder is stored or copied. The copy
// API recomposes the exact selected typed snapshot and selected-field wire bytes
// after session release; unselected fields remain default with presence false.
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
            const std::size_t fields = selected_field_count_(selection[i].read_part);
            if (width == 0 || fields == 0 || width * fields > Bytes) return false;
            selections[i].identity = key;
            selections[i].representation = selection[i].representation;
            selections[i].text_capacity = 0;
        }
        bool accepted = true;
        for (FieldStore &store : fields_) accepted = store.configure(selections) && accepted;
        return accepted;
    }

    // Consumes the canonical correlated GET reply with explicit presence/mask.
    // P5 descriptor schema prevalidation covers every selected field before the
    // shared P3 field stores validate and allocate lockstep commit identities.
    // RANGE commits only minimum+maximum and STEP only step; unselected values
    // are never committed. RANGE's two field stores always advance together, so
    // exhaustion or rejection leaves last-good state and identities untouched.
    ReadCommitResult commit(const ReadDescriptorKey &key, const RmiGetReply &reply,
                            uint32_t received_ms, const RawStateOrigin &origin) {
        if (!ReadDescriptorPolicy::valid(key)) return {RawStateCommit::UNSELECTED, 0};
        if (!fields_[0].is_selected(key)) return {RawStateCommit::UNSELECTED, 0};
        std::array<std::size_t, 4> indices{};
        const std::size_t selected = selected_field_indices_(key.read_part, indices);
        const uint8_t mask = static_cast<uint8_t>(key.read_part);
        const bool expect_actual = (mask & static_cast<uint8_t>(RmiGetType::ACTUAL)) != 0;
        const bool expect_range = (mask & static_cast<uint8_t>(RmiGetType::RANGE)) != 0;
        const bool expect_step = (mask & static_cast<uint8_t>(RmiGetType::STEP)) != 0;
        if (selected == 0 || reply.read_part != mask || reply.has_actual != expect_actual ||
            reply.has_range != expect_range || reply.has_step != expect_step)
            return {RawStateCommit::INVALID_VALUE, 0};
        const RepresentationValue *values[4] = {&reply.actual, &reply.minimum, &reply.maximum, &reply.step};
        const Representation representation = values[indices[0]]->representation;
        if (!representation_supported(representation) || !representation_is_fixed_width(representation))
            return {RawStateCommit::TYPE_MISMATCH, 0};
        const std::size_t width = representation_width(representation);
        if (width == 0 || width * selected > Bytes) return {RawStateCommit::WIDTH_MISMATCH, 0};
        for (std::size_t k = 0; k < selected; ++k) {
            const RepresentationValue &value = *values[indices[k]];
            if (value.representation != representation) return {RawStateCommit::TYPE_MISMATCH, 0};
            if (value.encoded_length != width) return {RawStateCommit::WIDTH_MISMATCH, 0};
            if (value.encoded == nullptr) return {RawStateCommit::INVALID_INPUT, 0};
            if (value.text_length != 0 || !representation_value_fits(representation, value.numeric))
                return {RawStateCommit::INVALID_VALUE, 0};
        }
        uint64_t commit_id = 0;
        for (std::size_t k = 0; k < selected; ++k) {
            const RawStateCommit result = fields_[k].commit(key, *values[indices[k]], received_ms, origin);
            if (result != RawStateCommit::STORED) return {result, 0};
            const auto *sample = fields_[k].get_raw_state(key);
            if (sample == nullptr) return {RawStateCommit::INVALID_INPUT, 0};
            if (k == 0) commit_id = sample->commit_id;
        }
        return {RawStateCommit::STORED, commit_id};
    }

    bool copy(const ReadSource &source, RmiGetType part, Sample &out) const {
        const ReadDescriptorKey key{source, part};
        if (!ReadDescriptorPolicy::valid(key)) return false;
        std::array<std::size_t, 4> indices{};
        const std::size_t selected = selected_field_indices_(part, indices);
        if (selected == 0) return false;
        std::array<const typename FieldStore::Sample *, 4> samples{};
        for (std::size_t k = 0; k < selected; ++k) {
            samples[k] = fields_[k].get_raw_state(key);
            if (samples[k] == nullptr) return false;
        }
        const auto *first = samples[0];
        if (first == nullptr || first->commit_id == 0) return false;
        const Representation representation = first->representation;
        if (!representation_supported(representation) || !representation_is_fixed_width(representation))
            return false;
        const std::size_t width = representation_width(representation);
        if (width == 0 || width * selected > Bytes) return false;
        for (std::size_t k = 0; k < selected; ++k) {
            const auto *sample = samples[k];
            if (!(sample->identity == key) || sample->commit_id == 0 ||
                sample->representation != representation || sample->encoded_length != width ||
                sample->received_ms != first->received_ms || sample->origin.can_id != first->origin.can_id ||
                sample->origin.extended != first->origin.extended ||
                sample->origin.remote_transmission_request != first->origin.remote_transmission_request)
                return false;
        }
        Sample result;
        const uint8_t mask = static_cast<uint8_t>(part);
        result.source = first->identity.source;
        result.read_part = part;
        result.representation = representation;
        result.has_actual = (mask & static_cast<uint8_t>(RmiGetType::ACTUAL)) != 0;
        result.has_range = (mask & static_cast<uint8_t>(RmiGetType::RANGE)) != 0;
        result.has_step = (mask & static_cast<uint8_t>(RmiGetType::STEP)) != 0;
        for (std::size_t k = 0; k < selected; ++k) {
            const auto *sample = samples[k];
            switch (indices[k]) {
                case 0: result.actual = sample->value; break;
                case 1: result.minimum = sample->value; break;
                case 2: result.maximum = sample->value; break;
                case 3: result.step = sample->value; break;
                default: return false;
            }
            for (std::size_t j = 0; j < width; ++j)
                result.encoded[k * width + j] = sample->encoded[j];
        }
        result.length = width * selected;
        result.received_ms = first->received_ms;
        result.can_id = first->origin.can_id;
        result.extended = first->origin.extended;
        result.remote_transmission_request = first->origin.remote_transmission_request;
        result.commit_id = first->commit_id;
        result.present = true;
        out = result;
        return true;
    }

    bool get_age_ms(const ReadSource &source, RmiGetType part, uint32_t now_ms, uint32_t &age_ms) const {
        if (!ReadDescriptorPolicy::valid(ReadDescriptorKey{source, part})) return false;
        return fields_[0].get_age_ms(ReadDescriptorKey{source, part}, now_ms, age_ms);
    }

    RawStateStatus status(const ReadSource &source, RmiGetType part, uint32_t now_ms, uint32_t max_age_ms) const {
        if (!ReadDescriptorPolicy::valid(ReadDescriptorKey{source, part})) return RawStateStatus::ABSENT;
        return fields_[0].status(ReadDescriptorKey{source, part}, now_ms, max_age_ms);
    }

 private:
    static std::size_t selected_field_indices_(RmiGetType part, std::array<std::size_t, 4> &indices) {
        const uint8_t mask = static_cast<uint8_t>(part);
        std::size_t count = 0;
        if ((mask & static_cast<uint8_t>(RmiGetType::ACTUAL)) != 0) indices[count++] = 0;
        if ((mask & static_cast<uint8_t>(RmiGetType::RANGE)) != 0) {
            indices[count++] = 1;
            indices[count++] = 2;
        }
        if ((mask & static_cast<uint8_t>(RmiGetType::STEP)) != 0) indices[count++] = 3;
        return count;
    }

    static std::size_t selected_field_count_(RmiGetType part) {
        std::array<std::size_t, 4> indices{};
        return selected_field_indices_(part, indices);
    }

    // Positional field stores 0..3 hold the selected fields in canonical wire
    // order. Store 0 is written for every accepted descriptor result, so its
    // shared-core accepted commit identity is unique across descriptor parts;
    // later stores cannot exhaust after store 0 commits because their high-water
    // marks are no greater. Combined masks remain excluded by selection policy.
    std::array<FieldStore, 4> fields_{};
};
}  // namespace zehnder_comfoair_q
