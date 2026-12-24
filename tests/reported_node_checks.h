#pragma once
#include "esphome/components/test_canbus/test_canbus.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"

namespace node_coverage_test {
using namespace zehnder_comfoair_q;

inline void absent(ZehnderComfoAirRead *readcore) {
    ZehnderComfoAirRead::Sample sample;
    esphome::test_canbus::check(
        !readcore->copy_reported({1, 1, 1, 1}, sample) &&
        !readcore->copy_reported({1, 1, 1, 2}, sample) &&
        !readcore->copy_reported({1, 1, 1, 3}, sample) &&
        !readcore->copy_reported({1, 1, 1, 4}, sample) &&
        !readcore->copy_reported({1, 1, 1, 5}, sample) &&
        !readcore->copy_reported({1, 1, 1, 20}, sample),
        "all NODE sources are absent before an explicit read");
}

template<typename Bus>
void numeric(ZehnderComfoAirRead *readcore, Bus &bus, uint8_t property,
             uint8_t value, const char *label) {
    using esphome::test_canbus::check;
    const auto sent_before = bus.sent.size();
    check(readcore->request({1, 1, 1, property}, RmiGetType::ACTUAL), label);
    check(bus.sent.size() == sent_before + 1 &&
          bus.sent.back().can_data_length_code == 5 &&
          bus.sent.back().data[0] == 1 && bus.sent.back().data[1] == 1 &&
          bus.sent.back().data[2] == 1 && bus.sent.back().data[3] == 0x10 &&
          bus.sent.back().data[4] == property,
          "single GET bytes use the established ACTUAL opcode/unit/subunit/property");
    const uint32_t response_id = make_rmi_response_expectation(bus.sent.back().can_id);
    const auto before = millis();
    bus.receive_frame(response_id, {value});
    const auto after = millis();
    ZehnderComfoAirRead::Sample sample;
    check(readcore->copy_reported({1, 1, 1, property}, sample) &&
          sample.source == ReadSource{1, 1, 1, property} &&
          sample.representation == Representation::UINT8 &&
          !sample.value.is_signed && sample.value.raw == value &&
          sample.length == 1 && sample.encoded[0] == value &&
          sample.can_id == response_id && sample.commit_id != 0 &&
          uint32_t(sample.received_ms - before) <= uint32_t(after - before),
          "exact entity-free UINT8 source value/bytes/source identity/time");
}

template<typename Bus>
void text(ZehnderComfoAirRead *readcore, Bus &bus) {
    using esphome::test_canbus::check;
    const auto sent_before = bus.sent.size();
    check(readcore->request({1, 1, 1, 4}, RmiGetType::ACTUAL),
          "explicit NODE property 4 TEXT GET");
    check(bus.sent.size() == sent_before + 1 &&
          bus.sent.back().can_data_length_code == 5 &&
          bus.sent.back().data[0] == 1 && bus.sent.back().data[1] == 1 &&
          bus.sent.back().data[2] == 1 && bus.sent.back().data[3] == 0x10 &&
          bus.sent.back().data[4] == 4,
          "TEXT GET uses the established single ACTUAL opcode/property");
    const uint32_t text_id = make_rmi_response_expectation(bus.sent.back().can_id) | (1u << 14);
    bus.receive_frame(text_id, {0, 'n', 'o', 'd', 'e', ' ', 't', 'e'});
    ZehnderComfoAirRead::Sample sample;
    check(!readcore->copy_reported({1, 1, 1, 4}, sample),
          "a normal partial TEXT fragment does not become a reported sample");
    bus.receive_frame(text_id, {0x81, 'x', 't', 0});
    check(readcore->copy_reported({1, 1, 1, 4}, sample) &&
          sample.source == ReadSource{1, 1, 1, 4} &&
          sample.representation == Representation::TEXT &&
          sample.text_length == 9 && sample.length == 10 &&
          sample.encoded[0] == 'n' && sample.encoded[1] == 'o' &&
          sample.encoded[2] == 'd' && sample.encoded[3] == 'e' &&
          sample.encoded[4] == ' ' && sample.encoded[5] == 't' &&
          sample.encoded[6] == 'e' && sample.encoded[7] == 'x' &&
          sample.encoded[8] == 't' && sample.encoded[9] == 0 &&
          sample.commit_id != 0,
          "normal fragmented TEXT within the caller-local 32-byte NUL-inclusive budget");
}

template<typename Bus>
void text_20_empty(ZehnderComfoAirRead *readcore, Bus &bus) {
    using esphome::test_canbus::check;
    const auto sent_before = bus.sent.size();
    check(readcore->request({1, 1, 1, 20}, RmiGetType::ACTUAL),
          "explicit NODE property 20 GET (NUL-only empty TEXT)");
    check(bus.sent.size() == sent_before + 1 &&
          bus.sent.back().can_data_length_code == 5 &&
          bus.sent.back().data[0] == 1 && bus.sent.back().data[1] == 1 &&
          bus.sent.back().data[2] == 1 && bus.sent.back().data[3] == 0x10 &&
          bus.sent.back().data[4] == 20,
          "NODE14 GET uses the established single ACTUAL opcode/property");
    const uint32_t response_id = make_rmi_response_expectation(bus.sent.back().can_id);
    const auto before = millis();
    bus.receive_frame(response_id, {0});
    const auto after = millis();
    ZehnderComfoAirRead::Sample sample;
    check(readcore->copy_reported({1, 1, 1, 20}, sample) &&
          sample.source == ReadSource{1, 1, 1, 20} &&
          sample.representation == Representation::TEXT &&
          sample.text_length == 0 && sample.length == 1 &&
          sample.encoded[0] == 0 && sample.commit_id != 0 &&
          sample.can_id == response_id &&
          uint32_t(sample.received_ms - before) <= uint32_t(after - before),
          "NUL-only empty GET is valid bounded TEXT with exact identity/time");
}

template<typename Bus>
void text_20_bounded(ZehnderComfoAirRead *readcore, Bus &bus) {
    using esphome::test_canbus::check;
    const auto sent_before = bus.sent.size();
    check(readcore->request({1, 1, 1, 20}, RmiGetType::ACTUAL),
          "explicit NODE property 20 nonempty bounded TEXT GET");
    check(bus.sent.size() == sent_before + 1 &&
          bus.sent.back().can_data_length_code == 5 &&
          bus.sent.back().data[0] == 1 && bus.sent.back().data[1] == 1 &&
          bus.sent.back().data[2] == 1 && bus.sent.back().data[3] == 0x10 &&
          bus.sent.back().data[4] == 20,
          "NODE14 GET keeps its single ACTUAL property identity");
    const uint32_t text_id = make_rmi_response_expectation(bus.sent.back().can_id) | (1u << 14);
    const auto before = millis();
    bus.receive_frame(text_id, {0x00, 'A', 'B', 'C', 'D', 'E', 'F', 'G'});
    bus.receive_frame(text_id, {0x01, 'H', 'I', 'J', 'K', 'L', 'M', 'N'});
    bus.receive_frame(text_id, {0x02, 'O', 'P', 'Q', 'R', 'S', 'T', 'U'});
    bus.receive_frame(text_id, {0x03, 'V', 'W', 'X', 'Y', 'Z', 'a', 'b'});
    bus.receive_frame(text_id, {0x84, 'c', 'd', 'e', 0});
    const auto after = millis();
    ZehnderComfoAirRead::Sample sample;
    check(readcore->copy_reported({1, 1, 1, 20}, sample) &&
          sample.source == ReadSource{1, 1, 1, 20} &&
          sample.representation == Representation::TEXT &&
          sample.text_length == 31 && sample.length == 32 &&
          sample.encoded[0] == 'A' && sample.encoded[1] == 'B' &&
          sample.encoded[29] == 'd' && sample.encoded[30] == 'e' &&
          sample.encoded[31] == 0 && sample.commit_id != 0 &&
          sample.can_id == text_id &&
          uint32_t(sample.received_ms - before) <= uint32_t(after - before),
          "nonempty normal TEXT is retained exactly with identity/time at the local 32-byte budget");
}

template<typename Bus>
void text_20_over_budget(ZehnderComfoAirRead *readcore, Bus &bus) {
    using esphome::test_canbus::check;
    ZehnderComfoAirRead::Sample before, after;
    check(readcore->copy_reported({1, 1, 1, 20}, before),
          "prior bounded NODE14 sample exists before the over-budget reply");
    const uint64_t prior_commit = before.commit_id;
    const auto sent_before = bus.sent.size();
    check(readcore->request({1, 1, 1, 20}, RmiGetType::ACTUAL),
          "explicit NODE property 20 over-budget response request");
    check(bus.sent.size() == sent_before + 1,
          "over-budget test sends only its explicit single GET");
    const uint32_t text_id = make_rmi_response_expectation(bus.sent.back().can_id) | (1u << 14);
    bus.receive_frame(text_id, {0x00, 'A', 'B', 'C', 'D', 'E', 'F', 'G'});
    bus.receive_frame(text_id, {0x01, 'H', 'I', 'J', 'K', 'L', 'M', 'N'});
    bus.receive_frame(text_id, {0x02, 'O', 'P', 'Q', 'R', 'S', 'T', 'U'});
    bus.receive_frame(text_id, {0x03, 'V', 'W', 'X', 'Y', 'Z', 'a', 'b'});
    bus.receive_frame(text_id, {0x84, 'c', 'd', 'e', 'f', 0});
    RmiOutcome outcome;
    check(readcore->copy_outcome({1, 1, 1, 20}, RmiGetType::ACTUAL, outcome) &&
          outcome.status != RmiOutcomeStatus::OK,
          "host rejects an over-budget TEXT result rather than truncating it");
    check(readcore->copy_reported({1, 1, 1, 20}, after) &&
          after.commit_id == prior_commit &&
          after.text_length == before.text_length &&
          after.length == before.length &&
          after.encoded[31] == 0,
          "over-budget reply leaves the prior exact reported sample unchanged");
}

template<typename Bus>
void final_checks(ZehnderComfoAirRead *readcore, Bus &bus) {
    using esphome::test_canbus::check;
    ZehnderComfoAirRead::Sample sample, first, second;
    check(readcore->copy_reported({1, 1, 1, 1}, sample) && sample.value.raw == 0,
          "a received numeric zero is real data, not absence");
    check(!readcore->copy_reported({1, 1, 1, 1}, first) || first.value.raw == 0,
          "zero and absence remain distinguishable through the copy API");
    check(readcore->copy_reported({1, 1, 1, 1}, first) &&
          readcore->copy_reported({1, 1, 1, 2}, second) &&
          first.source == ReadSource{1, 1, 1, 1} && first.value.raw == 0 &&
          second.source == ReadSource{1, 1, 1, 2} && second.value.raw == 255,
          "copied numeric sources retain their own exact values");
    first.value.raw = 123;
    check(readcore->copy_reported({1, 1, 1, 1}, sample) && sample.value.raw == 0,
          "copy_reported returns a value copy, never a mutable store alias");
    check(readcore->copy_reported({1, 1, 1, 3}, sample) && sample.value.raw == 1 &&
          readcore->copy_reported({1, 1, 1, 5}, sample) && sample.value.raw == 254,
          "boundary-adjacent numeric sources remain isolated and unchanged");
    check(readcore->copy_reported({1, 1, 1, 4}, sample) &&
          sample.representation == Representation::TEXT &&
          sample.text_length == 9 && sample.length == 10 &&
          sample.encoded[0] == 'n' && sample.encoded[9] == 0,
          "existing property-4 TEXT sample remains independent");
    check(readcore->copy_reported({1, 1, 1, 20}, sample) &&
          sample.representation == Representation::TEXT &&
          sample.text_length == 31 && sample.length == 32 &&
          sample.encoded[0] == 'A' && sample.encoded[30] == 'e' &&
          sample.encoded[31] == 0,
          "NODE14 nonempty bounded sample survives the over-budget attempt");
    const auto sent_before_copy = bus.sent.size();
    readcore->copy_reported({1, 1, 1, 1}, sample);
    readcore->copy_reported({1, 1, 1, 4}, sample);
    readcore->copy_reported({1, 1, 1, 20}, sample);
    check(bus.sent.size() == sent_before_copy && bus.requests.empty(),
          "entity-free copies do not transmit or create PDO requests");
}
}  // namespace node_coverage_test
