// Pure fixed encoder / one decoder / common engine start-completion checks for
// the established Q op80 error bitmap read. No host bus or entity.
#include "components/zehnder_comfoair_rmi/rmi_engine.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>

using namespace zehnder_comfoair_q;

static void feed_fragments(RmiEngine<1, 1, 32, 1> &engine, uint32_t response_id,
                           const uint8_t *bytes, std::size_t length, uint32_t now) {
    std::size_t offset = 0;
    uint8_t index = 0;
    while (offset < length) {
        const std::size_t chunk = length - offset > 7 ? 7 : length - offset;
        const bool final = offset + chunk == length;
        std::array<uint8_t, 8> frame{};
        frame[0] = uint8_t(index | (final ? 0x80 : 0));
        for (std::size_t i = 0; i < chunk; ++i) frame[1 + i] = bytes[offset + i];
        engine.feed(response_id, true, false, frame.data(), chunk + 1, now);
        offset += chunk;
        ++index;
    }
}

int main() {
    uint8_t request[8] = {};
    std::size_t request_length = 0;
    assert(encode_rmi_error_bitmap(RmiErrorBitmapRequest{}, request, sizeof(request), request_length) ==
           RmiCodecStatus::OK);
    assert(request_length == 3 && request[0] == 0x80 && request[1] == 0x03 && request[2] == 0x01);
    assert(encode_rmi_error_bitmap({3, 2}, request, sizeof(request), request_length) ==
           RmiCodecStatus::INVALID);
    assert(encode_rmi_error_bitmap({1, 1}, request, sizeof(request), request_length) ==
           RmiCodecStatus::INVALID);
    assert(encode_rmi_error_bitmap(RmiErrorBitmapRequest{}, request, 2, request_length) ==
           RmiCodecStatus::TOO_LARGE);

    uint8_t bytes[32] = {};
    for (std::size_t i = 0; i < sizeof(bytes); ++i) bytes[i] = uint8_t(i + 1);
    RmiErrorBitmapReply reply;
    assert(decode_rmi_error_bitmap_reply(bytes, sizeof(bytes), reply) == RmiCodecStatus::OK);
    assert(reply.length == 32);
    for (std::size_t word = 0; word < 4; ++word) {
        uint64_t expected = 0;
        for (std::size_t i = 0; i < 8; ++i)
            expected |= uint64_t(uint8_t(word * 8 + i + 1)) << (8 * i);
        assert(reply.words[word].raw == expected && !reply.words[word].is_signed);
    }
    for (std::size_t i = 0; i < sizeof(bytes); ++i) assert(reply.encoded[i] == bytes[i]);
    assert(decode_rmi_error_bitmap_reply(bytes, 31, reply) == RmiCodecStatus::INVALID);
    assert(decode_rmi_error_bitmap_reply(bytes, 33, reply) == RmiCodecStatus::INVALID);
    assert(decode_rmi_error_bitmap_reply(nullptr, 32, reply) == RmiCodecStatus::INVALID);

    RmiEngine<1, 1, 32, 1> engine;
    RmiOutbound outbound;
    assert(engine.start_error_bitmap(1, RmiErrorBitmapRequest{}, 1, 0, outbound) ==
           RmiStartResult::STARTED);
    assert(outbound.count == 1 && outbound.frames[0].length == 3 &&
           outbound.frames[0].data[0] == 0x80 && outbound.frames[0].data[1] == 0x03 &&
           outbound.frames[0].data[2] == 0x01);
    const uint32_t response = make_rmi_response_expectation(outbound.frames[0].can_id) | (1u << 14);
    feed_fragments(engine, response, bytes, sizeof(bytes), 1);
    RmiOutcome outcome;
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK &&
           outcome.origin == RmiOutcomeOrigin::REMOTE &&
           outcome.kind == RmiRequestKind::ERROR_BITMAP);
    std::size_t count = 0;
    const auto *values = engine.completed_values(outcome.session_index, count);
    assert(values != nullptr && count == 4);
    for (std::size_t word = 0; word < 4; ++word) {
        assert(values[word].representation == Representation::UINT64 &&
               values[word].encoded_offset == word * 8 && values[word].encoded_length == 8 &&
               values[word].text_length == 0);
    }
    std::size_t payload_length = 0;
    const auto *payload = engine.completed_payload(outcome.session_index, payload_length);
    assert(payload != nullptr && payload_length == 32);
    for (std::size_t i = 0; i < 32; ++i) assert(payload[i] == bytes[i]);
    engine.release(outcome.session_index);

    // Rejected widths are proven by the pure decoder/store shape checks above and
    // beside this fixture. This valid engine round-trip never feeds a malformed
    // frame; that workflow remains out of scope.

    // 80 03 01 is fixed: unit/subunit overrides are invalid requests.
    assert(engine.start_error_bitmap(1, RmiErrorBitmapRequest{3, 2}, 5, 8, outbound) ==
           RmiStartResult::INVALID_REQUEST);
    // Reply capacity below the required 32 bytes is not an admissible binding.
    RmiEngine<1, 1, 16, 1> small_engine;
    assert(small_engine.start_error_bitmap(1, RmiErrorBitmapRequest{}, 6, 9, outbound) ==
           RmiStartResult::INVALID_BINDING);

    std::puts("PASS: fixed op80 encoder, one 32-byte decoder and one valid engine round-trip");
    return 0;
}
