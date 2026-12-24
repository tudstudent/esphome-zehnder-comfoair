#pragma once

// Exact, bounded raw device-state storage.
//
// This header is standard C++ only. It must not depend on ESPHome, entities,
// logging, CAN drivers or clock services: a consumer receives already-decoded,
// explicitly typed samples and later reads them by selector identity. Storage is fixed
// capacity and explicitly selected; nothing is allocated per frame and no
// endpoint is registered by an incoming CAN id.

#include <array>
#include <cstddef>
#include <cstdint>

#include "pdo_decode.h"

namespace zehnder_comfoair_q {

// Selector identity and actual source provenance are deliberately distinct.
struct StateIdentity {
    uint16_t endpoint = 0;
    bool any_node = true;
    uint8_t node = 0;
    uint8_t group = 0;  // Provenance only; never part of a state key.
};
inline bool state_identity_valid(const StateIdentity &id) {
    return id.endpoint <= 0x3fff && id.node <= 0x3f && (!id.any_node || id.node == 0);
}
inline bool state_key_equal(const StateIdentity &a, const StateIdentity &b) {
    return a.endpoint == b.endpoint && a.any_node == b.any_node && a.node == b.node;
}

// Opaque provenance of the exact CAN frame that supplied a sample.
struct RawStateOrigin {
    uint32_t can_id = 0;
    bool extended = false;
    bool remote_transmission_request = false;
};

// One exact last-received sample for an explicitly selected endpoint.
//
// `value` is the caller's verified decode of `encoded`; the store does not
// re-decode it. `encoded` is the original wire payload in order, up to the
// classic CAN limit of eight bytes.
struct RawStateSample {
    static constexpr std::size_t MAX_ENCODED = 8;

    StateIdentity identity{};
    PdoType type = PdoType::NONE;
    PdoValue value{};
    uint8_t encoded[MAX_ENCODED] = {};
    uint8_t encoded_length = 0;
    uint32_t received_ms = 0;
    uint64_t commit_id = 0;  // Nonzero bridge commit identity; not wire data or time.
    RawStateOrigin origin{};
};

// Result of a store update. Only STORED changes storage.
enum class RawStateCommit : uint8_t {
    STORED,
    UNSELECTED,
    TYPE_MISMATCH,
    WIDTH_MISMATCH,
    INVALID_VALUE,
    INVALID_INPUT,
    IDENTITY_EXHAUSTED,
};

// Missing, present-but-within-age and present-but-too-old are distinct. A
// malformed frame is not a state: it is rejected by commit() and the previous
// sample stays intact. Zero is a normal present sample.
enum class RawStateStatus : uint8_t {
    ABSENT,
    PRESENT,
    STALE,
};

inline bool raw_state_type_is_signed(PdoType type) {
    return type == PdoType::INT8 || type == PdoType::INT16 || type == PdoType::INT64;
}

// Wrap-safe uint32 millisecond age comparison.
inline bool raw_state_age_within(uint32_t now_ms, uint32_t received_ms, uint32_t max_age_ms) {
    return uint32_t(now_ms - received_ms) <= max_age_ms;
}

// True when value is a canonical representation of the declared type: the
// declared replay width, matching signedness and no stray high bits (signed
// values must be properly sign-extended). This validates, it does not repair.
inline bool raw_state_value_fits(PdoType type, const PdoValue &value) {
    const std::size_t width = pdo_type_size(type);
    if (width == 0 || value.is_signed != raw_state_type_is_signed(type))
        return false;
    if (type == PdoType::BOOL)
        return value.raw <= 1;
    if (width == 8)
        return true;

    const unsigned bits = unsigned(width) * 8;
    const uint64_t low_mask = (uint64_t(1) << bits) - 1;
    if (!value.is_signed)
        return (value.raw & ~low_mask) == 0;

    const uint64_t sign_bit = uint64_t(1) << (bits - 1);
    const uint64_t upper = value.raw & ~low_mask;
    return upper == ((value.raw & sign_bit) != 0 ? ~low_mask : 0);
}

// Allocate only after all commit validation. Exhaustion leaves both values intact.
inline bool advance_commit_identity(uint64_t &last, uint64_t &next) {
    if (last == UINT64_MAX)
        return false;
    next = ++last;
    return true;
}

// Fixed-capacity numeric store. Configure validates the complete selector set
// before changing any entry. NONE marks an unused slot; invalid or overlapping
// selectors reject the whole configuration and preserve all previous samples.
template <std::size_t Capacity>
class RawStateStore {
public:
    struct Selection {
        StateIdentity identity{};
        PdoType type = PdoType::NONE;
    };

    RawStateStore() = default;
    bool configure(const std::array<Selection, Capacity> &selections) {
        for (std::size_t i = 0; i < Capacity; ++i) {
            if (selections[i].type == PdoType::NONE) continue;
            if (!state_identity_valid(selections[i].identity) || !pdo_type_size(selections[i].type)) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (selections[j].type != PdoType::NONE &&
                    selections[j].identity.endpoint == selections[i].identity.endpoint &&
                    (selections[j].identity.any_node || selections[i].identity.any_node ||
                     selections[j].identity.node == selections[i].identity.node)) return false;
        }
        entries_ = {};
        for (std::size_t i = 0; i < Capacity; ++i) {
            entries_[i].selection = selections[i];
            entries_[i].selected = selections[i].type != PdoType::NONE;
        }
        return true;
    }

    // Real read API for serving/processing consumers. Returns nullptr when the
    // endpoint is unselected or has not received a valid sample yet.
    const RawStateSample *get_raw_state(const StateIdentity &identity) const {
        const Entry *entry = find_(identity);
        return entry != nullptr && entry->present ? &entry->sample : nullptr;
    }

    bool is_selected(const StateIdentity &identity) const { return find_(identity) != nullptr; }

    // Commits an already-decoded, explicitly typed sample.
    //
    // Caller preconditions: `value` is the exact decode of `encoded` (same
    // declared type and width) and `encoded` stays valid for this call. The
    // store validates selection, declared type, encoded width, null input and
    // canonical value bits before touching storage. A rejected commit leaves
    // value, encoded bytes, origin and last-good timestamp unchanged. A valid
    // repeated value still refreshes all reception metadata.
    RawStateCommit commit(const StateIdentity &identity, PdoType type, const PdoValue &value,
                          const uint8_t *encoded, std::size_t encoded_length,
                          uint32_t received_ms, const RawStateOrigin &origin) {
        Entry *entry = nullptr;
        if (!identity.any_node && state_identity_valid(identity))
            for (auto &candidate : entries_)
                if (candidate.selected && candidate.selection.identity.endpoint == identity.endpoint &&
                    (candidate.selection.identity.any_node || candidate.selection.identity.node == identity.node)) {
                    entry = &candidate;
                    break;
                }
        if (entry == nullptr)
            return RawStateCommit::UNSELECTED;
        if (type != entry->selection.type)
            return RawStateCommit::TYPE_MISMATCH;

        const std::size_t width = pdo_type_size(type);
        if (encoded_length > RawStateSample::MAX_ENCODED || encoded_length != width)
            return RawStateCommit::WIDTH_MISMATCH;
        if (encoded == nullptr)
            return RawStateCommit::INVALID_INPUT;
        if (!raw_state_value_fits(type, value))
            return RawStateCommit::INVALID_VALUE;

        RawStateSample sample;
        sample.identity = identity;
        sample.type = type;
        sample.value = value;
        for (std::size_t i = 0; i < encoded_length; i++)
            sample.encoded[i] = encoded[i];
        sample.encoded_length = uint8_t(encoded_length);
        sample.received_ms = received_ms;
        sample.origin = origin;
        if (!advance_commit_identity(last_commit_id_, sample.commit_id))
            return RawStateCommit::IDENTITY_EXHAUSTED;
        entry->sample = sample;
        entry->present = true;
        return RawStateCommit::STORED;
    }

    // Age of the last valid sample in wrap-safe uint32 milliseconds. Returns
    // false when there is no sample; the age is reported regardless of staleness.
    bool get_age_ms(const StateIdentity &identity, uint32_t now_ms, uint32_t &age_ms) const {
        const RawStateSample *sample = get_raw_state(identity);
        if (sample == nullptr)
            return false;
        age_ms = uint32_t(now_ms - sample->received_ms);
        return true;
    }

    // Caller-owned staleness policy: no default expiry interval.
    RawStateStatus status(const StateIdentity &identity, uint32_t now_ms, uint32_t max_age_ms) const {
        const RawStateSample *sample = get_raw_state(identity);
        if (sample == nullptr)
            return RawStateStatus::ABSENT;
        return raw_state_age_within(now_ms, sample->received_ms, max_age_ms) ? RawStateStatus::PRESENT
                                                                            : RawStateStatus::STALE;
    }

private:
    struct Entry {
        Selection selection{{}, PdoType::NONE};
        bool selected = false;
        bool present = false;
        RawStateSample sample{};
    };

    const Entry *find_(const StateIdentity &identity) const {
        for (const Entry &entry : entries_)
            if (entry.selected && state_key_equal(entry.selection.identity, identity))
                return &entry;
        return nullptr;
    }

    Entry *find_(const StateIdentity &identity) {
        for (Entry &entry : entries_)
            if (entry.selected && state_key_equal(entry.selection.identity, identity))
                return &entry;
        return nullptr;
    }

    std::array<Entry, Capacity> entries_{};
    // configure clears samples, never the identity sequence. No stale token reuse.
    uint64_t last_commit_id_ = 0;
};

} // namespace zehnder_comfoair_q
