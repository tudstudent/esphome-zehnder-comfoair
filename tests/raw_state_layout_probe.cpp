// Layout/alignment probe compiled by tests/test_raw_state_seam.py as two
// separate consistent builds: one default build and one with the whole-target
// opt-in guard. The two outputs must match; they are never mixed in one binary.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "raw_state_store.h"

namespace {

using namespace zehnder_comfoair_q;

struct CustomKey {
    uint16_t left = 0;
    uint16_t right = 0;

    bool operator==(const CustomKey &other) const { return left == other.left && right == other.right; }
};

struct CustomPolicy {
    static bool valid(const CustomKey &) { return true; }
    static bool equal(const CustomKey &left, const CustomKey &right) { return left == right; }
    static bool match(const CustomKey &selected, const CustomKey &candidate) { return selected == candidate; }
    static bool overlaps(const CustomKey &left, const CustomKey &right) { return left == right; }
};

template <typename Store>
void report(const char *name) {
    std::printf("%s size=%zu align=%zu trivially_copyable=%d standard_layout=%d\n", name, sizeof(Store), alignof(Store),
                std::is_trivially_copyable<Store>::value ? 1 : 0, std::is_standard_layout<Store>::value ? 1 : 0);
}

}  // namespace

int main() {
    report<RawStateStore<uint16_t, 1, 8>>("uint16_1_8");
    report<RawStateStore<uint16_t, 2, 8>>("uint16_2_8");
    report<RawStateStore<uint16_t, 3, 16>>("uint16_3_16");
    report<RawStateStore<CustomKey, 2, 4, CustomPolicy>>("custom_2_4");
    return 0;
}
