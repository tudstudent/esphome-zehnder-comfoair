#pragma once
#include "reported_store.h"
#include <cinttypes>
#include <cstdio>

namespace zehnder_comfoair_q {
// Render the already-decoded VERSION value, never its wire bytes or float state.
template<std::size_t Bytes> bool format_reported_version(const ReportedSample<Bytes> &snapshot,
        const ReadSource &expected, uint64_t commit_id, std::array<char,9> &output) {
    if (!snapshot.present || !(snapshot.source == expected) || commit_id == 0 || snapshot.commit_id != commit_id ||
        snapshot.representation != Representation::VERSION || snapshot.length != 4 ||
        snapshot.value.is_signed || snapshot.value.raw > UINT32_MAX) return false;
    return std::snprintf(output.data(), output.size(), "%08" PRIX32, uint32_t(snapshot.value.raw)) == 8;
}
}
