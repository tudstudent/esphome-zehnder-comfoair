#pragma once
#include "esphome/components/test_canbus/test_canbus.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"

#include <array>
#include <cstring>
#include <vector>

namespace grouped_read_test {
using namespace zehnder_comfoair_q;

inline constexpr std::array<uint8_t, 10> kRequestVector{{
    0x02, 0x02, 0x01, 0x01, 0x11, 0x14, 0x1A, 0x01, 0x11, 0x04}};
inline constexpr const char *kMaxFirst = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcde";
inline constexpr const char *kMaxSecond = "0123456789012345678901234567890";

inline std::vector<uint8_t> text_pair(const char *first, const char *second) {
    std::vector<uint8_t> payload;
    for (const char *p = first; *p; ++p) payload.push_back(uint8_t(*p));
    payload.push_back(0);
    for (const char *p = second; *p; ++p) payload.push_back(uint8_t(*p));
    payload.push_back(0);
    return payload;
}

template<typename Bus>
uint32_t request_pair(ZehnderComfoAirRead *readcore, Bus &bus, uint16_t group_index) {
    using esphome::test_canbus::check;
    const auto before = bus.sent.size();
    check(readcore->request(group_index), "explicit pair multi_get request by group index");
    check(bus.sent.size() == before + 2,
          "ten-byte pair request is split into two normal transport fragments");
    const auto &first = bus.sent[before];
    const auto &second = bus.sent[before + 1];
    check(first.can_data_length_code == 8 && first.data[0] == 0x00 &&
          first.data[1] == 0x02 && first.data[2] == 0x02 &&
          first.data[3] == 0x01 && first.data[4] == 0x01 &&
          first.data[5] == 0x11 && first.data[6] == 0x14 &&
          first.data[7] == 0x1A,
          "first pair request fragment carries index0 and the first seven payload bytes");
    check(second.can_data_length_code == 4 && second.data[0] == 0x81 &&
          second.data[1] == 0x01 && second.data[2] == 0x11 &&
          second.data[3] == 0x04,
          "second pair request fragment is final/index1 with the remaining three bytes");
    std::array<uint8_t, 10> assembled{};
    for (std::size_t i = 0; i < 7; ++i) assembled[i] = first.data[i + 1];
    for (std::size_t i = 0; i < 3; ++i) assembled[7 + i] = second.data[i + 1];
    check(assembled == kRequestVector,
          "assembled request is the independent 02 02 01 01 11 14 1A 01 11 04 vector");
    check(first.use_extended_id && second.use_extended_id &&
          !first.remote_transmission_request && !second.remote_transmission_request,
          "pair request fragments are extended data frames, not RTR");
    return make_rmi_response_expectation(first.can_id);
}

inline void check_text(const ZehnderComfoAirRead::Sample &sample,
                       const ReadSource &source, const char *text,
                       uint32_t can_id, uint32_t before, uint32_t after,
                       const char *label) {
    using esphome::test_canbus::check;
    const std::size_t length = std::strlen(text);
    check(sample.source == source &&
          sample.representation == Representation::TEXT &&
          sample.text_length == length && sample.length == length + 1 &&
          sample.encoded[length] == 0 && sample.commit_id != 0 &&
          sample.can_id == can_id &&
          uint32_t(sample.received_ms - before) <= uint32_t(after - before),
          label);
    for (std::size_t i = 0; i < length; ++i)
        check(sample.encoded[i] == uint8_t(text[i]), "exact returned text byte");
}

template<typename Bus>
void reply_pair(ZehnderComfoAirRead *readcore, Bus &bus, uint16_t group_index,
                uint32_t response_id, const char *first, const char *second,
                const char *label) {
    using esphome::test_canbus::check;
    const auto payload = text_pair(first, second);
    const auto before = millis();
    if (payload.size() <= 8) {
        bus.receive_frame(response_id, payload);
    } else {
        const uint32_t multi_id = response_id | (1u << 14);
        std::size_t offset = 0;
        uint8_t index = 0;
        while (offset < payload.size()) {
            const std::size_t chunk = payload.size() - offset > 7 ? 7 : payload.size() - offset;
            const bool final = offset + chunk == payload.size();
            std::vector<uint8_t> frame;
            frame.push_back(uint8_t(index | (final ? 0x80 : 0)));
            frame.insert(frame.end(), payload.begin() + offset, payload.begin() + offset + chunk);
            bus.receive_frame(multi_id, frame);
            offset += chunk;
            ++index;
        }
    }
    const auto after = millis();
    const uint32_t expected_can_id = payload.size() <= 8 ? response_id : (response_id | (1u << 14));
    ZehnderComfoAirRead::Sample first_sample, second_sample;
    check(readcore->copy_reported({1, 1, 1, 20}, first_sample),
          "first pair member is stored exactly");
    check(readcore->copy_reported({1, 26, 1, 4}, second_sample),
          "second pair member is stored exactly");
    check_text(first_sample, {1, 1, 1, 20}, first, expected_can_id, before, after,
               label);
    check_text(second_sample, {1, 26, 1, 4}, second, expected_can_id, before, after,
               label);
    RmiOutcome outcome;
    check(readcore->copy_outcome(group_index, outcome) &&
          outcome.status == RmiOutcomeStatus::OK,
          "one whole group outcome is OK");
}

inline void pair_absent(ZehnderComfoAirRead *readcore) {
    using esphome::test_canbus::check;
    ZehnderComfoAirRead::Sample sample;
    check(!readcore->copy_reported({1, 1, 1, 20}, sample) &&
          !readcore->copy_reported({1, 26, 1, 4}, sample),
          "both pair members are absent before the explicit request");
}

inline void copied_isolation(ZehnderComfoAirRead *readcore,
                             const char *first, const char *second) {
    using esphome::test_canbus::check;
    ZehnderComfoAirRead::Sample a, b, again;
    check(readcore->copy_reported({1, 1, 1, 20}, a) &&
          readcore->copy_reported({1, 26, 1, 4}, b),
          "independent copies for both pair members");
    check(a.source != b.source && a.encoded[0] == uint8_t(first[0]) &&
          b.encoded[0] == uint8_t(second[0]),
          "pair copies retain distinct source identities and exact leading bytes");
    a.encoded[0] = 'X';
    a.text_length = 0;
    check(readcore->copy_reported({1, 1, 1, 20}, again) &&
          again.encoded[0] == uint8_t(first[0]) &&
          again.text_length == std::strlen(first),
          "mutating a copied value cannot alter the stored pair sample");
}

template<typename Bus>
void pair_only(ZehnderComfoAirRead *readcore, Bus &bus) {
    using esphome::test_canbus::check;
    pair_absent(readcore);
    check(bus.sent.empty() && bus.requests.empty(),
          "pair-only setup has no production boot/poll traffic");

    uint32_t response = request_pair(readcore, bus, 0);
    reply_pair(readcore, bus, 0, response, "Alpha", "Beta", "distinct string pair");

    response = request_pair(readcore, bus, 0);
    reply_pair(readcore, bus, 0, response, "", "Node", "empty first pair member");

    response = request_pair(readcore, bus, 0);
    reply_pair(readcore, bus, 0, response, kMaxFirst, kMaxSecond,
               "maximum local 31-character pair members");

    copied_isolation(readcore, kMaxFirst, kMaxSecond);
    const auto sent_before_copy = bus.sent.size();
    ZehnderComfoAirRead::Sample sample;
    readcore->copy_reported({1, 1, 1, 20}, sample);
    readcore->copy_reported({1, 26, 1, 4}, sample);
    check(bus.sent.size() == sent_before_copy && bus.requests.empty(),
          "pair copies and whole-group access emit no TX or PDO request");
}
}  // namespace grouped_read_test
