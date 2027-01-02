// Opted-in pure checks for the P5 privileged fixture bridge.
//
// Compile together with tests/read_bridge_peer.cpp under the whole-target
// ZEHNDER_RAW_STATE_TEST_ACCESS guard before header inclusion. This exercises
// the actual P5 ReportedStore boundary delegating to the accepted P3
// RawStateStorePrivilegedTestFixture; it is not the production circuit proof
// (that remains the real host component regression).
#include "reported_store.h"
#include "read_privileged_test_fixture.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

bool read_bridge_peer_seed(zehnder_comfoair_q::ReportedStore<2, 2> &store, uint64_t high_water,
                           uint64_t &observed);
uint64_t read_bridge_peer_high_water(const zehnder_comfoair_q::ReportedStore<2, 2> &store);

namespace {

int g_failures = 0;

void check(bool condition, const char *contract) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", contract);
    if (!condition) ++g_failures;
}

using namespace zehnder_comfoair_q;
using Store = ReportedStore<2, 2>;
using Fixture = ReadPrivilegedTestFixture;
using Sample = ReportedSample<2>;

bool canonical_uint16_consistent(uint64_t raw, const uint8_t *encoded) {
    RepresentationValue decoded;
    if (decode_representation(Representation::UINT16, encoded, 2, 0, decoded) != DecodeStatus::OK)
        return false;
    return decoded.representation == Representation::UINT16 && decoded.numeric.raw == raw &&
           !decoded.numeric.is_signed && decoded.encoded_length == 2 && decoded.text_length == 0;
}

RepresentationValue make_value(uint64_t raw, const uint8_t *encoded) {
    RepresentationValue value;
    value.representation = Representation::UINT16;
    value.numeric.raw = raw;
    value.numeric.is_signed = false;
    value.encoded = encoded;
    value.encoded_length = 2;
    value.text_length = 0;
    return value;
}

bool exact_sample(const Sample &sample, ReadSource source, uint64_t raw, const uint8_t *encoded,
                  uint64_t commit_id) {
    return sample.present && sample.source == source && sample.representation == Representation::UINT16 &&
           sample.value.raw == raw && !sample.value.is_signed && sample.length == 2 &&
           sample.encoded[0] == encoded[0] && sample.encoded[1] == encoded[1] &&
           sample.commit_id == commit_id;
}

void test_default_and_seeded_store() {
    ReadSelection selections[2] = {
        {{1, 28, 1, 3}, Representation::UINT16, 0, true, false, RmiGetType::ACTUAL},
        {{1, 28, 1, 4}, Representation::UINT16, 0, true, false, RmiGetType::ACTUAL},
    };
    Store store;
    check(store.configure(selections, 2), "P5 bridge store configures two selected sources");
    check(Fixture::reported_store_high_water(store) == 0, "P5 bridge default shared high-water is zero");
    check(Fixture::seed_reported_store(store, UINT64_MAX - 1), "P5 bridge seeds actual shared store to MAX-1");
    check(Fixture::reported_store_high_water(store) == UINT64_MAX - 1,
          "P5 bridge observes seeded shared high-water MAX-1");
    Sample absent;
    check(!store.copy(selections[0].source, absent) && !store.copy(selections[1].source, absent),
          "seeding preserves explicit absence");
    const uint8_t first_bytes[2] = {0x34, 0x12};
    const uint8_t second_bytes[2] = {0x78, 0x56};
    check(canonical_uint16_consistent(0x1234, first_bytes),
          "canonical P2 decode accepts first UINT16 bytes");
    check(canonical_uint16_consistent(0x5678, second_bytes),
          "canonical P2 decode accepts second UINT16 bytes");
    const auto first = store.commit(selections[0].source, make_value(0x1234, first_bytes), 10, {0x144041u, true, false});
    check(first.stored() && first.commit_id == UINT64_MAX,
          "first public commit consumes the final shared identity MAX");
    Sample first_sample;
    check(store.copy(selections[0].source, first_sample) &&
              exact_sample(first_sample, selections[0].source, 0x1234, first_bytes, UINT64_MAX),
          "first commit retains exact typed value, bytes, source and MAX identity");
    const auto second =
        store.commit(selections[1].source, make_value(0x5678, second_bytes), 11, {0x148041u, true, false});
    check(second.status == RawStateCommit::IDENTITY_EXHAUSTED && second.commit_id == 0,
          "second commit at MAX is rejected as IDENTITY_EXHAUSTED");
    check(Fixture::reported_store_high_water(store) == UINT64_MAX,
          "exhaustion leaves shared high-water at MAX");
    Sample second_absent;
    check(!store.copy(selections[1].source, second_absent),
          "rejected commit leaves the second source absent");
    Sample first_after;
    check(store.copy(selections[0].source, first_after) &&
              exact_sample(first_after, selections[0].source, 0x1234, first_bytes, UINT64_MAX),
          "rejected commit preserves first retained sample");

    Store copy_source;
    check(copy_source.configure(selections, 2), "copy source configures");
    check(Fixture::seed_reported_store(copy_source, UINT64_MAX - 2), "copy source seeds MAX-2");
    const auto copied_first =
        copy_source.commit(selections[0].source, make_value(0x1234, first_bytes), 12, {0x144041u, true, false});
    check(copied_first.stored() && copied_first.commit_id == UINT64_MAX - 1,
          "copy source consumes MAX-1");
    Store assigned;
    assigned = copy_source;
    check(Fixture::reported_store_high_water(assigned) == UINT64_MAX - 1,
          "P5 ReportedStore public copy assignment carries seeded high-water");
    Sample assigned_sample;
    check(assigned.copy(selections[0].source, assigned_sample) &&
              exact_sample(assigned_sample, selections[0].source, 0x1234, first_bytes, UINT64_MAX - 1),
          "copy assignment carries the owned shared sample and identity");
    const auto assigned_second =
        assigned.commit(selections[1].source, make_value(0x5678, second_bytes), 13, {0x148041u, true, false});
    check(assigned_second.stored() && assigned_second.commit_id == UINT64_MAX,
          "assigned store advances independently to MAX");
    check(Fixture::reported_store_high_water(copy_source) == UINT64_MAX - 1,
          "advancing assigned copy leaves source shared high-water independent");
    const auto source_second =
        copy_source.commit(selections[1].source, make_value(0x5678, second_bytes), 14, {0x148041u, true, false});
    check(source_second.stored() && source_second.commit_id == UINT64_MAX,
          "source advances independently to MAX");
    Store peer_store;
    check(peer_store.configure(selections, 2), "peer multi-TU bridge fixture configures");
    uint64_t peer_observed = 0;
    check(read_bridge_peer_seed(peer_store, UINT64_MAX - 1, peer_observed),
          "peer opted-in TU seeds same P5 ReportedStore type");
    check(peer_observed == UINT64_MAX - 1 && read_bridge_peer_high_water(peer_store) == UINT64_MAX - 1,
          "peer TU observes same seeded high-water");
    check(Fixture::reported_store_high_water(peer_store) == UINT64_MAX - 1,
          "main TU observes peer-seeded high-water");
}

}  // namespace

int main() {
    test_default_and_seeded_store();
    if (g_failures != 0) {
        std::printf("FAIL: %d P5 privileged bridge assertions failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("PASS: P5 privileged fixture bridge checks\n");
    return EXIT_SUCCESS;
}
