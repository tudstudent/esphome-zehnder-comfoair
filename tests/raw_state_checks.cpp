// Pure shared persistent-source store checks: no ESPHome headers, no device, no clock.
//
// The production code compiled here is raw_state_store.h and the accepted P2
// representation.h it consumes, plus the P4 selected-PDO policy/identity from
// pdo_pipeline.h. See tests/test_startup.py and tests/test_entity_free.py for
// the real ESPHome host integration of the selected PDO receive/store/serve path.

#include "pdo_pipeline.h"
#include "raw_state_store.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {

std::size_t g_allocations = 0;
int g_failures = 0;

void check(bool condition, const char *contract) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", contract);
    if (!condition)
        ++g_failures;
}

}  // namespace

// Count heap use so commit/read loops can prove per-frame allocation is absent.
void *operator new(std::size_t size) {
    ++g_allocations;
    if (void *pointer = std::malloc(size == 0 ? 1 : size))
        return pointer;
    throw std::bad_alloc();
}

void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void *pointer) noexcept { std::free(pointer); }
void operator delete[](void *pointer) noexcept { std::free(pointer); }
void operator delete(void *pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void *pointer, std::size_t) noexcept { std::free(pointer); }

namespace {

using namespace zehnder_comfoair_q;

RawStateOrigin make_origin(uint32_t can_id, bool extended = true, bool rtr = false) {
    RawStateOrigin origin;
    origin.can_id = can_id;
    origin.extended = extended;
    origin.remote_transmission_request = rtr;
    return origin;
}

RepresentationValue make_fixed_value(Representation representation, uint64_t raw, bool is_signed,
                                     const uint8_t *encoded, std::size_t encoded_length) {
    RepresentationValue value;
    value.representation = representation;
    value.numeric.raw = raw;
    value.numeric.is_signed = is_signed;
    value.encoded = encoded;
    value.encoded_length = encoded_length;
    value.text_length = 0;
    return value;
}

RepresentationValue make_text_value(const uint8_t *encoded, std::size_t encoded_length, std::size_t text_length) {
    RepresentationValue value;
    value.representation = Representation::TEXT;
    value.numeric = WireValue{};
    value.encoded = encoded;
    value.encoded_length = encoded_length;
    value.text_length = text_length;
    return value;
}

template <typename Identity, std::size_t MaxEncodedBytes>
bool equal_samples(const RawStateSample<Identity, MaxEncodedBytes> &left,
                   const RawStateSample<Identity, MaxEncodedBytes> &right) {
    if (!(left.identity == right.identity) || left.representation != right.representation ||
        left.value.raw != right.value.raw || left.value.is_signed != right.value.is_signed ||
        left.encoded_length != right.encoded_length || left.text_length != right.text_length ||
        left.received_ms != right.received_ms || left.commit_id != right.commit_id ||
        left.origin.can_id != right.origin.can_id || left.origin.extended != right.origin.extended ||
        left.origin.remote_transmission_request != right.origin.remote_transmission_request)
        return false;
    for (std::size_t i = 0; i < left.encoded_length; ++i)
        if (left.encoded[i] != right.encoded[i])
            return false;
    return true;
}

struct PartitionKey {
    uint16_t source = 0;
    uint8_t partition = 0;

    bool operator==(const PartitionKey &other) const {
        return source == other.source && partition == other.partition;
    }
};

struct ScopedKey {
    uint8_t endpoint = 0;
    uint8_t node = 0;
    bool any_node = false;

    bool operator==(const ScopedKey &other) const {
        return endpoint == other.endpoint && node == other.node && any_node == other.any_node;
    }
};

struct ScopedPolicy {
    static bool valid(const ScopedKey &key) {
        return key.endpoint != 0 && (key.any_node ? key.node == 0 : (key.node >= 1 && key.node <= 3));
    }
    static bool equal(const ScopedKey &left, const ScopedKey &right) { return left == right; }
    static bool match(const ScopedKey &selected, const ScopedKey &candidate) {
        return !candidate.any_node && valid(candidate) && selected.endpoint == candidate.endpoint &&
               (selected.any_node || selected.node == candidate.node);
    }
    static bool overlaps(const ScopedKey &left, const ScopedKey &right) {
        return left.endpoint == right.endpoint && (left.any_node || right.any_node || left.node == right.node);
    }
};

void test_configuration_contract() {
    RawStateStore<uint16_t, 0, 8> empty;
    const std::array<RawStateStore<uint16_t, 0, 8>::Selection, 0> no_selections{};
    check(empty.configure(no_selections), "empty selection is a valid configuration");
    const uint8_t bytes[4] = {1, 2, 3, 4};
    constexpr uint64_t decoded_bytes_u32 = 0x04030201u;
    check(!empty.is_selected(81), "empty selection selects nothing");
    check(empty.get_raw_state(81) == nullptr, "empty selection has no sample");
    check(empty.commit(81, make_fixed_value(Representation::UINT32, decoded_bytes_u32, false, bytes, 4), 0,
                       make_origin(1)) == RawStateCommit::UNSELECTED,
          "empty selection rejects every commit");

    RawStateStore<uint16_t, 1, 8> unconfigured;
    check(!unconfigured.is_selected(81), "unconfigured store selects nothing");
    check(unconfigured.commit(81, make_fixed_value(Representation::UINT32, decoded_bytes_u32, false, bytes, 4), 0,
                              make_origin(1)) == RawStateCommit::UNSELECTED,
          "unconfigured store rejects every commit");

    using Store = RawStateStore<uint16_t, 3, 8>;
    const std::array<Store::Selection, 3> selections{{
        {uint16_t(21), Representation::UNKNOWN, 0},
        {uint16_t(22), Representation::UINT8, 0},
        {uint16_t(23), Representation::UINT16, 0},
    }};
    Store store;
    check(store.configure(selections), "UNKNOWN slots are ignored and valid selections configure");
    check(!store.is_selected(21), "UNKNOWN slot is not selectable even with a non-default identity");
    check(store.is_selected(22) && store.is_selected(23), "valid definitions next to an unused slot are selected");
    check(store.commit(21, make_fixed_value(Representation::UINT8, 1, false, bytes, 1), 0, make_origin(1)) ==
              RawStateCommit::UNSELECTED,
          "unused slot rejects commits");
    check(store.commit(22, make_fixed_value(Representation::UINT8, 1, false, bytes, 1), 0, make_origin(1)) ==
              RawStateCommit::STORED,
          "valid selection next to an unused slot stores");

    using NarrowStore = RawStateStore<uint16_t, 2, 4>;
    const std::array<NarrowStore::Selection, 2> narrow_selections{{
        {uint16_t(31), Representation::UINT8, 0},
        {uint16_t(32), Representation::UINT32, 0},
    }};
    NarrowStore narrow;
    check(narrow.configure(narrow_selections), "store with explicit four-byte bound configures valid selectors");
    check(narrow.commit(32, make_fixed_value(Representation::UINT32, decoded_bytes_u32, false, bytes, 4), 0,
                        make_origin(1)) == RawStateCommit::STORED,
          "four-byte value stores within explicit four-byte capacity");
    const auto stored = *narrow.get_raw_state(32);
    check(stored.value.raw == decoded_bytes_u32 && !stored.value.is_signed &&
              std::memcmp(stored.encoded.data(), bytes, 4) == 0,
          "four-byte value retains its literal little-endian decode and original bytes");
    const std::array<NarrowStore::Selection, 2> too_wide{{
        {uint16_t(31), Representation::UINT8, 0},
        {uint16_t(32), Representation::UINT64, 0},
    }};
    check(!narrow.configure(too_wide), "fixed-width selection wider than store capacity is rejected");
    check(equal_samples(stored, *narrow.get_raw_state(32)),
          "rejected over-wide configuration preserves retained sample and identity");

    using InvalidStore = RawStateStore<uint16_t, 2, 8>;
    const InvalidStore::Selection first_valid{uint16_t(1), Representation::UINT8, 0};
    const auto expect_invalid = [&first_valid](const InvalidStore::Selection &second_valid, const char *contract) {
        InvalidStore invalid;
        const std::array<InvalidStore::Selection, 2> configuration{first_valid, second_valid};
        check(!invalid.configure(configuration), contract);
        check(!invalid.is_selected(1) && !invalid.is_selected(2),
              "rejected selection does not partially configure entries");
    };
    expect_invalid({uint16_t(1), Representation::UINT16, 0}, "duplicate identity selection is rejected");
    expect_invalid({uint16_t(2), Representation::INT32, 0}, "unadopted INT32 representation is rejected");
    expect_invalid({uint16_t(2), Representation::TIME, 0}, "unadopted TIME representation is rejected");
    expect_invalid({uint16_t(2), Representation::UINT8, 1}, "fixed-width nonzero text capacity is rejected");
    expect_invalid({uint16_t(2), Representation::TEXT, 0}, "zero TEXT capacity is rejected");
    expect_invalid({uint16_t(2), Representation::TEXT, 9}, "TEXT capacity above store capacity is rejected");
    expect_invalid({uint16_t(2), static_cast<Representation>(0x0C), 0}, "unknown representation is rejected");
    InvalidStore valid_duplicate;
    const std::array<InvalidStore::Selection, 2> distinct_config{
        first_valid, {uint16_t(2), Representation::UINT8, 0}};
    check(valid_duplicate.configure(distinct_config),
          "distinct identities with identical representations configure");
}

void test_duration_boundaries_and_atomicity() {
    using Store = RawStateStore<uint16_t, 2, 8>;
    const std::array<Store::Selection, 2> selections{{
        {uint16_t(81), Representation::UINT32, 0},
        {uint16_t(82), Representation::UINT32, 0},
    }};
    Store store;
    check(store.configure(selections), "duration selections configure");

    check(store.is_selected(81) && store.is_selected(82), "both declared endpoints are selected");
    check(!store.is_selected(80) && !store.is_selected(83), "neighbouring ids are unselected");
    check(store.get_raw_state(81) == nullptr, "no sample exists before the first receive");
    check(store.status(81, 100, 10) == RawStateStatus::ABSENT, "missing is not stale and not present");

    const uint8_t zero[4] = {0, 0, 0, 0};
    check(store.commit(81, make_fixed_value(Representation::UINT32, 0, false, zero, 4), 1000, make_origin(0x144001)) ==
              RawStateCommit::STORED,
          "zero UINT32 stores successfully");
    const auto *zero_sample = store.get_raw_state(81);
    check(zero_sample != nullptr && zero_sample->identity == 81 && zero_sample->value.raw == 0 &&
              zero_sample->representation == Representation::UINT32 && zero_sample->text_length == 0,
          "zero is a present canonical sample, not absence");
    check(store.get_raw_state(82) == nullptr, "storing one endpoint does not invent another");

    const uint8_t max_bytes[4] = {0xff, 0xff, 0xff, 0xff};
    const RawStateOrigin max_origin = make_origin(0x14C141, true, false);
    check(store.commit(82, make_fixed_value(Representation::UINT32, uint64_t(0xffffffffu), false, max_bytes, 4), 2000,
                       max_origin) == RawStateCommit::STORED,
          "UINT32 maximum stores successfully");
    const auto *max_sample = store.get_raw_state(82);
    check(max_sample != nullptr && max_sample->identity == 82 &&
              max_sample->representation == Representation::UINT32 && max_sample->value.raw == uint64_t(0xffffffffu),
          "UINT32 maximum keeps all bits exactly with canonical value shape");
    check(max_sample != nullptr && max_sample->encoded_length == 4 &&
              std::memcmp(max_sample->encoded.data(), max_bytes, 4) == 0,
          "UINT32 maximum keeps the original encoded bytes");
    check(max_sample != nullptr && max_sample->origin.can_id == 0x14C141u && max_sample->origin.extended &&
              !max_sample->origin.remote_transmission_request,
          "origin preserves full CAN id and extended/RTR flags");

    // Same numeric value with a different full origin: value and bytes must stay
    // exact while every reception metadata field refreshes.
    const auto max_snapshot = *max_sample;
    const RawStateOrigin refreshed_origin = make_origin(0x7AFE42, false, true);
    check(store.commit(82, make_fixed_value(Representation::UINT32, uint64_t(0xffffffffu), false, max_bytes, 4), 2500,
                       refreshed_origin) == RawStateCommit::STORED,
          "an unchanged value still commits");
    const auto *refreshed = store.get_raw_state(82);
    check(refreshed != nullptr && refreshed->identity == 82 && refreshed->value.raw == uint64_t(0xffffffffu) &&
              refreshed->encoded_length == 4 && std::memcmp(refreshed->encoded.data(), max_bytes, 4) == 0,
          "an unchanged value preserves the exact value and encoded bytes");
    check(refreshed != nullptr && refreshed->received_ms == 2500 && refreshed->origin.can_id == 0x7AFE42u &&
              !refreshed->origin.extended && refreshed->origin.remote_transmission_request,
          "an unchanged value refreshes receipt time and the complete origin");
    check(refreshed != nullptr && refreshed->commit_id != 0 && refreshed->commit_id != max_snapshot.commit_id &&
              refreshed->commit_id > max_snapshot.commit_id,
          "an unchanged value still allocates a distinct accepted commit identity");

    // Every rejection must leave value, bytes, origin and timestamp untouched.
    const auto before = *store.get_raw_state(82);
    const uint8_t three[3] = {1, 2, 3};
    const RawStateOrigin rejected_origin = make_origin(0x999999, false, true);
    check(store.commit(999, make_fixed_value(Representation::UINT32, 1, false, max_bytes, 4), 9000, rejected_origin) ==
              RawStateCommit::UNSELECTED,
          "unselected endpoint is rejected");
    check(store.commit(82, make_fixed_value(Representation::UINT16, 1, false, three, 2), 9000, rejected_origin) ==
              RawStateCommit::TYPE_MISMATCH,
          "a different declared representation is rejected");
    check(store.commit(82, make_fixed_value(Representation::UINT32, 1, false, three, 3), 9000, rejected_origin) ==
              RawStateCommit::WIDTH_MISMATCH,
          "a wrong encoded width is rejected");
    check(store.commit(82, make_fixed_value(Representation::UINT32, 1, false, nullptr, 4), 9000, rejected_origin) ==
              RawStateCommit::INVALID_INPUT,
          "a null encoded pointer is rejected");
    check(store.commit(82, make_fixed_value(Representation::UINT32, 1, true, max_bytes, 4), 9000, rejected_origin) ==
              RawStateCommit::INVALID_VALUE,
          "a signed value for an unsigned representation is rejected");
    auto bad_text_length = make_fixed_value(Representation::UINT32, 1, false, max_bytes, 4);
    bad_text_length.text_length = 1;
    check(store.commit(82, bad_text_length, 9000, rejected_origin) == RawStateCommit::INVALID_VALUE,
          "fixed-width value with nonzero text length is rejected");
    auto overflow_value = make_fixed_value(Representation::UINT32, uint64_t(0x100000000ull), false, max_bytes, 4);
    check(store.commit(82, overflow_value, 9000, rejected_origin) == RawStateCommit::INVALID_VALUE,
          "stray high bits for the declared width are rejected");
    const uint8_t nine[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    check(store.commit(82, make_fixed_value(Representation::UINT32, 1, false, nine, 9), 9500, rejected_origin) ==
              RawStateCommit::WIDTH_MISMATCH,
          "encoded length above the 8-byte bound is rejected");
    const auto *after = store.get_raw_state(82);
    check(after != nullptr && equal_samples(before, *after),
          "every rejected update is atomic and preserves the last valid sample");

    // Wrap-safe ages and caller-owned staleness.
    const uint8_t seven[4] = {7, 0, 0, 0};
    check(store.commit(81, make_fixed_value(Representation::UINT32, 7, false, seven, 4), 0xfffffff0u,
                       make_origin(0x144001)) == RawStateCommit::STORED,
          "sample near the uint32 timestamp wrap stores");
    uint32_t age = 0;
    check(store.get_age_ms(81, 0x00000010u, age) && age == 32,
          "age subtraction is wrap-safe across uint32 rollover");
    check(store.status(81, 0x00000010u, 32) == RawStateStatus::PRESENT,
          "caller max age exactly matches the wrapped age");
    check(store.status(81, 0x00000010u, 31) == RawStateStatus::STALE,
          "caller max age below the wrapped age reports stale");
    check(store.status(81, 0xfffffff0u, 0) == RawStateStatus::PRESENT,
          "zero elapsed time is present for a zero max age");
    check(store.status(81, 0xfffffff1u, 0) == RawStateStatus::STALE,
          "one millisecond beyond a zero max age is stale");
    check(!store.get_age_ms(80, 0x00000010u, age), "age query for an unselected identity is absent");
}

void test_commit_identity_lifecycle() {
    using Store = RawStateStore<uint16_t, 2, 8>;
    const std::array<Store::Selection, 2> selections{{
        {uint16_t(81), Representation::UINT32, 0},
        {uint16_t(82), Representation::UINT32, 0},
    }};
    Store store;
    check(store.configure(selections), "identity lifecycle selections configure");
    const uint8_t value_seven[4] = {7, 0, 0, 0};
    const RawStateOrigin origin = make_origin(0x144041, true, false);

    check(store.get_raw_state(81) == nullptr, "no accepted identity exists before a valid commit");
    check(store.commit(81, make_fixed_value(Representation::UINT32, 7, false, value_seven, 4), 7, origin) ==
              RawStateCommit::STORED,
          "first accepted commit stores");
    const auto first_snapshot = *store.get_raw_state(81);
    check(first_snapshot.commit_id == 1, "first accepted commit identity starts at one, not timestamp");
    const auto *borrowed = store.get_raw_state(81);

    check(store.commit(81, make_fixed_value(Representation::UINT32, 7, false, value_seven, 4), 7, origin) ==
              RawStateCommit::STORED,
          "second identical-source same-value same-millisecond commit is accepted");
    const auto second_snapshot = *store.get_raw_state(81);
    check(second_snapshot.commit_id == first_snapshot.commit_id + 1,
          "equal-time equal-value repeats receive the next stable commit identity");
    auto second_without_identity = second_snapshot;
    auto first_without_identity = first_snapshot;
    second_without_identity.commit_id = 0;
    first_without_identity.commit_id = 0;
    check(equal_samples(first_without_identity, second_without_identity),
          "same-millisecond repeat changes only the accepted commit identity");
    check(first_snapshot.commit_id == 1 && first_snapshot.value.raw == 7 && first_snapshot.received_ms == 7,
          "copied snapshot retains its original commit identity and payload");
    check(borrowed == store.get_raw_state(81) && borrowed->commit_id == second_snapshot.commit_id &&
              borrowed->value.raw == 7,
          "borrowed pointer observes the replacement sample and new identity");

    // Rejections neither alter the stored sample nor consume identities.
    const uint8_t three[3] = {1, 2, 3};
    const RawStateOrigin rejected_origin = make_origin(0x148041, true, false);
    const uint64_t before_rejections = second_snapshot.commit_id;
    check(store.commit(80, make_fixed_value(Representation::UINT32, 1, false, value_seven, 4), 7, rejected_origin) ==
              RawStateCommit::UNSELECTED,
          "unselected rejection before storage is rejected");
    check(store.commit(81, make_fixed_value(Representation::UINT16, 1, false, three, 2), 7, rejected_origin) ==
              RawStateCommit::TYPE_MISMATCH,
          "type rejection is rejected");
    check(store.commit(81, make_fixed_value(Representation::UINT32, 1, false, three, 3), 7, rejected_origin) ==
              RawStateCommit::WIDTH_MISMATCH,
          "width rejection is rejected");
    check(store.commit(81, make_fixed_value(Representation::UINT32, 1, false, nullptr, 4), 7, rejected_origin) ==
              RawStateCommit::INVALID_INPUT,
          "null pointer rejection is rejected");
    check(store.commit(81, make_fixed_value(Representation::UINT32, 1, true, value_seven, 4), 7, rejected_origin) ==
              RawStateCommit::INVALID_VALUE,
          "non-canonical value rejection is rejected");
    check(equal_samples(second_snapshot, *store.get_raw_state(81)),
          "rejections retain the stored sample and its accepted commit identity");

    const uint8_t value_nine[4] = {9, 0, 0, 0};
    check(store.commit(81, make_fixed_value(Representation::UINT32, 9, false, value_nine, 4), 7, origin) ==
              RawStateCommit::STORED,
          "commit after rejections stores");
    const auto after_rejections = *store.get_raw_state(81);
    check(after_rejections.commit_id == before_rejections + 1,
          "rejections do not consume accepted commit identities");
    check(second_snapshot.commit_id == before_rejections && second_snapshot.value.raw == 7,
          "earlier copied snapshot retains identity and value after later accepted commit");

    Store fresh;
    check(fresh.configure(selections), "fresh store configures for rejected-first-input case");
    check(fresh.commit(81, make_fixed_value(Representation::UINT32, 1, false, three, 3), 7, origin) ==
              RawStateCommit::WIDTH_MISMATCH,
          "fresh store rejects malformed input");
    check(fresh.get_raw_state(81) == nullptr, "rejected first input does not create a sample");
    check(fresh.commit(81, make_fixed_value(Representation::UINT32, 7, false, value_seven, 4), 7, origin) ==
              RawStateCommit::STORED,
          "fresh store accepts later valid input");
    check(fresh.get_raw_state(81)->commit_id == 1,
          "rejected absent input does not manufacture an accepted identity");

    const auto endpoint_81 = *store.get_raw_state(81);
    const uint8_t sentinel[4] = {0xff, 0xff, 0xff, 0xff};
    check(store.commit(82, make_fixed_value(Representation::UINT32, uint64_t(0xffffffffu), false, sentinel, 4), 7,
                       origin) == RawStateCommit::STORED,
          "second selected endpoint stores");
    const auto endpoint_82 = *store.get_raw_state(82);
    check(endpoint_82.commit_id == endpoint_81.commit_id + 1 && endpoint_82.commit_id != endpoint_81.commit_id,
          "accepted identities are distinct across endpoints in one store sequence");
    check(equal_samples(endpoint_81, *store.get_raw_state(81)),
          "committing one endpoint leaves another endpoint's identity intact");

    uint64_t last = UINT64_MAX - 1;
    uint64_t next = 0;
    check(advance_commit_identity(last, next) && next == UINT64_MAX && last == UINT64_MAX,
          "identity allocation reaches the final uint64 value once");
    next = 123;
    check(!advance_commit_identity(last, next) && next == 123 && last == UINT64_MAX,
          "identity exhaustion leaves high-water mark and output unchanged");
}

void test_configure_atomicity_and_identity_lifecycle() {
    using Store = RawStateStore<uint16_t, 2, 4>;
    const std::array<Store::Selection, 2> selections{{
        {uint16_t(81), Representation::UINT32, 0},
        {uint16_t(82), Representation::UINT32, 0},
    }};
    Store store;
    check(store.configure(selections), "atomic configure test store configures");
    const uint8_t seven[4] = {7, 0, 0, 0};
    const uint8_t nine[4] = {9, 0, 0, 0};
    const RawStateOrigin origin = make_origin(0x144041);
    check(store.commit(81, make_fixed_value(Representation::UINT32, 7, false, seven, 4), 7, origin) ==
              RawStateCommit::STORED,
          "atomic configure test first sample stores");
    check(store.commit(82, make_fixed_value(Representation::UINT32, 9, false, nine, 4), 8, origin) ==
              RawStateCommit::STORED,
          "atomic configure test second sample stores");
    const auto sample_81 = *store.get_raw_state(81);
    const auto sample_82 = *store.get_raw_state(82);

    const std::array<std::array<Store::Selection, 2>, 6> rejected_configurations{{
        {{{uint16_t(81), Representation::UINT32, 0}, {uint16_t(81), Representation::UINT16, 0}}},
        {{{uint16_t(81), Representation::UINT32, 0}, {uint16_t(83), Representation::INT32, 0}}},
        {{{uint16_t(81), Representation::UINT32, 0}, {uint16_t(83), Representation::UINT8, 1}}},
        {{{uint16_t(81), Representation::UINT32, 0}, {uint16_t(83), Representation::UINT64, 0}}},
        {{{uint16_t(81), Representation::UINT32, 0}, {uint16_t(83), Representation::TEXT, 5}}},
        {{{uint16_t(83), Representation::UINT32, 0}, {uint16_t(83), Representation::UINT32, 0}}},
    }};
    for (const auto &configuration : rejected_configurations) {
        check(!store.configure(configuration), "rejected reconfigure is refused atomically");
        check(store.is_selected(81) && store.is_selected(82) && !store.is_selected(83),
              "rejected reconfigure preserves the complete previous selection");
        check(equal_samples(sample_81, *store.get_raw_state(81)) &&
                  equal_samples(sample_82, *store.get_raw_state(82)),
              "rejected reconfigure preserves retained samples and identities");
    }
    const uint8_t eleven[4] = {11, 0, 0, 0};
    check(store.commit(81, make_fixed_value(Representation::UINT32, 11, false, eleven, 4), 9, origin) ==
              RawStateCommit::STORED,
          "commit succeeds after rejected reconfigurations");
    check(store.get_raw_state(81)->commit_id == 3,
          "rejected reconfigurations do not consume accepted commit identity");

    const std::array<Store::Selection, 2> reconfigured{{
        {uint16_t(83), Representation::UINT16, 0},
        {uint16_t(0), Representation::UNKNOWN, 0},
    }};
    check(store.configure(reconfigured), "valid reconfigure with an unused slot is accepted");
    check(!store.is_selected(81) && !store.is_selected(82) && store.is_selected(83),
          "accepted reconfigure replaces the selection");
    check(store.get_raw_state(83) == nullptr && store.status(83, 10, 10) == RawStateStatus::ABSENT,
          "accepted reconfigure clears samples to explicit absence");
    check(sample_81.commit_id == 1 && sample_82.commit_id == 2 && sample_81.value.raw == 7 &&
              sample_82.value.raw == 9 && sample_81.received_ms == 7 && sample_82.received_ms == 8,
          "copied snapshots retain original identities independent of reconfiguration");
    const uint8_t uint16_bytes[2] = {0x34, 0x12};
    check(store.commit(83, make_fixed_value(Representation::UINT16, 0x1234, false, uint16_bytes, 2), 10, origin) ==
              RawStateCommit::STORED,
          "new selection commits after reconfiguration");
    check(store.get_raw_state(83)->commit_id == 4,
          "accepted reconfigure preserves identity high-water mark without reuse");

    const std::array<Store::Selection, 2> empty_selection{{
        {uint16_t(0), Representation::UNKNOWN, 0},
        {uint16_t(0), Representation::UNKNOWN, 0},
    }};
    check(store.configure(empty_selection), "empty reconfigure is accepted");
    check(!store.is_selected(83) && store.get_raw_state(83) == nullptr,
          "empty reconfigure clears selection and samples");
    check(store.commit(83, make_fixed_value(Representation::UINT16, 0x1234, false, uint16_bytes, 2), 11, origin) ==
              RawStateCommit::UNSELECTED,
          "empty reconfigure rejects commits");
    check(store.configure(reconfigured), "reconfigure back after empty selection is accepted");
    check(store.get_raw_state(83) == nullptr, "reconfigure back starts absent again");
    const uint8_t uint16_5678_bytes[2] = {0x78, 0x56};
    check(store.commit(83, make_fixed_value(Representation::UINT16, 0x5678, false, uint16_5678_bytes, 2), 12,
                       origin) == RawStateCommit::STORED,
          "commit after empty reconfigure stores");
    const auto *final_uint16 = store.get_raw_state(83);
    check(final_uint16 != nullptr && final_uint16->value.raw == 0x5678 && !final_uint16->value.is_signed &&
              final_uint16->encoded_length == 2 && final_uint16->encoded[0] == 0x78 &&
              final_uint16->encoded[1] == 0x56,
          "reconfigured UINT16 retains its literal little-endian decode and original bytes");
    check(final_uint16 != nullptr && final_uint16->commit_id == 5,
          "empty and subsequent accepted reconfigures never reuse accepted identities");
}

void test_wide_and_narrow_exact_values() {
    using WideStore = RawStateStore<uint16_t, 1, 8>;
    const std::array<WideStore::Selection, 1> wide{{{uint16_t(100), Representation::INT64, 0}}};
    WideStore wide_store;
    check(wide_store.configure(wide), "INT64 selection configures");

    const uint8_t int64_min[8] = {0, 0, 0, 0, 0, 0, 0, 0x80};
    check(wide_store.commit(100, make_fixed_value(Representation::INT64, uint64_t(0x8000000000000000ull), true,
                                                   int64_min, 8),
                            10, make_origin(0x190141)) == RawStateCommit::STORED,
          "INT64_MIN stores with all 64 bits");
    const auto *sample = wide_store.get_raw_state(100);
    check(sample != nullptr && sample->value.raw == uint64_t(0x8000000000000000ull) &&
              sample->value.signed_value() == INT64_MIN,
          "INT64_MIN keeps exact bits and signed value");
    check(sample != nullptr && std::memcmp(sample->encoded.data(), int64_min, 8) == 0,
          "INT64_MIN keeps all encoded bytes");

    const uint8_t int64_max[8] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f};
    check(wide_store.commit(100, make_fixed_value(Representation::INT64, uint64_t(0x7fffffffffffffffull), true,
                                                   int64_max, 8),
                            11, make_origin(0x190141)) == RawStateCommit::STORED,
          "INT64_MAX stores with all 64 bits");
    check(wide_store.get_raw_state(100)->value.signed_value() == INT64_MAX,
          "INT64_MAX keeps exact signed value");

    const uint8_t high_bits[8] = {0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01};
    check(wide_store.commit(100, make_fixed_value(Representation::INT64, uint64_t(0x0123456789abcdefull), true,
                                                   high_bits, 8),
                            12, make_origin(0x190141)) == RawStateCommit::STORED,
          "INT64 high-bit pattern stores");
    check(wide_store.get_raw_state(100)->value.raw == uint64_t(0x0123456789abcdefull),
          "INT64 high bits survive without float conversion");

    const uint8_t nine[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    const auto before = *wide_store.get_raw_state(100);
    check(wide_store.commit(100, make_fixed_value(Representation::INT64, 1, true, nine, 9), 13,
                            make_origin(0x190141)) == RawStateCommit::WIDTH_MISMATCH,
          "INT64 rejects an encoded length of nine");
    check(equal_samples(before, *wide_store.get_raw_state(100)), "INT64 nine-byte rejection is atomic");

    using NarrowStore = RawStateStore<uint16_t, 5, 8>;
    const std::array<NarrowStore::Selection, 5> narrow{{
        {uint16_t(10), Representation::BOOL, 0},
        {uint16_t(11), Representation::UINT8, 0},
        {uint16_t(12), Representation::UINT16, 0},
        {uint16_t(13), Representation::INT8, 0},
        {uint16_t(14), Representation::INT16, 0},
    }};
    NarrowStore narrow_store;
    check(narrow_store.configure(narrow), "narrow representation selections configure");

    const uint8_t bool_one[1] = {1};
    check(narrow_store.commit(10, make_fixed_value(Representation::BOOL, 1, false, bool_one, 1), 20,
                              make_origin(0x028141)) == RawStateCommit::STORED,
          "BOOL true stores");
    const uint8_t bool_two[1] = {2};
    check(narrow_store.commit(10, make_fixed_value(Representation::BOOL, 1, false, bool_two, 1), 21,
                              make_origin(0x028141)) == RawStateCommit::STORED,
          "canonical BOOL true with original wire octet two stores");
    const auto *bool_sample = narrow_store.get_raw_state(10);
    check(bool_sample != nullptr && bool_sample->value.raw == 1 && !bool_sample->value.is_signed &&
              bool_sample->encoded_length == 1 && bool_sample->encoded[0] == 0x02,
          "BOOL stores canonical one while retaining original wire byte");
    const uint8_t bool_ff[1] = {0xff};
    check(narrow_store.commit(10, make_fixed_value(Representation::BOOL, 1, false, bool_ff, 1), 22,
                              make_origin(0x028141)) == RawStateCommit::STORED,
          "canonical BOOL true with original wire octet ff stores");
    check(narrow_store.get_raw_state(10)->encoded[0] == 0xff &&
              narrow_store.get_raw_state(10)->value.raw == 1,
          "BOOL ff retains original byte and canonical value");
    const auto bool_before = *narrow_store.get_raw_state(10);
    check(narrow_store.commit(10, make_fixed_value(Representation::BOOL, 2, false, bool_two, 1), 23,
                              make_origin(0x028141)) == RawStateCommit::INVALID_VALUE,
          "direct noncanonical BOOL value two is rejected");
    check(equal_samples(bool_before, *narrow_store.get_raw_state(10)),
          "noncanonical BOOL rejection preserves last-good sample");

    const uint8_t uint8_ab[1] = {0xab};
    check(narrow_store.commit(11, make_fixed_value(Representation::UINT8, uint64_t(0xab), false, uint8_ab, 1), 22,
                              make_origin(0x02C141)) == RawStateCommit::STORED,
          "UINT8 stores 0xab");
    const uint8_t uint16[2] = {0x34, 0x12};
    check(narrow_store.commit(12, make_fixed_value(Representation::UINT16, uint64_t(0x1234), false, uint16, 2), 23,
                              make_origin(0x030141)) == RawStateCommit::STORED,
          "UINT16 stores 0x1234");

    const uint8_t int8_minus_one[1] = {0xff};
    check(narrow_store.commit(13, make_fixed_value(Representation::INT8, uint64_t(0xffffffffffffffffull), true,
                                                   int8_minus_one, 1),
                              24, make_origin(0x034141)) == RawStateCommit::STORED,
          "INT8 minus one stores sign-extended");
    const uint8_t int16_min[2] = {0x00, 0x80};
    check(narrow_store.commit(14, make_fixed_value(Representation::INT16, uint64_t(0xffffffffffff8000ull), true,
                                                   int16_min, 2),
                              25, make_origin(0x038141)) == RawStateCommit::STORED,
          "INT16 minimum stores sign-extended");

    const auto *int8_sample = narrow_store.get_raw_state(13);
    const auto *int16_sample = narrow_store.get_raw_state(14);
    check(int8_sample != nullptr && int8_sample->value.signed_value() == -1,
          "INT8 keeps signed value minus one");
    check(int16_sample != nullptr && int16_sample->value.signed_value() == -32768,
          "INT16 keeps signed value minus 32768");

    const uint8_t not_sign_extended[1] = {0x80};
    check(narrow_store.commit(13, make_fixed_value(Representation::INT8, uint64_t(0x80), true, not_sign_extended, 1),
                              26, make_origin(0x034141)) == RawStateCommit::INVALID_VALUE,
          "non-sign-extended signed input is rejected rather than repaired");
    const uint8_t uint8_overflow[1] = {0x00};
    check(narrow_store.commit(11, make_fixed_value(Representation::UINT8, uint64_t(0x100), false, uint8_overflow, 1),
                              27, make_origin(0x02C141)) == RawStateCommit::INVALID_VALUE,
          "stray high bits for a narrower unsigned representation are rejected");

    using VersionStore = RawStateStore<uint16_t, 1, 4>;
    const std::array<VersionStore::Selection, 1> version_selection{{{uint16_t(15), Representation::VERSION, 0}}};
    VersionStore version_store;
    check(version_store.configure(version_selection), "raw VERSION representation selection configures");
    const uint8_t version_bytes[4] = {0x78, 0x56, 0x34, 0x12};
    check(version_store.commit(15, make_fixed_value(Representation::VERSION, uint32_t(0x12345678u), false,
                                                   version_bytes, 4),
                               28, make_origin(0x03C141)) == RawStateCommit::STORED,
          "raw VERSION stores its exact four-byte unsigned value");
    const auto *version_sample = version_store.get_raw_state(15);
    check(version_sample != nullptr && version_sample->representation == Representation::VERSION &&
              version_sample->value.raw == uint32_t(0x12345678u) && !version_sample->value.is_signed &&
              version_sample->encoded_length == 4 &&
              std::memcmp(version_sample->encoded.data(), version_bytes, 4) == 0,
          "raw VERSION keeps exact value and original encoded bytes without semantic display");
}

void test_larger_text_and_partition_retention() {
    using Store = RawStateStore<uint16_t, 3, 16>;
    const std::array<Store::Selection, 3> selections{{
        {uint16_t(1), Representation::TEXT, 16},
        {uint16_t(2), Representation::UINT64, 0},
        {uint16_t(3), Representation::TEXT, 8},
    }};
    Store store;
    check(store.configure(selections), "larger-capacity selection set configures");
    const RawStateOrigin origin = make_origin(0x200001, true, false);

    const uint8_t wide[8] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80};
    check(store.commit(2, make_fixed_value(Representation::UINT64, uint64_t(0x8000000000000001ull), false, wide, 8),
                       10, origin) == RawStateCommit::STORED,
          "eight-byte numeric representation stores in the larger-capacity store");
    const auto *wide_sample = store.get_raw_state(2);
    check(wide_sample != nullptr && wide_sample->value.raw == uint64_t(0x8000000000000001ull) &&
              !wide_sample->value.is_signed && wide_sample->encoded_length == 8 &&
              std::memcmp(wide_sample->encoded.data(), wide, 8) == 0,
          "larger-capacity store keeps exact UINT64 bits and bytes without float authority");

    uint8_t nine_bytes[9] = {'1', '2', '3', '4', '5', '6', '7', '8', 0};
    check(store.commit(1, make_text_value(nine_bytes, 9, 8), 20, origin) == RawStateCommit::STORED,
          "nine-byte TEXT result stores exactly");
    const auto *text_sample = store.get_raw_state(1);
    check(text_sample != nullptr && text_sample->identity == 1 && text_sample->representation == Representation::TEXT &&
              text_sample->text_length == 8 && text_sample->encoded_length == 9 &&
              std::memcmp(text_sample->encoded.data(), nine_bytes, 9) == 0,
          "TEXT retains exact nine bytes including terminating NUL and exact text length");
    check(text_sample != nullptr && text_sample->origin.can_id == 0x200001u && text_sample->received_ms == 20 &&
              text_sample->commit_id != 0,
          "TEXT retains receipt time, origin and accepted commit identity");
    std::memset(nine_bytes, 0, sizeof(nine_bytes));
    text_sample = store.get_raw_state(1);
    check(text_sample != nullptr && text_sample->encoded[0] == '1' && text_sample->encoded[7] == '8' &&
              text_sample->encoded[8] == 0,
          "stored TEXT bytes own their copy after the caller buffer is mutated");
    const auto snapshot_nine = *store.get_raw_state(1);

    const uint8_t nine_again[9] = {'1', '2', '3', '4', '5', '6', '7', '8', 0};
    check(store.commit(1, make_text_value(nine_again, 9, 8), 25, origin) == RawStateCommit::STORED,
          "repeated TEXT result is a fresh accepted commit");
    const auto *refreshed_text = store.get_raw_state(1);
    check(refreshed_text != nullptr && refreshed_text->commit_id == snapshot_nine.commit_id + 1 &&
              refreshed_text->received_ms == 25,
          "repeated TEXT result refreshes receipt metadata and accepted identity");
    const auto repeated_snapshot_nine = *refreshed_text;
    check(snapshot_nine.commit_id + 1 == repeated_snapshot_nine.commit_id && snapshot_nine.received_ms == 20 &&
              repeated_snapshot_nine.received_ms == 25 && snapshot_nine.encoded[7] == '8' &&
              repeated_snapshot_nine.encoded[7] == '8',
          "copied nine-byte TEXT snapshot keeps original identity and time after repeat");

    uint8_t sixteen_bytes[16] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 0};
    check(store.commit(1, make_text_value(sixteen_bytes, 16, 15), 30, origin) == RawStateCommit::STORED,
          "bounded TEXT up to the declared sixteen-byte NUL-inclusive capacity stores without truncation");
    const auto *long_text = store.get_raw_state(1);
    check(long_text != nullptr && long_text->text_length == 15 && long_text->encoded_length == 16 &&
              std::memcmp(long_text->encoded.data(), sixteen_bytes, 16) == 0,
          "full-capacity TEXT retains exact bytes and length");
    check(snapshot_nine.value.raw == 0 && snapshot_nine.text_length == 8 && snapshot_nine.encoded[7] == '8',
          "earlier TEXT snapshot keeps its own value and bytes after longer replacement");

    uint8_t too_long[17] = {};
    for (std::size_t i = 0; i < 16; ++i)
        too_long[i] = 'x';
    too_long[16] = 0;
    const auto before_too_long = *store.get_raw_state(1);
    check(store.commit(1, make_text_value(too_long, 17, 16), 31, origin) == RawStateCommit::WIDTH_MISMATCH,
          "TEXT beyond declared store capacity is rejected without truncation");
    check(equal_samples(before_too_long, *store.get_raw_state(1)),
          "over-capacity TEXT rejection preserves the last-good sample");

    const uint8_t capacity_eight[8] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 0};
    check(store.commit(3, make_text_value(capacity_eight, 8, 7), 32, origin) == RawStateCommit::STORED,
          "eight-byte bounded TEXT selection accepts exact eight-byte value");
    const auto before_overflow = *store.get_raw_state(3);
    const uint8_t nine_for_eight[9] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 0};
    check(store.commit(3, make_text_value(nine_for_eight, 9, 8), 33, origin) == RawStateCommit::WIDTH_MISMATCH,
          "nine-byte TEXT is rejected by an eight-byte declared selection bound");
    check(equal_samples(before_overflow, *store.get_raw_state(3)),
          "selection-bound TEXT rejection preserves its last-good sample");

    const auto before_bad_text = *store.get_raw_state(1);
    check(store.commit(1, make_text_value(too_long, 0, 0), 34, origin) == RawStateCommit::WIDTH_MISMATCH,
          "zero-length TEXT is rejected");
    check(store.commit(1, make_text_value(too_long, 9, 8), 34, origin) == RawStateCommit::INVALID_VALUE,
          "TEXT with unterminated boundary is rejected");
    check(store.commit(1, make_text_value(sixteen_bytes, 9, 7), 34, origin) == RawStateCommit::INVALID_VALUE,
          "TEXT whose text length does not match encoded length is rejected");
    check(store.commit(1, make_text_value(sixteen_bytes, 9, 9), 34, origin) == RawStateCommit::INVALID_VALUE,
          "TEXT text length equal to encoded length is rejected");
    check(store.commit(1, make_text_value(nullptr, 9, 8), 34, origin) == RawStateCommit::INVALID_INPUT,
          "TEXT with null encoded pointer is rejected");
    check(store.commit(1, make_fixed_value(Representation::UINT32, 1, false, wide, 4), 34, origin) ==
              RawStateCommit::TYPE_MISMATCH,
          "numeric representation committed to a TEXT selection is rejected");
    check(equal_samples(before_bad_text, *store.get_raw_state(1)),
          "all malformed TEXT rejections preserve the last-good sample");

    // A shared identity with distinct result partitions cannot alias or overwrite
    // another partition; the explicit partition tag is part of the identity.
    using PartitionStore = RawStateStore<PartitionKey, 3, 8>;
    const std::array<PartitionStore::Selection, 3> partitions{{
        {{uint16_t(42), uint8_t(1)}, Representation::UINT32, 0},
        {{uint16_t(42), uint8_t(2)}, Representation::UINT16, 0},
        {{uint16_t(43), uint8_t(1)}, Representation::UINT32, 0},
    }};
    PartitionStore partition_store;
    check(partition_store.configure(partitions), "same source in distinct result partitions configures");
    const PartitionKey actual_key{42, 1};
    const PartitionKey descriptor_key{42, 2};
    const uint8_t actual_bytes[4] = {100, 0, 0, 0};
    const uint8_t descriptor_bytes[2] = {7, 0};
    check(partition_store.commit(actual_key, make_fixed_value(Representation::UINT32, 100, false, actual_bytes, 4),
                                 100, make_origin(0x280141)) == RawStateCommit::STORED,
          "ACTUAL partition result stores");
    check(partition_store.get_raw_state(descriptor_key) == nullptr &&
              partition_store.get_raw_state(PartitionKey{43, 1}) == nullptr,
          "storing ACTUAL does not create descriptor or another source");
    check(partition_store.commit(descriptor_key, make_fixed_value(Representation::UINT16, 7, false,
                                                                   descriptor_bytes, 2),
                                 101, make_origin(0x280142)) == RawStateCommit::STORED,
          "descriptor partition result stores independently");
    const auto actual_snapshot = *partition_store.get_raw_state(actual_key);
    const auto descriptor_snapshot = *partition_store.get_raw_state(descriptor_key);
    check(actual_snapshot.value.raw == 100 && actual_snapshot.commit_id == 1 &&
              descriptor_snapshot.value.raw == 7 && descriptor_snapshot.commit_id == 2,
          "ACTUAL and descriptor partitions keep separate values and identities");
    check(!(actual_snapshot.identity == descriptor_snapshot.identity) &&
              partition_store.get_raw_state(actual_key) != nullptr &&
              partition_store.get_raw_state(descriptor_key) != nullptr,
          "result partition tag is part of the retained identity and lookup");
    check(partition_store.commit(actual_key, make_fixed_value(Representation::UINT16, 7, false, descriptor_bytes, 2),
                                 102, make_origin(0x280141)) == RawStateCommit::TYPE_MISMATCH,
          "wrong representation for ACTUAL partition is rejected");
    check(partition_store.commit(descriptor_key, make_fixed_value(Representation::UINT32, 100, false, actual_bytes, 4),
                                 102, make_origin(0x280142)) == RawStateCommit::TYPE_MISMATCH,
          "wrong representation for descriptor partition is rejected");
    check(partition_store.commit(PartitionKey{42, 3}, make_fixed_value(Representation::UINT32, 1, false,
                                                                       actual_bytes, 4),
                                 102, make_origin(0x280143)) == RawStateCommit::UNSELECTED,
          "unselected result partition is rejected");
    check(equal_samples(actual_snapshot, *partition_store.get_raw_state(actual_key)) &&
              equal_samples(descriptor_snapshot, *partition_store.get_raw_state(descriptor_key)),
          "rejected cross-partition updates preserve both last-good partitions");
    const uint8_t actual_update[4] = {200, 0, 0, 0};
    check(partition_store.commit(actual_key, make_fixed_value(Representation::UINT32, 200, false, actual_update, 4),
                                 103, make_origin(0x280141)) == RawStateCommit::STORED,
          "updated ACTUAL partition result stores");
    check(equal_samples(descriptor_snapshot, *partition_store.get_raw_state(descriptor_key)) &&
              actual_snapshot.commit_id == 1 && actual_snapshot.value.raw == 100,
          "ACTUAL refresh preserves descriptor partition and prior copied snapshot");
    const auto duplicate_partitions = std::array<PartitionStore::Selection, 3>{{
        {{uint16_t(42), uint8_t(1)}, Representation::UINT32, 0},
        {{uint16_t(42), uint8_t(1)}, Representation::UINT16, 0},
        {{uint16_t(43), uint8_t(1)}, Representation::UINT32, 0},
    }};
    check(!partition_store.configure(duplicate_partitions),
          "duplicate same source and partition selection rejects the whole configuration");
    const auto *actual_after_update = partition_store.get_raw_state(actual_key);
    check(actual_after_update != nullptr && actual_after_update->value.raw == 200 &&
              actual_after_update->commit_id == 3 &&
              equal_samples(descriptor_snapshot, *partition_store.get_raw_state(descriptor_key)) &&
              actual_snapshot.commit_id == 1 && actual_snapshot.value.raw == 100,
          "rejected duplicate partition configuration preserves retained state");

    // Custom policy seam: wildcard/exact scope resolution, structural validity,
    // lookup equality and overlap rejection are supplied by the consumer layer.
    using ScopedStore = RawStateStore<ScopedKey, 2, 4, ScopedPolicy>;
    const std::array<ScopedStore::Selection, 2> scoped_selections{{
        {{uint8_t(5), uint8_t(0), true}, Representation::UINT32, 0},
        {{uint8_t(6), uint8_t(1), false}, Representation::UINT32, 0},
    }};
    ScopedStore scoped;
    check(scoped.configure(scoped_selections), "custom policy validates and configures distinct scopes");
    const ScopedKey wildcard_key{5, 0, true};
    const ScopedKey actual_scoped{5, 2, false};
    const uint8_t scoped_bytes[4] = {0x78, 0x56, 0x34, 0x12};
    check(scoped.commit(actual_scoped, make_fixed_value(Representation::UINT32, uint32_t(0x12345678u), false,
                                                         scoped_bytes, 4),
                        30, origin) == RawStateCommit::STORED,
          "actual source commits through a matching wildcard selection");
    const auto *scoped_sample = scoped.get_raw_state(wildcard_key);
    check(scoped_sample != nullptr && scoped_sample->identity == actual_scoped &&
              scoped_sample->value.raw == uint32_t(0x12345678u) && scoped_sample->encoded[0] == 0x78,
          "wildcard selection retains the exact actual source identity and value");
    const auto scoped_snapshot = *scoped.get_raw_state(wildcard_key);
    check(scoped.get_raw_state(actual_scoped) == nullptr,
          "lookup uses selection-key equality supplied by the policy");
    check(scoped.get_raw_state(wildcard_key) != nullptr &&
              scoped.status(wildcard_key, 35, 5) == RawStateStatus::PRESENT,
          "lookup and age/status work through the selected key");
    check(scoped.commit(ScopedKey{5, 0, true}, make_fixed_value(Representation::UINT32, 1, false, scoped_bytes, 4),
                        31, origin) == RawStateCommit::UNSELECTED,
          "wildcard-valued candidate is not an accepted actual source");
    check(scoped.commit(ScopedKey{0, 1, false}, make_fixed_value(Representation::UINT32, 1, false, scoped_bytes, 4),
                        31, origin) == RawStateCommit::UNSELECTED,
          "structurally invalid candidate is rejected by the policy");
    const std::array<ScopedStore::Selection, 2> overlapping_scopes{{
        {{uint8_t(5), uint8_t(0), true}, Representation::UINT32, 0},
        {{uint8_t(5), uint8_t(1), false}, Representation::UINT32, 0},
    }};
    check(!scoped.configure(overlapping_scopes), "policy overlap rejects conflicting wildcard/exact selection");
    const std::array<ScopedStore::Selection, 2> invalid_scopes{{
        {{uint8_t(0), uint8_t(1), false}, Representation::UINT32, 0},
        {{uint8_t(6), uint8_t(1), false}, Representation::UINT32, 0},
    }};
    check(!scoped.configure(invalid_scopes), "policy validity rejects invalid selection identity");
    check(scoped.get_raw_state(wildcard_key) != nullptr &&
              equal_samples(scoped_snapshot, *scoped.get_raw_state(wildcard_key)) &&
              scoped.get_raw_state(wildcard_key)->identity == actual_scoped,
          "rejected custom-policy configurations preserve retained state");
}

void test_pdo_selector_policy_and_reconfigure() {
    using Store = RawStateStore<StateIdentity, 3, 8, PdoStatePolicy>;
    const auto state = [](uint16_t endpoint, bool any_node, uint8_t node, uint8_t group) {
        return StateIdentity{endpoint, any_node, node, group};
    };
    const auto source = [&](uint16_t endpoint, uint8_t node, uint8_t group) {
        return state(endpoint, false, node, group);
    };
    const std::array<Store::Selection, 3> selections{{
        {state(81, true, 0, 0), Representation::UINT32, 0},
        {state(82, false, 7, 0), Representation::UINT16, 0},
        {state(82, false, 8, 0), Representation::UINT16, 0},
    }};
    Store store;
    check(store.configure(selections), "PdoStatePolicy configures wildcard and distinct exact source selectors");
    const uint8_t uint32_value[4] = {4, 3, 2, 1};
    check(store.commit(source(81, 3, 5), make_fixed_value(Representation::UINT32, 0x01020304, false, uint32_value, 4),
                       10, make_origin(1)) == RawStateCommit::STORED,
          "PDO wildcard selector accepts a concrete received source node");
    const PdoStateSample *wildcard_read = store.get_raw_state(state(81, true, 0, 0));
    check(wildcard_read != nullptr && wildcard_read->identity.endpoint == 81 &&
              wildcard_read->identity.node == 3 && !wildcard_read->identity.any_node &&
              wildcard_read->identity.group == 5 &&
              wildcard_read->representation == Representation::UINT32 &&
              wildcard_read->value.raw == 0x01020304 && wildcard_read->encoded_length == 4 &&
              std::memcmp(wildcard_read->encoded.data(), uint32_value, 4) == 0,
          "PDO wildcard selector read returns the actual source provenance and exact sample");
    check(store.get_raw_state(state(81, false, 3, 0)) == nullptr,
          "configured wildcard selector key is not replaced by an ad-hoc concrete query key");
    check(store.get_raw_state(state(81, true, 0, 0x99)) == store.get_raw_state(state(81, true, 0, 0)),
          "PDO group is provenance only and never part of state key equality");

    const uint8_t uint16_value[2] = {0x34, 0x12};
    check(store.commit(source(82, 7, 0), make_fixed_value(Representation::UINT16, 0x1234, false, uint16_value, 2),
                       11, make_origin(2)) == RawStateCommit::STORED,
          "PDO exact-node selector commits the matching source node");
    check(store.get_raw_state(state(82, false, 7, 0)) != nullptr &&
              store.get_raw_state(state(82, false, 8, 0)) == nullptr &&
              store.get_raw_state(state(82, true, 0, 0)) == nullptr,
          "PDO exact-node selector read is isolated by configured node and wildcard key");
    check(store.commit(source(82, 9, 0), make_fixed_value(Representation::UINT16, 0x1234, false, uint16_value, 2),
                       12, make_origin(3)) == RawStateCommit::UNSELECTED,
          "non-selected source node is rejected for a PDO exact-node selector");
    check(store.commit(source(82, 7, 0), make_fixed_value(Representation::UINT16, 0x1234, false, uint16_value, 2),
                       13, make_origin(4)) == RawStateCommit::STORED,
          "matching exact-node PDO source still commits independently");
    check(store.get_raw_state(state(82, false, 8, 0)) == nullptr,
          "committing one exact PDO node does not populate another");

    const auto before_clear = *store.get_raw_state(state(82, false, 7, 0));
    const std::array<Store::Selection, 3> narrowed{{
        {state(81, true, 0, 0), Representation::UINT32, 0},
        {state(82, false, 7, 0), Representation::UNKNOWN, 0},
        {state(82, false, 8, 0), Representation::UNKNOWN, 0},
    }};
    check(store.configure(narrowed), "PDO reconfigure accepts a smaller selected set");
    check(store.get_raw_state(state(81, true, 0, 0)) == nullptr &&
              store.get_raw_state(state(82, false, 7, 0)) == nullptr,
          "successful PDO reconfigure clears samples");
    check(store.commit(source(81, 3, 5), make_fixed_value(Representation::UINT32, 0x01020304, false, uint32_value, 4),
                       20, make_origin(5)) == RawStateCommit::STORED,
          "reconfigured PDO selector accepts commits");
    const auto *after_clear = store.get_raw_state(state(81, true, 0, 0));
    check(after_clear != nullptr && after_clear->commit_id > before_clear.commit_id,
          "PDO reconfiguration never reuses an accepted commit identity");
    const auto preserved_snapshot = *after_clear;
    const auto same_pdo_sample = [](const PdoStateSample &left, const PdoStateSample &right) {
        if (!state_key_equal(left.identity, right.identity) ||
            left.identity.group != right.identity.group ||
            left.representation != right.representation || left.value.raw != right.value.raw ||
            left.value.is_signed != right.value.is_signed || left.encoded_length != right.encoded_length ||
            left.text_length != right.text_length || left.received_ms != right.received_ms ||
            left.commit_id != right.commit_id || left.origin.can_id != right.origin.can_id ||
            left.origin.extended != right.origin.extended ||
            left.origin.remote_transmission_request != right.origin.remote_transmission_request)
            return false;
        for (std::size_t i = 0; i < left.encoded_length; ++i)
            if (left.encoded[i] != right.encoded[i])
                return false;
        return true;
    };

    const std::array<Store::Selection, 3> duplicate{{
        {state(81, true, 0, 0), Representation::UINT32, 0},
        {state(81, true, 0, 0), Representation::UINT32, 0},
        {state(82, false, 7, 0), Representation::UINT16, 0},
    }};
    check(!store.configure(duplicate), "failed PDO reconfigure replaying a duplicate selector is rejected");
    check(same_pdo_sample(preserved_snapshot, *store.get_raw_state(state(81, true, 0, 0))),
          "failed PDO reconfigure preserves samples and identities");
    const std::array<Store::Selection, 3> overlap{{
        {state(82, true, 0, 0), Representation::UINT16, 0},
        {state(82, false, 2, 0), Representation::UINT16, 0},
        {state(1, true, 0, 0), Representation::UNKNOWN, 0},
    }};
    check(!store.configure(overlap), "PDO wildcard plus exact selector overlap is rejected");
    const std::array<Store::Selection, 3> invalid_identity{{
        {state(0x4000, true, 0, 0), Representation::UINT8, 0},
        {state(22, true, 1, 0), Representation::UINT8, 0},
        {state(1, true, 0, 0), Representation::UNKNOWN, 0},
    }};
    check(!store.configure(invalid_identity),
          "out-of-range or wildcard-with-nonzero-node PDO identity rejects the configuration");
    check(same_pdo_sample(preserved_snapshot, *store.get_raw_state(state(81, true, 0, 0))),
          "invalid PDO selector configurations preserve the previous retained sample");
    const uint8_t bad_value[2] = {0x34, 0x12};
    check(store.commit(state(81, false, 3, 5), make_fixed_value(Representation::UINT16, 0x1234, false, bad_value, 2),
                       21, make_origin(6)) == RawStateCommit::TYPE_MISMATCH,
          "PDO policy selection still enforces declared representation after reconfigure");
    check(store.commit(state(0x4000, false, 3, 5), make_fixed_value(Representation::UINT32, 0x01020304, false,
                                                                   uint32_value, 4), 22, make_origin(7)) ==
              RawStateCommit::UNSELECTED,
          "PDO policy rejects structurally invalid commit identities");
}

void test_no_per_frame_allocation() {
    using Store = RawStateStore<uint16_t, 2, 16>;
    const std::array<Store::Selection, 2> selections{{
        {uint16_t(81), Representation::UINT32, 0},
        {uint16_t(82), Representation::TEXT, 16},
    }};
    Store store;
    check(store.configure(selections), "allocation test store configures");
    const uint8_t bytes[4] = {0x04, 0x03, 0x02, 0x01};
    const uint8_t text_bytes[9] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 0};
    const RawStateOrigin origin = make_origin(0x144141);
    const std::size_t allocations_before = g_allocations;
    bool always_present = true;
    for (uint32_t i = 0; i < 1000; i++) {
        store.commit(81, make_fixed_value(Representation::UINT32, uint64_t(0x01020304u), false, bytes, 4), i, origin);
        const auto *sample = store.get_raw_state(81);
        uint32_t age = 0;
        store.get_age_ms(81, i + 5, age);
        store.status(81, i + 5, 5);
        always_present = always_present && sample != nullptr;
    }
    for (uint32_t i = 0; i < 1000; i++) {
        store.commit(82, make_text_value(text_bytes, 9, 8), i, origin);
        const auto *sample = store.get_raw_state(82);
        uint32_t age = 0;
        store.get_age_ms(82, i + 5, age);
        store.status(82, i + 5, 5);
        always_present = always_present && sample != nullptr;
    }
    check(always_present, "repeated numeric and TEXT commits keep a readable sample");
    check(g_allocations == allocations_before, "commit/read/age never allocate heap memory");
}

}  // namespace

int main() {
    test_configuration_contract();
    test_duration_boundaries_and_atomicity();
    test_commit_identity_lifecycle();
    test_configure_atomicity_and_identity_lifecycle();
    test_wide_and_narrow_exact_values();
    test_larger_text_and_partition_retention();
    test_pdo_selector_policy_and_reconfigure();
    test_no_per_frame_allocation();
    if (g_failures != 0) {
        std::printf("FAIL: %d raw-state store assertions failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("PASS: pure raw-state shared persistent-source checks\n");
    return EXIT_SUCCESS;
}
