// Separate consistent default/opt-in build layout probe for the P5 bridge.
#include "reported_store.h"

#include <cstdio>
#include <type_traits>

using namespace zehnder_comfoair_q;

template <std::size_t Capacity, std::size_t Bytes> void report_store(const char *label) {
    using Store = ReportedStore<Capacity, Bytes>;
    std::printf("label=%s size=%zu align=%zu standard_layout=%d trivially_copyable=%d\n", label, sizeof(Store),
                alignof(Store), std::is_standard_layout<Store>::value, std::is_trivially_copyable<Store>::value);
}

int main() {
    std::printf("ReadSource size=%zu align=%zu\n", sizeof(ReadSource), alignof(ReadSource));
    std::printf("ReadSelection size=%zu align=%zu\n", sizeof(ReadSelection), alignof(ReadSelection));
    report_store<1, 1>("reported_1_1");
    report_store<2, 16>("reported_2_16");
    report_store<4, 16>("reported_4_16");
    report_store<5, 2>("reported_5_2");
    report_store<32, 64>("reported_32_64");
    return 0;
}
