#pragma once
#include "esphome/components/test_canbus/test_canbus.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"

#include <array>
#include <cstdint>
#include <vector>

namespace error_bitmap_test {
using namespace zehnder_comfoair_q;

inline uint64_t expected_word(std::size_t word) {
    uint64_t value = 0;
    for (std::size_t i = 0; i < 8; ++i)
        value |= uint64_t(uint8_t(word * 8 + i + 1)) << (8 * i);
    return value;
}

inline std::array<uint8_t, 32> payload() {
    std::array<uint8_t, 32> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(i + 1);
    return bytes;
}

inline std::array<uint8_t, 32> high_bit_payload() {
    auto bytes = payload();
    for (std::size_t i = 24; i < 32; ++i) bytes[i] = 0xFF;
    return bytes;
}

inline std::array<uint64_t, 4> standard_words() {
    return {expected_word(0), expected_word(1), expected_word(2), expected_word(3)};
}

inline std::array<uint64_t, 4> high_bit_words() {
    return {expected_word(0), expected_word(1), expected_word(2), UINT64_MAX};
}

inline std::array<uint64_t, 4> zero_words() { return {0, 0, 0, 0}; }

template<typename Bus>
uint32_t request(ZehnderComfoAirRead *reader, Bus &bus, const ErrorBitmapTarget &target,
                 const char *label) {
    using esphome::test_canbus::check;
    const auto before = bus.sent.size();
    check(reader->request_error_bitmap(target), label);
    check(bus.sent.size() == before + 1, "one unfragmented three-byte bitmap request frame");
    const auto &frame = bus.sent.back();
    check(frame.can_data_length_code == 3 && frame.data[0] == 0x80 && frame.data[1] == 0x03 &&
          frame.data[2] == 0x01 && frame.use_extended_id && !frame.remote_transmission_request,
          "exact 80 03 01 request is a normal extended data frame, not RTR");
    return make_rmi_response_expectation(frame.can_id);
}

template<typename Bus>
void reply(Bus &bus, uint32_t response_id, const std::array<uint8_t, 32> &bytes) {
    const uint32_t multi_id = response_id | (1u << 14);
    std::size_t offset = 0;
    uint8_t index = 0;
    while (offset < bytes.size()) {
        const std::size_t chunk = bytes.size() - offset > 7 ? 7 : bytes.size() - offset;
        const bool final = offset + chunk == bytes.size();
        std::vector<uint8_t> frame;
        frame.push_back(uint8_t(index | (final ? 0x80 : 0)));
        frame.insert(frame.end(), bytes.begin() + offset, bytes.begin() + offset + chunk);
        bus.receive_frame(multi_id, frame);
        offset += chunk;
        ++index;
    }
}

template<typename Bus>
void reply_error(Bus &bus, uint32_t response_id, uint8_t code) {
    bus.receive_frame(response_id | (1u << 15), {code});
}

inline void check_custom_sample(const ZehnderComfoAirRead::Bitmap &sample, uint8_t peer,
                                uint32_t can_id, uint32_t before, uint32_t after,
                                const std::array<uint8_t, 32> &bytes,
                                const std::array<uint64_t, 4> &words, const char *label) {
    using esphome::test_canbus::check;
    check(sample.target == ErrorBitmapTarget{peer} && sample.present && sample.length == 32 &&
          sample.commit_id != 0 && sample.can_id == can_id &&
          uint32_t(sample.received_ms - before) <= uint32_t(after - before), label);
    for (std::size_t word = 0; word < 4; ++word)
        check(sample.words[word].raw == words[word] && !sample.words[word].is_signed,
              "exact little-endian UINT64 bitmap word");
    for (std::size_t i = 0; i < bytes.size(); ++i)
        check(sample.encoded[i] == bytes[i], "exact 32 retained bitmap bytes");
}

inline void check_sample(const ZehnderComfoAirRead::Bitmap &sample, uint8_t peer, uint32_t can_id,
                         uint32_t before, uint32_t after, const char *label) {
    check_custom_sample(sample, peer, can_id, before, after, payload(), standard_words(), label);
}
}  // namespace error_bitmap_test
