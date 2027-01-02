#pragma once

// Test-build-only privileged fixture bridge for the P5 read component/store.
//
// This header is test support, never runtime/product code. It defines the
// ReadPrivilegedTestFixture named by the guarded friend declarations in
// components/zehnder_comfoair_read/reported_store.h and
// components/zehnder_comfoair_read/zehnder_comfoair_read.h. Those declarations
// exist only when the whole test target is compiled with
// ZEHNDER_RAW_STATE_TEST_ACCESS defined before any header inclusion. Selecting
// HOST or including this header does not opt in.
//
// P5 owns only its own private component/ReportedStore boundaries. Actual
// accepted-commit high-water seeding and observation are delegated to the
// accepted P3 RawStateStorePrivilegedTestFixture in
// tests/raw_state_test_fixture.h; this bridge adds no second counter, allocator,
// store state, layout member, heap allocation or production branch.
//
// Every translation unit in one test executable sharing any affected
// P5/P3 class specialization must use the same guard state (whole-target
// compiler flag before header inclusion). Keep opted-in test executables
// separate from default host and production/SDK builds. Reach the actual
// configured component's shared store only at quiescent setup/optional
// read-only observation before/after tested public requests, never during a
// drain, callback or transaction, and never seed below retained identities.

#include <cstdint>

#include "raw_state_test_fixture.h"

namespace zehnder_comfoair_q {

struct ReadPrivilegedTestFixture {
    // Seed the actual shared RawStateStore wrapped by a P5 ReportedStore.
    template <typename Reported>
    static bool seed_reported_store(Reported &reported, uint64_t high_water) {
        return RawStateStorePrivilegedTestFixture::seed_high_water(reported.store_, high_water);
    }

    // Read-only observation of that same shared store's high-water mark.
    template <typename Reported>
    static uint64_t reported_store_high_water(const Reported &reported) {
        return RawStateStorePrivilegedTestFixture::high_water(reported.store_);
    }

    // Seed the actual shared RawStateStore wrapped by the configured
    // ZehnderComfoAirRead component's ReportedStore.
    template <typename Reader>
    static bool seed_component_store(Reader &reader, uint64_t high_water) {
        return seed_reported_store(reader.store_, high_water);
    }

    // Read-only observation of the configured component's shared store
    // high-water mark.
    template <typename Reader>
    static uint64_t component_store_high_water(const Reader &reader) {
        return reported_store_high_water(reader.store_);
    }
};

}  // namespace zehnder_comfoair_q
