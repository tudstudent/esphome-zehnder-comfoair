#pragma once

// Test-build-only privileged fixture support for the shared raw-state store.
//
// This header is test support, not runtime/product code. It defines the
// RawStateStorePrivilegedTestFixture named by the guarded friend declaration in
// components/zehnder_comfoair_q/raw_state_store.h. That declaration exists only
// when the whole test target is compiled with ZEHNDER_RAW_STATE_TEST_ACCESS
// defined (for example a whole-target compiler flag) before any header
// inclusion. Selecting HOST or including this header does not opt in: compiling
// an access through this fixture without the guard fails with a private-member
// access error from RawStateStore::last_commit_id_.
//
// Every translation unit in one test executable that includes raw_state_store.h
// or this header must use the same guard state. Do not mix default and opted-in
// class definitions in one executable even though the object layout matches;
// that is an ODR violation. Keep test executables separate from production and
// SDK builds.
//
// Fixture contract (privileged test setup/observation only):
// - seed_high_water() initializes an owned, configured, quiescent store
//   instance's existing accepted-commit high-water mark to the supplied
//   uint64_t (UINT64_MAX-2, UINT64_MAX-1 and UINT64_MAX are valid targets).
//   It refuses to lower the mark below the current high-water or below any
//   retained sample's commit_id (returns false without modifying the store).
//   It never changes selection, presence, samples, values, encoded bytes,
//   accepted ids, receipt time or CAN origin, and adds no storage or allocation.
// - high_water() only observes that same mark for assertions.
// Callers seed only an owned fixture before the tested operation, never during
// a callback, drain or transaction, and use fresh fixtures for lower seeds
// instead of reusing or resetting live sequences.

#include <cstddef>
#include <cstdint>

#include "raw_state_store.h"

namespace zehnder_comfoair_q {

struct RawStateStorePrivilegedTestFixture {
    // Seed the existing high-water mark. Returns false without modifying the
    // store when the requested mark would precede the current high-water or a
    // retained sample identity.
    template <typename Identity, std::size_t Capacity, std::size_t MaxEncodedBytes, typename Policy>
    static bool seed_high_water(RawStateStore<Identity, Capacity, MaxEncodedBytes, Policy> &store,
                                uint64_t high_water) {
        uint64_t retained_high_water = 0;
        for (const auto &entry : store.entries_) {
            if (entry.present && entry.sample.commit_id > retained_high_water)
                retained_high_water = entry.sample.commit_id;
        }
        if (high_water < store.last_commit_id_ || high_water < retained_high_water)
            return false;
        store.last_commit_id_ = high_water;
        return true;
    }

    // Read-only observation of the existing high-water mark.
    template <typename Identity, std::size_t Capacity, std::size_t MaxEncodedBytes, typename Policy>
    static uint64_t high_water(const RawStateStore<Identity, Capacity, MaxEncodedBytes, Policy> &store) {
        return store.last_commit_id_;
    }
};

}  // namespace zehnder_comfoair_q
