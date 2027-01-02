#pragma once

// Host-test include shim only (never runtime/product source).
//
// ESPHome copies custom test includes flat into the generated host source root.
// The accepted P3 test fixture header includes "raw_state_store.h" expecting
// the shared component include directory; this shim maps that include to the
// actual generated component header already selected by the candidate build.
#include "esphome/components/zehnder_comfoair_q/raw_state_store.h"
