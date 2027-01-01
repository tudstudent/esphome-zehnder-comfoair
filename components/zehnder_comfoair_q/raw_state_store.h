#pragma once

// Shared exact, bounded persistent reported-source storage.
//
// This header is standard C++ only. It must not depend on ESPHome, entities,
// logging, CAN drivers or clock services: a consumer receives already-decoded,
// explicitly typed samples and later reads them by explicit identity. Storage is
// fixed capacity and explicitly selected; nothing is allocated per frame and no
// source is registered by an incoming frame.
//
// The shared core owns the generic persistence guarantees used by source
// families: validate a complete selection before changing state, retain
// canonical P2 Representation/WireValue values and exact encoded bytes within an
// explicit capacity, validate before atomic replacement, allocate accepted
// commit identities with terminal exhaustion, retain receipt/origin metadata,
// expose absence/age/staleness and own copies that survive later commits.
// Source identity, selection policy, result partitions and schema/access
// extensions are supplied by the consuming layer through the Identity/Policy
// parameters; no PDO group/node or RMI source/read-part policy is defined here.

#include <array>
#include <cstddef>
#include <cstdint>

#include "representation.h"

namespace zehnder_comfoair_q {

// Opaque provenance of the exact frame that supplied a sample.
struct RawStateOrigin {
    uint32_t can_id = 0;
    bool extended = false;
    bool remote_transmission_request = false;
};

// Default identity policy: identities are directly comparable, structurally
// valid for this core, an exact match is the only accepted commit and repeated
// identities overlap. Extensions with wildcard, scope, range or partition
// validity rules supply their own policy with the same four static operations:
//   valid(identity)              selection/candidate structural validity
//   equal(selection, query)      lookup equality for get/is_selected/age/status
//   match(selection, candidate)  whether a selection accepts a commit identity
//   overlaps(left, right)        whether two selections conflict in configure()
template <typename Identity>
struct RawStateDirectPolicy {
    static bool valid(const Identity &) { return true; }
    static bool equal(const Identity &left, const Identity &right) { return left == right; }
    static bool match(const Identity &selected, const Identity &candidate) { return selected == candidate; }
    static bool overlaps(const Identity &left, const Identity &right) { return left == right; }
};

// One declared selection for an explicitly bounded store slot.
//
// `Representation::UNKNOWN` marks an unused slot. `text_capacity` is the
// NUL-inclusive capacity bound for Representation::TEXT and must be zero for
// fixed-width representations. Validation of the complete set happens in
// configure() before any stored entry or sample changes.
template <typename Identity>
struct RawStateSelection {
    Identity identity{};
    Representation representation = Representation::UNKNOWN;
    std::size_t text_capacity = 0;
};

// One exact last-accepted sample for an explicitly selected identity.
//
// `value` is the caller's verified decode of `encoded`; the store validates the
// declared representation, exact encoded bounds and canonical value shape but
// does not re-decode or silently repair the input. `encoded` owns the exact
// original wire bytes in order, up to the store's explicit byte capacity.
// `text_length` excludes the terminating NUL for TEXT and is zero otherwise.
//
// `commit_id` is a nonzero accepted-commit identity assigned by the store that
// accepted the sample. It is distinct from `received_ms`: repeating the same
// source, value and millisecond is still a new accepted commit with a new id.
// Copies of the sample own the bytes and retain the original commit_id as a
// stable snapshot.
template <typename Identity, std::size_t MaxEncodedBytes>
struct RawStateSample {
    static constexpr std::size_t MAX_ENCODED = MaxEncodedBytes;

    Identity identity{};
    Representation representation = Representation::UNKNOWN;
    WireValue value{};
    std::array<uint8_t, MaxEncodedBytes> encoded{};
    std::size_t encoded_length = 0;
    std::size_t text_length = 0;
    uint32_t received_ms = 0;
    uint64_t commit_id = 0;
    RawStateOrigin origin{};
};

// Result of a store update. Only STORED changes storage or allocates a new
// accepted commit identity; every rejection leaves the prior sample, including
// its commit_id, and the identity high-water mark unchanged. TEXT bound or width
// failures report WIDTH_MISMATCH; malformed text termination/shape reports
// INVALID_VALUE; a null encoded pointer reports INVALID_INPUT.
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

// Wrap-safe uint32 millisecond age comparison.
inline bool raw_state_age_within(uint32_t now_ms, uint32_t received_ms, uint32_t max_age_ms) {
    return uint32_t(now_ms - received_ms) <= max_age_ms;
}

// Allocate one new accepted-commit identity after all validation succeeds.
// Exhaustion is terminal for the store: the high-water mark and the caller's
// output remain unchanged so no identity is reused or manufactured.
inline bool advance_commit_identity(uint64_t &last, uint64_t &next) {
    if (last == UINT64_MAX)
        return false;
    next = ++last;
    return true;
}

#if defined(ZEHNDER_RAW_STATE_TEST_ACCESS)
// Test-build-only privileged fixture access to the store's existing
// accepted-commit identity high-water mark. The fixture support definition lives
// in test support (`tests/raw_state_test_fixture.h`), never in runtime code.
// The guard must be defined for every translation unit of the test executable
// before this header is included, and must never be defined by production or
// SDK builds. No production setter, mutable store handle or extra state is
// added.
struct RawStateStorePrivilegedTestFixture;
#endif

// Fixed-capacity persistent source store.
//
// `Capacity` bounds selected storage identities and `MaxEncodedBytes` bounds the
// exact encoded payload per selected entry; both are explicit compile-time
// capacities from the actual selected needs. No source is registered implicitly,
// no heap allocation occurs per commit and no history is retained beyond one
// last-good sample per selected identity.
//
// configure() validates the complete selection atomically. A rejected
// configuration preserves every previous entry, sample, presence flag and the
// accepted-commit high-water mark. An accepted configuration replaces the
// selection and clears every sample (all entries become absent) while preserving
// the high-water mark, so no accepted identity is reused across reconfigure.
//
// Lookup (`get_raw_state`, `is_selected`, `get_age_ms`, `status`) uses
// Policy::equal against the selected identity. `commit` resolves the supplied
// committed identity through Policy::match and retains that exact identity in
// the sample; this lets an extension retain actual origin/provenance while
// matching a selected scope or partition key.
template <typename Identity, std::size_t Capacity, std::size_t MaxEncodedBytes,
          typename Policy = RawStateDirectPolicy<Identity>>
class RawStateStore {
public:
    using Selection = RawStateSelection<Identity>;
    using Sample = RawStateSample<Identity, MaxEncodedBytes>;

    RawStateStore() = default;

    bool configure(const std::array<Selection, Capacity> &selections) {
        std::array<Entry, Capacity> next{};
        for (std::size_t i = 0; i < Capacity; ++i) {
            const Selection &selection = selections[i];
            if (selection.representation == Representation::UNKNOWN)
                continue;
            if (!Policy::valid(selection.identity) || !representation_supported(selection.representation))
                return false;
            if (selection.representation == Representation::TEXT) {
                if (selection.text_capacity == 0 || selection.text_capacity > MaxEncodedBytes)
                    return false;
            } else {
                const std::size_t width = representation_width(selection.representation);
                if (width == 0 || width > MaxEncodedBytes || selection.text_capacity != 0)
                    return false;
            }
            for (std::size_t j = 0; j < i; ++j)
                if (selections[j].representation != Representation::UNKNOWN &&
                    Policy::overlaps(selections[j].identity, selection.identity))
                    return false;
            next[i].selection = selection;
            next[i].selected = true;
        }
        entries_ = next;
        return true;
    }

    // Real read API for serving/processing consumers. Returns nullptr when the
    // identity is unselected or has not received a valid sample yet.
    //
    // The returned pointer borrows the mutable slot in this store: it stays at
    // the same address while the store lives, but the next accepted commit to
    // this selected entry replaces the pointed-to sample contents (value,
    // metadata and commit_id). Copy `RawStateSample` for a stable snapshot that
    // outlives later commits or reconfiguration. A rejected commit does not
    // replace the slot.
    const Sample *get_raw_state(const Identity &identity) const {
        const Entry *entry = find_(identity);
        return entry != nullptr && entry->present ? &entry->sample : nullptr;
    }

    bool is_selected(const Identity &identity) const { return find_(identity) != nullptr; }

    // Commits an already-decoded, explicitly typed sample.
    //
    // Caller preconditions: `value` is the exact decode of its borrowed encoded
    // bytes for the declared representation and `value.encoded` stays valid for
    // this call. For fixed-width values `value.numeric` is canonical and
    // `value.text_length` is zero; for TEXT the caller supplies the validated
    // NUL-inclusive encoded length, the text length excluding NUL and the
    // NUL-inclusive selection capacity, and the store checks only those bounds
    // and the terminal shape (it does not rescan or re-decode the value).
    //
    // The store validates selection, declared representation, encoded width or
    // text bound, non-null input and canonical value shape before touching
    // storage. A rejected commit leaves value, encoded bytes, origin, last-good
    // timestamp and commit_id unchanged, and does not consume an identity. A
    // valid commit allocates the next monotonic nonzero commit_id for this store
    // instance even when source, value and millisecond equal the previous sample,
    // and refreshes all reception metadata.
    RawStateCommit commit(const Identity &identity, const RepresentationValue &value, uint32_t received_ms,
                          const RawStateOrigin &origin) {
        Entry *entry = resolve_(identity);
        if (entry == nullptr)
            return RawStateCommit::UNSELECTED;
        if (value.representation != entry->selection.representation)
            return RawStateCommit::TYPE_MISMATCH;

        if (value.representation == Representation::TEXT) {
            if (value.encoded_length == 0 || value.encoded_length > entry->selection.text_capacity ||
                value.encoded_length > MaxEncodedBytes)
                return RawStateCommit::WIDTH_MISMATCH;
            if (value.encoded == nullptr)
                return RawStateCommit::INVALID_INPUT;
            if (value.text_length >= value.encoded_length || value.text_length + 1 != value.encoded_length ||
                value.encoded[value.text_length] != 0)
                return RawStateCommit::INVALID_VALUE;
        } else {
            const std::size_t width = representation_width(value.representation);
            if (value.encoded_length != width || value.encoded_length > MaxEncodedBytes)
                return RawStateCommit::WIDTH_MISMATCH;
            if (value.encoded == nullptr)
                return RawStateCommit::INVALID_INPUT;
            if (value.text_length != 0 || !representation_value_fits(value.representation, value.numeric))
                return RawStateCommit::INVALID_VALUE;
        }

        Sample sample;
        sample.identity = identity;
        sample.representation = value.representation;
        sample.value = value.numeric;
        for (std::size_t i = 0; i < value.encoded_length; ++i)
            sample.encoded[i] = value.encoded[i];
        sample.encoded_length = value.encoded_length;
        sample.text_length = value.text_length;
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
    bool get_age_ms(const Identity &identity, uint32_t now_ms, uint32_t &age_ms) const {
        const Sample *sample = get_raw_state(identity);
        if (sample == nullptr)
            return false;
        age_ms = uint32_t(now_ms - sample->received_ms);
        return true;
    }

    // Caller-owned staleness policy: no default expiry interval.
    RawStateStatus status(const Identity &identity, uint32_t now_ms, uint32_t max_age_ms) const {
        const Sample *sample = get_raw_state(identity);
        if (sample == nullptr)
            return RawStateStatus::ABSENT;
        return raw_state_age_within(now_ms, sample->received_ms, max_age_ms) ? RawStateStatus::PRESENT
                                                                            : RawStateStatus::STALE;
    }

private:
    struct Entry {
        Selection selection{};
        bool selected = false;
        bool present = false;
        Sample sample{};
    };

    const Entry *find_(const Identity &identity) const {
        for (const Entry &entry : entries_)
            if (entry.selected && Policy::equal(entry.selection.identity, identity))
                return &entry;
        return nullptr;
    }

    Entry *resolve_(const Identity &identity) {
        if (!Policy::valid(identity))
            return nullptr;
        for (Entry &entry : entries_)
            if (entry.selected && Policy::match(entry.selection.identity, identity))
                return &entry;
        return nullptr;
    }

    std::array<Entry, Capacity> entries_{};
    // High-water mark for accepted commit identities in this store instance.
    // Never decremented or reused; configure clears samples but not this sequence;
    // a rejected commit does not consume an id.
    uint64_t last_commit_id_ = 0;
#if defined(ZEHNDER_RAW_STATE_TEST_ACCESS)
    // Explicit test-build opt-in only: the test support fixture may seed and
    // observe the existing high-water mark. Default/production builds never
    // define the guard, so no privileged access exists there.
    friend struct RawStateStorePrivilegedTestFixture;
#endif
};

} // namespace zehnder_comfoair_q
