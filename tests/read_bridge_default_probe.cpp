// Default/non-opt-in negative compile probe for the P5 privileged bridge.
//
// Compiling this translation unit WITHOUT ZEHNDER_RAW_STATE_TEST_ACCESS must
// fail with private-access diagnostics at the P5 bridge boundary; it must not
// produce an executable. The accepted P3 fixture header is test support only.
#include "reported_store.h"
#include "read_privileged_test_fixture.h"

int main() {
    using namespace zehnder_comfoair_q;
    ReportedStore<2, 2> store;
    return ReadPrivilegedTestFixture::reported_store_high_water(store) == 0 ? 0 : 1;
}
