// Negative default-build probe for the raw-state privileged test fixture.
//
// tests/test_raw_state_seam.py compiles this file WITHOUT
// ZEHNDER_RAW_STATE_TEST_ACCESS and requires compilation to fail with the
// private-member access error for RawStateStore::last_commit_id_. The test
// support fixture type exists in this translation unit, so the only rejection
// is the missing privileged friendship, not a missing declaration. This file is
// never linked into a test executable.

#include <cstdint>

#include "raw_state_store.h"
#include "raw_state_test_fixture.h"

int main() {
    using zehnder_comfoair_q::RawStateStore;
    using zehnder_comfoair_q::RawStateStorePrivilegedTestFixture;
    RawStateStore<uint16_t, 2, 8> store;
    const bool seeded = RawStateStorePrivilegedTestFixture::seed_high_water(store, UINT64_MAX);
    const uint64_t observed = RawStateStorePrivilegedTestFixture::high_water(store);
    return seeded && observed == UINT64_MAX ? 0 : 1;
}
