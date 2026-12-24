#pragma once
#include "esphome/components/test_canbus/test_canbus.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"

namespace log_get_test {
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
inline ReadSource source(uint8_t peer) { return {peer, 0x29, 1, 1}; }
inline ReadTarget target(uint8_t peer) { return ReadTarget::for_property(source(peer), RmiGetType::ACTUAL); }

template<typename Bus>
uint32_t request(ZehnderComfoAirRead &reader, Bus &bus, uint8_t peer) {
    const auto before = bus.sent.size();
    check(reader.request(source(peer), RmiGetType::ACTUAL), "manual LOG property GET accepted");
    check(bus.sent.size() == before+1, "exactly one request frame");
    const auto &frame = bus.sent.back();
    // Independent wire expectation: GET, LOG, subunit1, ACTUAL, property1.
    check(frame.can_data_length_code == 5 && frame.data[0] == 0x01 && frame.data[1] == 0x29 &&
          frame.data[2] == 0x01 && frame.data[3] == 0x10 && frame.data[4] == 0x01 &&
          frame.use_extended_id && !frame.remote_transmission_request,
          "exact 01 29 01 10 01 request, no constructor/opcode/selector byte");
    return make_rmi_response_expectation(frame.can_id);
}
inline void obligation(ZehnderComfoAirRead &reader, uint16_t index) {
    ReadSelection selection;
    check(reader.copy_selection(index, selection) &&
          selection.obligation == ReadObligation::SERVER_LOOKUP_REQUIRED,
          "selection retains server lookup obligation, never host-ready");
}
inline ReadOperationOutcome outcome(ZehnderComfoAirRead &reader, uint8_t peer, RmiOutcomeStatus status) {
    ReadOperationOutcome out;
    check(reader.copy_operation_outcome(target(peer), out) && out.target == target(peer) && out.result.kind == RmiRequestKind::GET &&
          out.result.status == status && out.obligation == ReadObligation::SERVER_LOOKUP_REQUIRED,
          "terminal outcome retains server lookup obligation");
    return out;
}
inline ZehnderComfoAirRead::Sample sample(ZehnderComfoAirRead &reader, uint8_t peer, uint8_t byte,
                                         uint32_t can_id, uint32_t before, uint32_t after) {
    ZehnderComfoAirRead::Sample out;
    check(reader.copy_reported(source(peer), out) && out.source == source(peer) && out.present &&
          out.representation == Representation::UINT8 && out.length == 1 && out.encoded[0] == byte &&
          out.value.raw == byte && !out.value.is_signed && out.commit_id != 0 && out.can_id == can_id &&
          uint32_t(out.received_ms-before) <= uint32_t(after-before),
          "exact raw uint8 source/time/CAN/commit, not Boolean or log count");
    return out;
}
template<typename Bus>
void run(ZehnderComfoAirRead &reader, Bus &bus) {
    ZehnderComfoAirRead::Sample copied;
    ReadOperationOutcome out;
    for (uint16_t i=0; i<3; ++i) obligation(reader, i);
    check(bus.sent.empty() && bus.requests.empty(), "no boot/default/poll request");
    check(!reader.copy_reported(source(1), copied) && !reader.copy_operation_outcome(target(1), out),
          "no synthetic value or outcome before first request");
    auto response = request(reader, bus, 1);
    bus.receive_frame(response | (1u<<15), {0x0C});
    out = outcome(reader, 1, RmiOutcomeStatus::ERROR);
    check(out.result.origin == RmiOutcomeOrigin::REMOTE && out.result.error_code == 0x0C,
          "absent LOG is ordinary REMOTE 0x0C outcome");
    check(!reader.copy_reported(source(1), copied), "absent does not synthesize zero");
    obligation(reader, 0);

    response = request(reader, bus, 1);
    const auto before = esphome::millis();
    bus.receive_frame(response, {0xA7});
    const auto first = sample(reader, 1, 0xA7, response, before, esphome::millis());
    outcome(reader, 1, RmiOutcomeStatus::OK);
    check(reader.copy_for_serve(0, first.commit_id, copied) && copied.value.raw == 0xA7,
          "exposed cached success serves exact selected commit");
    check(!reader.copy_for_serve(0, first.commit_id+1, copied), "wrong commit cannot serve");
    response = request(reader, bus, 1);
    bus.receive_frame(response | (1u<<15), {0x0C});
    outcome(reader, 1, RmiOutcomeStatus::ERROR);
    check(reader.copy_reported(source(1), copied) && copied.commit_id == first.commit_id &&
          copied.received_ms == first.received_ms && copied.value.raw == 0xA7,
          "absent after success preserves prior source and timestamp");
    obligation(reader, 0);
    response = request(reader, bus, 1);
    bus.receive_frame(response | (1u<<15), {0x1F});
    out = outcome(reader, 1, RmiOutcomeStatus::ERROR);
    check(out.result.origin == RmiOutcomeOrigin::REMOTE && out.result.error_code == 0x1F &&
          reader.copy_reported(source(1), copied) && copied.commit_id == first.commit_id,
          "ordinary remote error remains outcome, not source");

    // Four completed requests retain the shared per-peer sequence cooldown.
    // Wait normally before the next explicit attempt; do not bypass admission.
    esphome::delay(1100);
    reader.loop();
    response = request(reader, bus, 1);
    const auto second_response = request(reader, bus, 2);
    const auto sent = bus.sent.size();
    check(!reader.request(source(3), RmiGetType::ACTUAL) && bus.sent.size() == sent,
          "shared read concurrency backpressure adds no TX");
    check(!reader.request(source(1), RmiGetType::ACTUAL), "duplicate pending request denied");
    auto at = esphome::millis();
    bus.receive_frame(second_response, {0xFE});
    const auto second = sample(reader, 2, 0xFE, second_response, at, esphome::millis());
    check(!reader.copy_for_serve(1, second.commit_id, copied), "cache without expose never serves");
    at = esphome::millis();
    bus.receive_frame(response, {0x00});
    const auto next = sample(reader, 1, 0, response, at, esphome::millis());
    check(next.commit_id > first.commit_id && reader.copy_reported(source(2), copied) &&
          copied.value.raw == 0xFE, "explicit subsequent success accepts real zero and keeps peer identity");
    outcome(reader, 1, RmiOutcomeStatus::OK);
    obligation(reader, 0);

    response = request(reader, bus, 3);
    bus.receive_frame(response, {0x81});
    outcome(reader, 3, RmiOutcomeStatus::OK);
    check(!reader.copy_reported(source(3), copied) && !reader.copy_for_serve(2, next.commit_id, copied),
          "uncached successful transaction has outcome but no persistent sample or serving");
    request(reader, bus, 1);
    check(reader.cancel(0), "ordinary cancellation accepted");
    outcome(reader, 1, RmiOutcomeStatus::CANCELLED);
    check(reader.copy_reported(source(1), copied) && copied.commit_id == next.commit_id,
          "cancel never overwrites retained success");
    request(reader, bus, 2);
    esphome::delay(1100);
    reader.loop();
    outcome(reader, 2, RmiOutcomeStatus::TIMEOUT);
    check(reader.copy_reported(source(2), copied) && copied.commit_id == second.commit_id,
          "timeout never overwrites retained success");
    const auto terminal_sent = bus.sent.size();
    reader.loop();
    for (uint16_t i=0; i<3; ++i) obligation(reader, i);
    check(bus.sent.size() == terminal_sent && bus.requests.empty(), "no automatic retries/probes/confirmation or PDO traffic");
}
}  // namespace log_get_test
