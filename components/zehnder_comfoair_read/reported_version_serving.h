#pragma once
#include "zehnder_comfoair_read.h"
#include "reported_version.h"
#include <string>

namespace zehnder_comfoair_q {
template<class Publisher> bool serve_reported_version(ZehnderComfoAirRead *reader, uint16_t index,
        uint64_t commit_id, const ReadSource &expected, Publisher *publisher) {
    ZehnderComfoAirRead::Sample snapshot;
    std::array<char,9> text{};
    if (!reader || !publisher || !reader->copy_for_serve(index, commit_id, snapshot) ||
        !format_reported_version(snapshot, expected, commit_id, text)) return false;
    // Nothing borrowed from the reader survives the publisher callback.
    publisher->publish_state(std::string(text.data(), 8));
    return true;
}
}
