// Opted-in pure checks for the privileged raw-state test fixture seam.
//
// This translation unit is compiled together with tests/raw_state_seam_peer.cpp
// by tests/test_raw_state_seam.py using the whole-target opt-in guard
// -DZEHNDER_RAW_STATE_TEST_ACCESS=1. The same flag list is applied to every
// translation unit of the executable; default/production builds never define
// the guard. The production code compiled here is raw_state_store.h and the
// accepted P2 representation.h it consumes.

#include "raw_state_store.h"
#include "raw_state_test_fixture.h"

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

// Defined in tests/raw_state_seam_peer.cpp, compiled with the same whole-target
// opt-in guard into the same test executable.
bool raw_state_seam_peer_seed(zehnder_comfoair_q::RawStateStore<uint16_t, 2, 8> &store, uint64_t high_water,
                              uint64_t &observed);
uint64_t raw_state_seam_peer_high_water(const zehnder_comfoair_q::RawStateStore<uint16_t, 2, 8> &store);

namespace {

using namespace zehnder_comfoair_q;
using Store = RawStateStore<uint16_t, 2, 8>;
using Fixture = RawStateStorePrivilegedTestFixture;
using Sample = Store::Sample;

const std::array<Store::Selection, 2> kSelections{{
    {uint16_t(81), Representation::UINT32, 0},
    {uint16_t(82), Representation::UINT32, 0},
}};

RawStateOrigin make_origin(uint32_t can_id, bool extended = true, bool rtr = false) {
    RawStateOrigin origin;
    origin.can_id = can_id;
    origin.extended = extended;
    origin.remote_transmission_request = rtr;
    return origin;
}

RepresentationValue make_fixed(Representation representation, uint64_t raw, const uint8_t *encoded,
                               std::size_t encoded_length) {
    RepresentationValue value;
    value.representation = representation;
    value.numeric.raw = raw;
    value.numeric.is_signed = false;
    value.encoded = encoded;
    value.encoded_length = encoded_length;
    value.text_length = 0;
    return value;
}

RepresentationValue make_uint32(uint64_t raw, const uint8_t *encoded, std::size_t encoded_length = 4) {
    return make_fixed(Representation::UINT32, raw, encoded, encoded_length);
}

// Test-side caller-precondition guard for nominally valid UINT32 fixtures: the
// accepted P2 decoder must decode the literal encoded bytes to the supplied
// canonical numeric value. Deliberately malformed width cases stay on
// make_uint32() and are not validated here.
bool canonical_uint32_consistent(uint64_t raw, const uint8_t *encoded) {
    RepresentationValue decoded;
    if (decode_representation(Representation::UINT32, encoded, 4, 0, decoded) != DecodeStatus::OK)
        return false;
    return decoded.representation == Representation::UINT32 && decoded.numeric.raw == raw &&
           !decoded.numeric.is_signed && decoded.encoded_length == 4 && decoded.text_length == 0;
}

RepresentationValue make_valid_uint32(uint64_t raw, const uint8_t *encoded) {
    check(canonical_uint32_consistent(raw, encoded),
          "nominally valid UINT32 fixture matches canonical P2 decode of its encoded bytes");
    return make_uint32(raw, encoded);
}

bool sample_has_exact_value(const Sample &sample, Representation representation, uint64_t raw,
                            const uint8_t *encoded, std::size_t encoded_length) {
    if (sample.representation != representation || sample.value.raw != raw || sample.value.is_signed ||
        sample.encoded_length != encoded_length || sample.text_length != 0)
        return false;
    if (encoded == nullptr || encoded_length == 0)
        return false;
    return std::memcmp(sample.encoded.data(), encoded, encoded_length) == 0;
}

bool equal_samples(const Sample &left, const Sample &right) {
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

void test_fixture_precondition_guard() {
    const uint8_t two_bytes[4] = {2, 0, 0, 0};
    const uint8_t assigned_bytes[4] = {0x78, 0x56, 0, 0};
    const uint8_t seven_bytes[4] = {7, 0, 0, 0};
    check(canonical_uint32_consistent(2, two_bytes),
          "canonical P2 decode accepts raw2 with wire bytes encoding2");
    check(!canonical_uint32_consistent(3, two_bytes),
          "fixture consistency guard rejects raw3 with wire bytes encoding2");
    check(canonical_uint32_consistent(0x5678, assigned_bytes),
          "canonical P2 decode accepts raw0x5678 with wire bytes encoding0x5678");
    check(!canonical_uint32_consistent(6, assigned_bytes),
          "fixture consistency guard rejects raw6 with wire bytes encoding0x5678");
    check(!canonical_uint32_consistent(7, assigned_bytes),
          "fixture consistency guard rejects raw7 with wire bytes encoding0x5678");
    check(canonical_uint32_consistent(7, seven_bytes),
          "canonical P2 decode accepts raw7 with wire bytes encoding7");
    check(!canonical_uint32_consistent(1, seven_bytes),
          "fixture consistency guard rejects raw1 with wire bytes encoding7");
}

void test_default_construction_and_first_identity() {
    Store store;
    check(Fixture::high_water(store) == 0, "default-constructed store high-water is zero");
    check(store.configure(kSelections), "default lifecycle selections configure");
    check(Fixture::high_water(store) == 0, "configure keeps default high-water at zero");
    const uint8_t seven[4] = {7, 0, 0, 0};
    check(store.commit(81, make_valid_uint32(7, seven), 7, make_origin(0x144041)) == RawStateCommit::STORED,
          "default store accepts first sample");
    const auto *sample = store.get_raw_state(81);
    check(sample != nullptr && sample->commit_id == 1, "normal first accepted identity remains one");
    check(sample != nullptr && sample_has_exact_value(*sample, Representation::UINT32, 7, seven, 4),
          "default first sample retains numeric value7 and original bytes");
    check(Fixture::high_water(store) == 1, "observed high-water advances to first accepted identity");
}

void test_seed_terminal_boundaries() {
    const uint64_t max = UINT64_MAX;
    {
        Store store;
        check(store.configure(kSelections), "MAX-2 fixture configures");
        check(Fixture::seed_high_water(store, max - 2), "fresh fixture seeds high-water to MAX-2");
        check(Fixture::high_water(store) == max - 2, "MAX-2 seed is observed on the real store");
        check(store.get_raw_state(81) == nullptr && store.get_raw_state(82) == nullptr,
              "seeding an absent store does not create presence");
        check(store.is_selected(81) && store.is_selected(82) && !store.is_selected(83),
              "seeding does not alter selection");
        const uint8_t first_bytes[4] = {1, 0, 0, 0};
        const uint8_t second_bytes[4] = {2, 0, 0, 0};
        check(store.commit(81, make_valid_uint32(1, first_bytes), 10, make_origin(0x144041)) ==
                  RawStateCommit::STORED,
              "first commit after MAX-2 seed stores");
        const auto *first = store.get_raw_state(81);
        check(first != nullptr && first->commit_id == max - 1, "exact fit first identity reaches MAX-1");
        check(first != nullptr && sample_has_exact_value(*first, Representation::UINT32, 1, first_bytes, 4),
              "exact fit first sample retains value1 and original bytes");
        check(store.commit(82, make_valid_uint32(2, second_bytes), 11, make_origin(0x148041)) ==
                  RawStateCommit::STORED,
              "second commit after MAX-2 seed stores");
        const auto *second = store.get_raw_state(82);
        check(first != nullptr && second != nullptr && second->commit_id == max &&
                  second->commit_id != first->commit_id,
              "exact fit second identity reaches distinct MAX");
        check(second != nullptr && sample_has_exact_value(*second, Representation::UINT32, 2, second_bytes, 4),
              "exact fit second sample retains value2 and original bytes");
        const Sample last_good_81 = *store.get_raw_state(81);
        const Sample last_good_82 = *store.get_raw_state(82);
        const uint8_t third_bytes[4] = {3, 0, 0, 0};
        const uint8_t fourth_bytes[4] = {4, 0, 0, 0};
        check(store.commit(81, make_valid_uint32(3, third_bytes), 12, make_origin(0x144041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED,
              "commit after reaching MAX is rejected as IDENTITY_EXHAUSTED");
        check(Fixture::high_water(store) == max, "exhaustion leaves observed high-water at MAX");
        check(store.get_raw_state(81) != nullptr && equal_samples(last_good_81, *store.get_raw_state(81)),
              "identity-exhausted rejection preserves last-good sample and identity");
        check(store.get_raw_state(82) != nullptr && equal_samples(last_good_82, *store.get_raw_state(82)),
              "exhaustion on one endpoint leaves the other endpoint unchanged");
        check(store.commit(82, make_valid_uint32(4, fourth_bytes), 13, make_origin(0x148041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED,
              "repeated commit remains rejected without identity reuse");
    }
    {
        Store store;
        check(store.configure(kSelections), "MAX-1 prior-last-good fixture configures");
        const uint8_t prior_bytes[4] = {9, 0, 0, 0};
        check(store.commit(81, make_valid_uint32(9, prior_bytes), 20, make_origin(0x144041)) ==
                  RawStateCommit::STORED,
              "prior last-good sample stores before seeding");
        const Sample prior_snapshot = *store.get_raw_state(81);
        const Sample *prior_pointer = store.get_raw_state(81);
        check(prior_snapshot.commit_id == 1 &&
                  sample_has_exact_value(prior_snapshot, Representation::UINT32, 9, prior_bytes, 4),
              "prior last-good identity is one with value9 and original bytes");
        check(Fixture::seed_high_water(store, max - 1), "configured store seeds to MAX-1 above prior high-water");
        check(Fixture::high_water(store) == max - 1, "MAX-1 seed is observed on the real store");
        check(store.get_raw_state(81) == prior_pointer &&
                  equal_samples(prior_snapshot, *store.get_raw_state(81)),
              "seeding preserves retained sample, exact bytes, metadata and borrowed pointer");
        const uint8_t refreshed_bytes[4] = {10, 0, 0, 0};
        const uint8_t eleven_bytes[4] = {11, 0, 0, 0};
        check(store.commit(81, make_valid_uint32(10, refreshed_bytes), 21, make_origin(0x144041)) ==
                  RawStateCommit::STORED,
              "commit after MAX-1 seed stores");
        const auto *final_sample = store.get_raw_state(81);
        check(final_sample != nullptr && final_sample->commit_id == max && final_sample->value.raw == 10 &&
                  final_sample->received_ms == 21,
              "last accepted identity reaches MAX with fresh exact value/time");
        check(final_sample != nullptr &&
                  sample_has_exact_value(*final_sample, Representation::UINT32, 10, refreshed_bytes, 4),
              "last accepted sample retains value10 and original bytes");
        const Sample final_snapshot = *final_sample;
        check(store.commit(81, make_valid_uint32(11, eleven_bytes), 22, make_origin(0x144041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED,
              "commit after MAX is rejected terminally");
        check(Fixture::high_water(store) == max, "MAX high-water remains observed after terminal rejection");
        check(store.get_raw_state(81) != nullptr && equal_samples(final_snapshot, *store.get_raw_state(81)),
              "terminal rejection preserves the final last-good sample and identity");
        check(prior_snapshot.commit_id == 1 &&
                  sample_has_exact_value(prior_snapshot, Representation::UINT32, 9, prior_bytes, 4) &&
                  prior_snapshot.received_ms == 20,
              "earlier copied snapshot keeps its original identity and payload");
    }
    {
        Store store;
        check(store.configure(kSelections), "MAX fixture configures");
        check(Fixture::seed_high_water(store, max), "fresh fixture seeds high-water to MAX");
        check(Fixture::high_water(store) == max, "MAX seed is observed on the real store");
        const uint8_t value_bytes[4] = {5, 0, 0, 0};
        const uint8_t value6_bytes[4] = {6, 0, 0, 0};
        check(store.commit(81, make_valid_uint32(5, value_bytes), 30, make_origin(0x144041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED,
              "first commit from MAX is immediately refused as IDENTITY_EXHAUSTED");
        check(store.get_raw_state(81) == nullptr && store.get_raw_state(82) == nullptr,
              "refused first commit from MAX creates no sample");
        check(Fixture::high_water(store) == max, "immediate refusal leaves high-water at MAX");
        check(!Fixture::seed_high_water(store, max - 1), "fixture refuses to lower an existing MAX high-water");
        check(Fixture::high_water(store) == max, "refused lowering leaves high-water at MAX");
        check(store.commit(82, make_valid_uint32(6, value6_bytes), 31, make_origin(0x148041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED,
              "later endpoint commit from MAX is also refused");
    }
}

void test_seed_preserves_state_and_rejects_invalid_lowering() {
    Store store;
    check(store.configure(kSelections), "invariance fixture configures");
    const uint8_t seven_bytes[4] = {7, 0, 0, 0};
    const uint8_t nine_bytes[4] = {9, 0, 0, 0};
    check(store.commit(81, make_valid_uint32(7, seven_bytes), 100, make_origin(0x144041)) == RawStateCommit::STORED,
          "invariance first sample stores");
    check(store.commit(82, make_valid_uint32(9, nine_bytes), 200, make_origin(0x148041, true, true)) ==
              RawStateCommit::STORED,
          "invariance second sample stores");
    check(store.get_raw_state(81) != nullptr &&
              sample_has_exact_value(*store.get_raw_state(81), Representation::UINT32, 7, seven_bytes, 4),
          "invariance first sample retains value7 and original bytes");
    check(store.get_raw_state(82) != nullptr &&
              sample_has_exact_value(*store.get_raw_state(82), Representation::UINT32, 9, nine_bytes, 4),
          "invariance second sample retains value9 and original bytes");
    const Sample snapshot_81 = *store.get_raw_state(81);
    const Sample snapshot_82 = *store.get_raw_state(82);
    const Sample *pointer_81 = store.get_raw_state(81);
    uint32_t age_81 = 0;
    check(store.get_age_ms(81, 150, age_81) && age_81 == 50, "age before seeding is 50");
    check(store.status(82, 250, 50) == RawStateStatus::PRESENT, "status before seeding is present");
    check(Fixture::high_water(store) == 2, "prior high-water is two");
    check(Fixture::seed_high_water(store, UINT64_MAX - 2), "seed raises high-water to MAX-2");
    check(Fixture::high_water(store) == UINT64_MAX - 2, "observe seeded MAX-2");
    check(store.get_raw_state(81) == pointer_81, "seeding preserves the borrowed sample pointer");
    check(store.get_raw_state(81) != nullptr && equal_samples(snapshot_81, *store.get_raw_state(81)),
          "seeding preserves first endpoint exact value/bytes/identity/time/origin");
    check(store.get_raw_state(82) != nullptr && equal_samples(snapshot_82, *store.get_raw_state(82)),
          "seeding preserves second endpoint exact value/bytes/identity/time/origin");
    uint32_t age_after = 0;
    check(store.get_age_ms(81, 150, age_after) && age_after == 50, "seeding preserves age");
    check(store.status(82, 250, 50) == RawStateStatus::PRESENT, "seeding preserves status");
    check(store.is_selected(81) && store.is_selected(82) && !store.is_selected(83),
          "seeding preserves selection");
    check(!Fixture::seed_high_water(store, UINT64_MAX - 3), "fixture rejects lowering below current high-water");
    check(Fixture::high_water(store) == UINT64_MAX - 2, "rejected lowering leaves high-water unchanged");
    check(Fixture::seed_high_water(store, UINT64_MAX - 2), "fixture accepts seeding to the same high-water");
    check(Fixture::high_water(store) == UINT64_MAX - 2, "same-value seed keeps high-water");
    check(store.get_raw_state(81) != nullptr && equal_samples(snapshot_81, *store.get_raw_state(81)),
          "same-value seed also preserves retained state");
}

void test_rejection_at_boundary_preserves_last_identity() {
    Store store;
    check(store.configure(kSelections), "boundary rejection fixture configures");
    check(Fixture::seed_high_water(store, UINT64_MAX - 1), "boundary fixture seeds to MAX-1");
    const uint8_t valid_bytes[4] = {7, 0, 0, 0};
    const uint8_t short_bytes[3] = {1, 2, 3};
    // Deliberately malformed three-byte width: kept as a discriminating WIDTH_MISMATCH negative.
    check(store.commit(81, make_uint32(1, short_bytes, 3), 50, make_origin(0x144041)) ==
              RawStateCommit::WIDTH_MISMATCH,
          "invalid width before the last identity is rejected");
    check(Fixture::high_water(store) == UINT64_MAX - 1, "rejected validation consumes no last identity");
    check(store.get_raw_state(81) == nullptr, "rejected validation creates no sample");
    check(store.commit(81, make_valid_uint32(7, valid_bytes), 51, make_origin(0x144041)) == RawStateCommit::STORED,
          "valid commit after rejected validation stores the last identity");
    const Sample last = *store.get_raw_state(81);
    check(last.commit_id == UINT64_MAX && last.value.raw == 7 && last.received_ms == 51 &&
              sample_has_exact_value(last, Representation::UINT32, 7, valid_bytes, 4),
          "valid commit reaches MAX with exact value/bytes/time");
    // Deliberately malformed three-byte width: validation still precedes exhaustion.
    check(store.commit(81, make_uint32(1, short_bytes, 3), 52, make_origin(0x144041)) ==
              RawStateCommit::WIDTH_MISMATCH,
          "validation still runs before exhaustion at MAX");
    check(Fixture::high_water(store) == UINT64_MAX, "invalid commit at MAX changes nothing");
    check(store.get_raw_state(81) != nullptr && equal_samples(last, *store.get_raw_state(81)),
          "invalid commit at MAX preserves last-good sample");
    const uint8_t next_bytes[4] = {8, 0, 0, 0};
    check(store.commit(81, make_valid_uint32(8, next_bytes), 53, make_origin(0x144041)) ==
              RawStateCommit::IDENTITY_EXHAUSTED,
          "valid commit at MAX reports IDENTITY_EXHAUSTED");
    check(Fixture::high_water(store) == UINT64_MAX && equal_samples(last, *store.get_raw_state(81)),
          "exhaustion at MAX preserves high-water and last-good sample");
}

void test_copy_carries_seeded_highwater_and_owned_values() {
    const uint64_t max = UINT64_MAX;
    Store source;
    check(source.configure(kSelections), "copy source configures");
    check(Fixture::seed_high_water(source, max - 2), "copy source seeds MAX-2");
    const uint8_t original_bytes[4] = {0x34, 0x12, 0, 0};
    uint8_t caller_bytes[4] = {0x34, 0x12, 0, 0};
    check(source.commit(81, make_valid_uint32(0x1234, caller_bytes), 60, make_origin(0x144041)) ==
              RawStateCommit::STORED,
          "copy source stores first sample with seeded identity");
    caller_bytes[0] = 0xff;
    const auto *source_sample = source.get_raw_state(81);
    check(source_sample != nullptr && source_sample->commit_id == max - 1 &&
              sample_has_exact_value(*source_sample, Representation::UINT32, 0x1234, original_bytes, 4),
          "copy source keeps owned value0x1234, original bytes and MAX-1 identity after caller buffer mutation");
    const Sample original_snapshot = *source_sample;

    Store copy(source);
    check(Fixture::high_water(copy) == max - 1, "copy construction carries seeded high-water");
    check(copy.get_raw_state(81) != nullptr && equal_samples(original_snapshot, *copy.get_raw_state(81)),
          "copy construction carries exact owned sample bytes and metadata");
    check(copy.get_raw_state(81) != nullptr &&
              sample_has_exact_value(*copy.get_raw_state(81), Representation::UINT32, 0x1234, original_bytes, 4),
          "copy construction retains exact value0x1234 and original bytes");
    check(copy.get_raw_state(81) != source.get_raw_state(81), "copy owns independent storage");
    const uint8_t next_bytes[4] = {2, 0, 0, 0};
    const uint8_t source_next_bytes[4] = {3, 0, 0, 0};
    const uint8_t copy_exhaust_bytes[4] = {4, 0, 0, 0};
    const uint8_t source_exhaust_bytes[4] = {5, 0, 0, 0};
    check(copy.commit(81, make_valid_uint32(2, next_bytes), 61, make_origin(0x148041)) == RawStateCommit::STORED,
          "copied store advances its independent sequence");
    check(copy.get_raw_state(81) != nullptr && copy.get_raw_state(81)->commit_id == max,
          "copied store reaches MAX independently");
    check(copy.get_raw_state(81) != nullptr &&
              sample_has_exact_value(*copy.get_raw_state(81), Representation::UINT32, 2, next_bytes, 4),
          "copied store retains value2 and original bytes at MAX");
    check(source.get_raw_state(81) != nullptr && equal_samples(original_snapshot, *source.get_raw_state(81)),
          "advancing the copy leaves the source retained snapshot unchanged");
    check(Fixture::high_water(source) == max - 1, "advancing the copy leaves the source high-water unchanged");
    check(source.commit(81, make_valid_uint32(3, source_next_bytes), 62, make_origin(0x144041)) ==
              RawStateCommit::STORED,
          "source advances its own sequence after copy construction");
    check(source.get_raw_state(81) != nullptr && source.get_raw_state(81)->commit_id == max,
          "source reaches the same next identity independently");
    check(source.get_raw_state(81) != nullptr &&
              sample_has_exact_value(*source.get_raw_state(81), Representation::UINT32, 3, source_next_bytes, 4),
          "source retains distinct value3 and original bytes at MAX");
    check(copy.commit(81, make_valid_uint32(4, copy_exhaust_bytes), 63, make_origin(0x148041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED &&
              source.commit(81, make_valid_uint32(5, source_exhaust_bytes), 64, make_origin(0x148041)) ==
                  RawStateCommit::IDENTITY_EXHAUSTED,
          "each copy independently terminates at MAX without reuse");

    Store assignment_source;
    check(assignment_source.configure(kSelections), "copy assignment source configures");
    check(Fixture::seed_high_water(assignment_source, max - 2), "copy assignment source seeds MAX-2");
    const uint8_t assign_bytes[4] = {0x78, 0x56, 0, 0};
    const uint8_t assigned_bytes[4] = {6, 0, 0, 0};
    const uint8_t source_assigned_bytes[4] = {7, 0, 0, 0};
    check(assignment_source.commit(82, make_valid_uint32(0x5678, assign_bytes), 65, make_origin(0x148041)) ==
              RawStateCommit::STORED,
          "copy assignment source stores a seeded sample");
    check(assignment_source.get_raw_state(82) != nullptr &&
              assignment_source.get_raw_state(82)->commit_id == max - 1 &&
              sample_has_exact_value(*assignment_source.get_raw_state(82), Representation::UINT32, 0x5678,
                                     assign_bytes, 4),
          "copy assignment source retains value0x5678 and original bytes at MAX-1");
    const Sample assigned_snapshot = *assignment_source.get_raw_state(82);
    check(sample_has_exact_value(assigned_snapshot, Representation::UINT32, 0x5678, assign_bytes, 4),
          "copy assignment snapshot retains exact value0x5678 and original bytes");
    Store assigned;
    assigned = assignment_source;
    check(Fixture::high_water(assigned) == max - 1, "copy assignment carries seeded high-water");
    check(assigned.get_raw_state(82) != nullptr && equal_samples(assigned_snapshot, *assigned.get_raw_state(82)),
          "copy assignment carries exact owned sample bytes and metadata");
    check(assigned.commit(82, make_valid_uint32(6, assigned_bytes), 66, make_origin(0x148041)) ==
              RawStateCommit::STORED,
          "copy-assigned target advances to MAX from carried high-water");
    check(assigned.get_raw_state(82) != nullptr && assigned.get_raw_state(82)->commit_id == max &&
              sample_has_exact_value(*assigned.get_raw_state(82), Representation::UINT32, 6, assigned_bytes, 4),
          "copy-assigned target retains distinct value6 and original bytes at MAX");
    check(Fixture::high_water(assignment_source) == max - 1,
          "copy assignment leaves the source sequence independent before source advance");
    check(assignment_source.commit(82, make_valid_uint32(7, source_assigned_bytes), 67, make_origin(0x148041)) ==
              RawStateCommit::STORED,
          "copy assignment source advances independently after assignment");
    check(assignment_source.get_raw_state(82) != nullptr && assignment_source.get_raw_state(82)->commit_id == max &&
              sample_has_exact_value(*assignment_source.get_raw_state(82), Representation::UINT32, 7,
                                     source_assigned_bytes, 4),
          "copy assignment source retains distinct value7 and original bytes at MAX independently");

    Store seeded_absent;
    check(seeded_absent.configure(kSelections), "assignment absence source configures");
    check(Fixture::seed_high_water(seeded_absent, max - 1), "assignment absence source seeds MAX-1");
    Store absence_target;
    absence_target = seeded_absent;
    check(Fixture::high_water(absence_target) == max - 1, "copy assignment carries a seeded absent high-water");
    check(absence_target.get_raw_state(81) == nullptr && absence_target.get_raw_state(82) == nullptr,
          "copy assignment carries explicit absence without identity history");
    const uint8_t absent_bytes[4] = {6, 0, 0, 0};
    check(absence_target.commit(81, make_valid_uint32(6, absent_bytes), 68, make_origin(0x144041)) ==
              RawStateCommit::STORED,
          "assigned absent target reaches MAX from carried high-water");
    check(absence_target.get_raw_state(81) != nullptr && absence_target.get_raw_state(81)->commit_id == max &&
              sample_has_exact_value(*absence_target.get_raw_state(81), Representation::UINT32, 6, absent_bytes, 4),
          "assigned absent target retains value6 and original bytes at MAX");
}

void test_configure_reconfigure_preserve_seeded_highwater() {
    const uint64_t max = UINT64_MAX;
    Store store;
    check(store.configure(kSelections), "reconfigure fixture configures");
    check(Fixture::seed_high_water(store, max - 2), "reconfigure fixture seeds MAX-2");
    const uint8_t seven_bytes[4] = {7, 0, 0, 0};
    const uint8_t one_bytes[4] = {1, 0, 0, 0};
    check(store.commit(81, make_valid_uint32(7, seven_bytes), 70, make_origin(0x144041)) == RawStateCommit::STORED,
          "reconfigure fixture stores first sample");
    const Sample stored = *store.get_raw_state(81);
    check(stored.commit_id == max - 1 &&
              sample_has_exact_value(stored, Representation::UINT32, 7, seven_bytes, 4),
          "reconfigure fixture identity is MAX-1 with value7 and original bytes");
    const std::array<Store::Selection, 2> rejected{{
        {uint16_t(81), Representation::UINT32, 0},
        {uint16_t(81), Representation::UINT16, 0},
    }};
    check(!store.configure(rejected), "duplicate reconfigure is rejected");
    check(Fixture::high_water(store) == max - 1, "rejected reconfigure preserves seeded high-water");
    check(store.get_raw_state(81) != nullptr && equal_samples(stored, *store.get_raw_state(81)),
          "rejected reconfigure preserves retained sample and identity");
    const std::array<Store::Selection, 2> reconfigured{{
        {uint16_t(83), Representation::UINT16, 0},
        {uint16_t(0), Representation::UNKNOWN, 0},
    }};
    check(store.configure(reconfigured), "valid reconfigure is accepted");
    check(Fixture::high_water(store) == max - 1, "accepted reconfigure preserves seeded high-water");
    check(store.get_raw_state(83) == nullptr && !store.is_selected(81) && store.is_selected(83),
          "accepted reconfigure clears samples and replaces selection");
    const uint8_t uint16_bytes[2] = {0x34, 0x12};
    check(store.commit(83, make_fixed(Representation::UINT16, 0x1234, uint16_bytes, 2), 71,
                       make_origin(0x14C041)) == RawStateCommit::STORED,
          "commit after accepted reconfigure stores");
    check(store.get_raw_state(83) != nullptr && store.get_raw_state(83)->commit_id == max &&
              sample_has_exact_value(*store.get_raw_state(83), Representation::UINT16, 0x1234, uint16_bytes, 2),
          "accepted reconfigure consumes the last seeded identity retaining value0x1234 and bytes");
    const uint8_t uint16_next[2] = {0x78, 0x56};
    check(store.commit(83, make_fixed(Representation::UINT16, 0x5678, uint16_next, 2), 72,
                       make_origin(0x14C041)) == RawStateCommit::IDENTITY_EXHAUSTED,
          "reconfigured store is terminally exhausted at MAX");

    Store empty_cycle;
    check(empty_cycle.configure(kSelections), "empty reconfigure fixture configures");
    check(Fixture::seed_high_water(empty_cycle, max - 1), "empty reconfigure fixture seeds MAX-1");
    const std::array<Store::Selection, 2> empty{{
        {uint16_t(0), Representation::UNKNOWN, 0},
        {uint16_t(0), Representation::UNKNOWN, 0},
    }};
    check(empty_cycle.configure(empty), "empty reconfigure is accepted");
    check(Fixture::high_water(empty_cycle) == max - 1, "empty reconfigure preserves seeded high-water");
    check(empty_cycle.commit(81, make_valid_uint32(1, one_bytes), 73, make_origin(0x144041)) ==
              RawStateCommit::UNSELECTED,
          "empty reconfigure still rejects commits");
    check(Fixture::high_water(empty_cycle) == max - 1, "unselected rejection consumes no seeded identity");
    check(empty_cycle.configure(kSelections), "reconfigure back is accepted");
    check(Fixture::high_water(empty_cycle) == max - 1, "reconfigure back preserves seeded high-water");
    check(empty_cycle.commit(81, make_valid_uint32(1, one_bytes), 74, make_origin(0x144041)) ==
              RawStateCommit::STORED,
          "commit after reconfigure back stores");
    check(empty_cycle.get_raw_state(81) != nullptr && empty_cycle.get_raw_state(81)->commit_id == max &&
              sample_has_exact_value(*empty_cycle.get_raw_state(81), Representation::UINT32, 1, one_bytes, 4),
          "commit after reconfigure back reaches MAX retaining value1 and original bytes");
}

void test_no_heap_allocation_from_fixture() {
    const std::size_t before = g_allocations;
    Store store;
    check(store.configure(kSelections), "allocation fixture configures");
    bool ok = Fixture::high_water(store) == 0;
    ok = ok && Fixture::seed_high_water(store, UINT64_MAX - 2);
    ok = ok && Fixture::high_water(store) == UINT64_MAX - 2;
    const uint8_t bytes[4] = {1, 0, 0, 0};
    ok = ok && store.commit(81, make_valid_uint32(1, bytes), 80, make_origin(0x144041)) == RawStateCommit::STORED;
    ok = ok && store.get_raw_state(81) != nullptr &&
         sample_has_exact_value(*store.get_raw_state(81), Representation::UINT32, 1, bytes, 4);
    uint32_t age = 0;
    ok = ok && store.get_age_ms(81, 85, age) && age == 5;
    ok = ok && store.status(81, 85, 5) == RawStateStatus::PRESENT;
    check(ok, "fixture seed/observe and real store operations succeed");
    check(g_allocations == before, "fixture seeding and observation allocate no heap memory");
}

void test_multi_tu_opt_in_consistency() {
    Store store;
    check(store.configure(kSelections), "multi-TU fixture configures");
    uint64_t observed = 0;
    check(raw_state_seam_peer_seed(store, UINT64_MAX - 1, observed),
          "separate opted-in TU seeds the same store type");
    check(observed == UINT64_MAX - 1, "separate opted-in TU observes the seeded high-water");
    check(Fixture::high_water(store) == UINT64_MAX - 1, "main TU observes the peer-seeded high-water");
    const uint8_t bytes[4] = {1, 0, 0, 0};
    check(store.commit(82, make_valid_uint32(1, bytes), 90, make_origin(0x148041)) == RawStateCommit::STORED,
          "commit after peer seed stores in the main TU");
    check(store.get_raw_state(82) != nullptr &&
              sample_has_exact_value(*store.get_raw_state(82), Representation::UINT32, 1, bytes, 4),
          "commit after peer seed retains value1 and original bytes");
    check(raw_state_seam_peer_high_water(store) == UINT64_MAX,
          "peer TU observes MAX high-water after a main-TU commit");
}

}  // namespace

int main() {
    test_fixture_precondition_guard();
    test_default_construction_and_first_identity();
    test_seed_terminal_boundaries();
    test_seed_preserves_state_and_rejects_invalid_lowering();
    test_rejection_at_boundary_preserves_last_identity();
    test_copy_carries_seeded_highwater_and_owned_values();
    test_configure_reconfigure_preserve_seeded_highwater();
    test_no_heap_allocation_from_fixture();
    test_multi_tu_opt_in_consistency();
    if (g_failures != 0) {
        std::printf("FAIL: %d raw-state privileged seam assertions failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("PASS: raw-state privileged test fixture seam checks\n");
    return EXIT_SUCCESS;
}
