#pragma once
#include "zehnder_comfoair_read.h"

namespace zehnder_comfoair_q {
// Optional stored-only serving. Snapshot before entering arbitrary entity code.
// Refuse float precision loss; wider exact values remain available as raw bytes.
template<class Publisher> bool serve_reported_numeric(ZehnderComfoAirRead *reader, uint16_t index,
                                                       uint64_t commit_id, Publisher *publisher) {
    ZehnderComfoAirRead::Sample snapshot;
    if (!reader || !publisher || !reader->copy_for_serve(index, commit_id, snapshot) ||
        snapshot.representation == Representation::TEXT) return false;
    float numeric;
    if (!reported_numeric(snapshot, numeric)) return false;
    publisher->publish_state(numeric);
    return true;
}
// Composable callbacks use their expected identity/type as well as index+commit.
template<class Publisher> bool serve_reported_numeric(ZehnderComfoAirRead *reader, uint16_t index,
        uint64_t commit_id, const ReadSource &expected, Representation representation, Publisher *publisher) {
    ZehnderComfoAirRead::Sample snapshot;
    if (!reader || !publisher || !reader->copy_for_serve(index, commit_id, snapshot) ||
        !(snapshot.source == expected) || snapshot.representation != representation ||
        snapshot.representation == Representation::TEXT) return false;
    float numeric;
    if (!reported_numeric(snapshot, numeric)) return false;
    publisher->publish_state(numeric);
    return true;
}
}  // namespace zehnder_comfoair_q
