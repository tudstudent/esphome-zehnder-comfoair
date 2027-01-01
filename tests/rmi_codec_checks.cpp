// Pure host checks for the shared RMI wire codecs.
//
// Compiled with a plain host compiler and no ESPHome headers. Every expectation
// is a literal wire value; no second encoder or decoder derives the oracle.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <vector>

#include "rmi_codec.h"

using zehnder_comfoair_q::RmiCodecStatus;
using zehnder_comfoair_q::RmiGetReply;
using zehnder_comfoair_q::RmiGetRequest;
using zehnder_comfoair_q::RmiGetType;
using zehnder_comfoair_q::RmiIdentifier;
using zehnder_comfoair_q::RmiMultiGetBinding;
using zehnder_comfoair_q::RmiMultiGetBindingItem;
using zehnder_comfoair_q::RmiMultiGetItemResult;
using zehnder_comfoair_q::RmiMultiGetResult;
using zehnder_comfoair_q::RmiWireError;
using zehnder_comfoair_q::RmiWireErrorStatus;
using zehnder_comfoair_q::Representation;
using zehnder_comfoair_q::RepresentationValue;
using zehnder_comfoair_q::decode_rmi_get;
using zehnder_comfoair_q::decode_rmi_get_reply;
using zehnder_comfoair_q::decode_rmi_multi_get_reply;
using zehnder_comfoair_q::decode_rmi_wire_error;
using zehnder_comfoair_q::encode_rmi_get;
using zehnder_comfoair_q::encode_rmi_multi_get;
using zehnder_comfoair_q::make_rmi_identifier;
using zehnder_comfoair_q::parse_rmi_identifier;
using zehnder_comfoair_q::rmi_get_type_valid;
using zehnder_comfoair_q::rmi_identifier_fields_valid;

namespace {

int failures = 0;

void check(bool condition, const char *contract) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", contract);
        ++failures;
    }
}

constexpr uint64_t SENTINEL_RAW = 0xdeadbeefcafef00dULL;
const uint8_t SENTINEL_BYTE = 0x5a;

RepresentationValue sentinel_value() {
    RepresentationValue value;
    value.representation = Representation::INT64;
    value.numeric.raw = SENTINEL_RAW;
    value.numeric.is_signed = true;
    value.encoded = &SENTINEL_BYTE;
    value.encoded_length = 17;
    value.text_length = 9;
    return value;
}

bool same_sentinel(const RepresentationValue &value) {
    return value.representation == Representation::INT64 && value.numeric.raw == SENTINEL_RAW &&
           value.numeric.is_signed && value.encoded == &SENTINEL_BYTE && value.encoded_length == 17 &&
           value.text_length == 9;
}

bool absent_value(const RepresentationValue &value) {
    return value.representation == Representation::UNKNOWN && value.numeric.raw == 0 &&
           !value.numeric.is_signed && value.encoded == nullptr && value.encoded_length == 0 &&
           value.text_length == 0;
}

RmiGetReply sentinel_reply() {
    RmiGetReply reply;
    reply.read_part = 0x70;
    reply.has_actual = true;
    reply.has_range = true;
    reply.has_step = true;
    reply.actual = sentinel_value();
    reply.minimum = sentinel_value();
    reply.maximum = sentinel_value();
    reply.step = sentinel_value();
    return reply;
}

bool same_sentinel(const RmiGetReply &reply) {
    return reply.read_part == 0x70 && reply.has_actual && reply.has_range && reply.has_step &&
           same_sentinel(reply.actual) && same_sentinel(reply.minimum) &&
           same_sentinel(reply.maximum) && same_sentinel(reply.step);
}

RmiGetRequest sentinel_request() {
    RmiGetRequest request;
    request.unit = 0xa5;
    request.subunit = 0x5a;
    request.type = 0x40;
    request.property = 0xee;
    return request;
}

bool same_sentinel(const RmiGetRequest &request) {
    return request.unit == 0xa5 && request.subunit == 0x5a && request.type == 0x40 &&
           request.property == 0xee;
}

std::vector<uint8_t> bytes(std::initializer_list<uint8_t> values) {
    return std::vector<uint8_t>(values);
}

}  // namespace

int main() {
    // Identifier layout, validation and exact bit composition.
    RmiIdentifier identifier;
    identifier.source = 0x2a;
    identifier.destination = 0x01;
    identifier.sequence = 1;
    identifier.counter = 0;
    identifier.request = true;
    identifier.multi = false;
    uint32_t can_id = 0;
    check(rmi_identifier_fields_valid(identifier) && make_rmi_identifier(identifier, can_id) &&
              can_id == 0x1f03006au,
          "command identifier literal matches legacy destination/source/sequence/request bits");
    RmiIdentifier parsed;
    check(parse_rmi_identifier(can_id, true, false, parsed) && parsed.source == 0x2a &&
              parsed.destination == 0x01 && parsed.sequence == 1 && parsed.counter == 0 &&
              parsed.request && !parsed.error && !parsed.multi,
          "identifier round-trips every wire field");
    check(!parse_rmi_identifier(can_id, false, false, parsed) &&
              !parse_rmi_identifier(can_id, true, true, parsed),
          "standard and RTR frames are not RMI identifiers");
    identifier.sequence = 2;
    identifier.multi = true;
    check(make_rmi_identifier(identifier, can_id) && can_id == 0x1f05406au,
          "fragmented command identifier literal sets multi and sequence bits");
    identifier.source = 0x3f;
    identifier.destination = 0x3f;
    identifier.sequence = 3;
    identifier.counter = 3;
    identifier.request = false;
    identifier.error = true;
    identifier.multi = true;
    check(make_rmi_identifier(identifier, can_id) && can_id == 0x1f06ffffu,
          "identifier accepts maximum fields and error/response bits");
    check(parse_rmi_identifier(can_id, true, false, parsed) && parsed.source == 0x3f &&
              parsed.destination == 0x3f && parsed.sequence == 3 && parsed.counter == 3 &&
              !parsed.request && parsed.error && parsed.multi,
          "identifier parses maximum fields and error/response bits");

    {
        RmiIdentifier invalid = identifier;
        uint32_t preserved = 0xdeadbeefu;
        invalid.source = 0x40;
        check(!rmi_identifier_fields_valid(invalid) && !make_rmi_identifier(invalid, preserved) &&
                  preserved == 0xdeadbeefu,
              "source above six bits is refused without masking or output modification");
        invalid = identifier;
        invalid.destination = 0x40;
        check(!make_rmi_identifier(invalid, preserved) && preserved == 0xdeadbeefu,
              "destination above six bits is refused without masking or output modification");
        invalid = identifier;
        invalid.sequence = 4;
        check(!make_rmi_identifier(invalid, preserved) && preserved == 0xdeadbeefu,
              "sequence above three is refused without masking or output modification");
        invalid = identifier;
        invalid.counter = 4;
        check(!make_rmi_identifier(invalid, preserved) && preserved == 0xdeadbeefu,
              "counter above three is refused without masking or output modification");
    }
    {
        RmiIdentifier preserved = parsed;
        check(!parse_rmi_identifier(0x1f080000u, true, false, preserved) &&
                  preserved.source == parsed.source && preserved.destination == parsed.destination &&
                  preserved.sequence == parsed.sequence && preserved.counter == parsed.counter &&
                  preserved.request == parsed.request && preserved.error == parsed.error &&
                  preserved.multi == parsed.multi,
              "identifier with a nonzero reserved bit is refused atomically");
        check(!parse_rmi_identifier(0x9f000000u, true, false, preserved),
              "normalized extended flag bit is not an RMI wire identifier");
    }

    // Wire error table: exactly the fourteen established wire codes.
    struct ErrorVector {
        uint8_t code;
        RmiWireError expected;
    };
    const ErrorVector errors[] = {
        {0x0B, RmiWireError::UNKNOWN_OPCODE},   {0x0C, RmiWireError::UNKNOWN_UNIT},
        {0x0D, RmiWireError::UNKNOWN_SUBUNIT},  {0x0E, RmiWireError::UNKNOWN_PROPERTY},
        {0x0F, RmiWireError::NO_RANGE},         {0x11, RmiWireError::UNIT_INDEX_UNAVAILABLE},
        {0x1E, RmiWireError::OUT_OF_RANGE},     {0x1F, RmiWireError::PERMISSION_DENIED},
        {0x20, RmiWireError::NOT_ACCESSIBLE},   {0x28, RmiWireError::REPLY_OVERFLOW},
        {0x29, RmiWireError::MALFORMED},        {0x34, RmiWireError::BUSY},
        {0x38, RmiWireError::FRAGMENT_INDEX},   {0x39, RmiWireError::NO_SESSION},
    };
    for (const auto &entry : errors) {
        RmiWireError decoded = RmiWireError::BUSY;
        check(decode_rmi_wire_error(entry.code, decoded) == RmiWireErrorStatus::OK &&
                  decoded == entry.expected && static_cast<uint8_t>(decoded) == entry.code,
              "established wire error code decodes to its literal code");
    }
    for (uint8_t unknown : {uint8_t(0x00), uint8_t(0x01), uint8_t(0x0A), uint8_t(0x10),
                            uint8_t(0x2D), uint8_t(0x35), uint8_t(0xFF)}) {
        RmiWireError decoded = RmiWireError::BUSY;
        check(decode_rmi_wire_error(unknown, decoded) == RmiWireErrorStatus::UNKNOWN_CODE &&
                  decoded == RmiWireError::BUSY,
              "unknown or client-internal byte is not converted into a wire error code");
    }
    check(static_cast<uint8_t>(RmiWireError::MALFORMED) == 0x29 &&
              static_cast<uint8_t>(RmiWireError::NO_SESSION) == 0x39,
          "wire error enum keeps literal numeric values");

    // GET request encoding/decoding and flags.
    RmiGetRequest get;
    get.unit = 0x1c;
    get.subunit = 1;
    get.property = 3;
    get.type = static_cast<uint8_t>(RmiGetType::ACTUAL);
    uint8_t buffer[300];
    std::size_t written = 99;
    check(encode_rmi_get(get, buffer, sizeof(buffer), written) == RmiCodecStatus::OK && written == 5 &&
              buffer[0] == 0x01 && buffer[1] == 0x1c && buffer[2] == 1 && buffer[3] == 0x10 &&
              buffer[4] == 3,
          "GET actual request encodes literal five-byte shape");
    get.type = 0x60;
    check(encode_rmi_get(get, buffer, 5, written) == RmiCodecStatus::OK && written == 5 &&
              buffer[3] == 0x60,
          "GET request keeps OR-able range+step flag formability");
    for (uint8_t flags : {uint8_t(0x10), uint8_t(0x20), uint8_t(0x40), uint8_t(0x30),
                          uint8_t(0x50), uint8_t(0x60), uint8_t(0x70)}) {
        check(rmi_get_type_valid(flags), "nonzero GET flag subset is formable");
    }
    for (uint8_t flags : {uint8_t(0), uint8_t(0x80), uint8_t(0x90), uint8_t(0x01),
                          uint8_t(0x11), uint8_t(0xFF)}) {
        check(!rmi_get_type_valid(flags), "non-flag GET type byte is rejected");
    }
    get.type = 0x90;
    for (std::size_t i = 0; i < 5; ++i)
        buffer[i] = 0xa5;
    check(encode_rmi_get(get, buffer, sizeof(buffer), written) == RmiCodecStatus::INVALID &&
              written == 0 && buffer[0] == 0xa5 && buffer[4] == 0xa5,
          "invalid GET flags fail without modifying output bytes");
    get.type = 0x10;
    check(encode_rmi_get(get, buffer, 4, written) == RmiCodecStatus::TOO_LARGE && written == 0 &&
              buffer[0] == 0xa5,
          "undersized GET output buffer fails without writing");
    check(encode_rmi_get(get, nullptr, 8, written) == RmiCodecStatus::INVALID && written == 0,
          "null GET output is invalid");

    {
        const std::vector<uint8_t> request = bytes({0x01, 0x1c, 0x01, 0x10, 0x03});
        RmiGetRequest decoded = sentinel_request();
        check(decode_rmi_get(request.data(), request.size(), decoded) == RmiCodecStatus::OK &&
                  decoded.unit == 0x1c && decoded.subunit == 1 && decoded.type == 0x10 &&
                  decoded.property == 3,
              "GET request decodes the exact established shape");
        const std::vector<uint8_t> trailing = bytes({0x01, 0x1c, 0x01, 0x10, 0x03, 0xaa});
        decoded = sentinel_request();
        check(decode_rmi_get(trailing.data(), trailing.size(), decoded) == RmiCodecStatus::OK &&
                  decoded.unit == 0x1c && decoded.type == 0x10 && decoded.property == 3,
              "GET decoder consumes the five-byte prefix; outer framing owns trailing frame bytes");
        const std::vector<uint8_t> short_payload = bytes({0x01, 0x1c, 0x01, 0x10});
        decoded = sentinel_request();
        check(decode_rmi_get(short_payload.data(), short_payload.size(), decoded) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel(decoded),
              "short GET request is rejected atomically");
        const std::vector<uint8_t> wrong_opcode = bytes({0x02, 0x1c, 0x01, 0x10, 0x03});
        decoded = sentinel_request();
        check(decode_rmi_get(wrong_opcode.data(), wrong_opcode.size(), decoded) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel(decoded),
              "non-GET opcode is rejected atomically");
        const std::vector<uint8_t> bad_flags = bytes({0x01, 0x1c, 0x01, 0x90, 0x03});
        decoded = sentinel_request();
        check(decode_rmi_get(bad_flags.data(), bad_flags.size(), decoded) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel(decoded),
              "GET request with non-flag type byte is rejected atomically");
        decoded = sentinel_request();
        check(decode_rmi_get(nullptr, 5, decoded) == RmiCodecStatus::INVALID && same_sentinel(decoded),
              "null GET request input is rejected atomically");
        std::vector<uint8_t> overlong(257, 0xaa);
        overlong[0] = 0x01;
        overlong[1] = 0x1c;
        overlong[2] = 0x01;
        overlong[3] = 0x10;
        overlong[4] = 0x03;
        decoded = sentinel_request();
        check(decode_rmi_get(overlong.data(), overlong.size(), decoded) == RmiCodecStatus::TOO_LARGE &&
                  same_sentinel(decoded),
              "GET request above the 256-byte assembly bound is refused");
    }

    // GET reply: independent Type-selected fields, presence, borrowed spans and failure atomicity.
    {
        const RmiGetReply default_reply;
        check(default_reply.read_part == 0 && !default_reply.has_actual && !default_reply.has_range &&
                  !default_reply.has_step && absent_value(default_reply.actual) &&
                  absent_value(default_reply.minimum) && absent_value(default_reply.maximum) &&
                  absent_value(default_reply.step),
              "default GET reply has no selected fields or received values");

        const std::vector<uint8_t> value = bytes({0xfe, 0xff});
        RmiGetRequest actual;
        actual.unit = 0x1c;
        actual.subunit = 1;
        actual.property = 3;
        actual.type = 0x10;
        RmiGetReply reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::UINT16, 0, value.data(), value.size(),
                                   reply) == RmiCodecStatus::OK &&
                  reply.read_part == 0x10 && reply.has_actual && !reply.has_range && !reply.has_step &&
                  reply.actual.numeric.raw == 65534 && !reply.actual.numeric.is_signed &&
                  reply.actual.encoded == value.data() && reply.actual.encoded_length == 2 &&
                  reply.actual.text_length == 0 && absent_value(reply.minimum) &&
                  absent_value(reply.maximum) && absent_value(reply.step),
              "GET actual uint16 reply decodes literal value, presence and borrowed bytes");
        const std::vector<uint8_t> trailing = bytes({0xfe, 0xff, 0x00});
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::UINT16, 0, trailing.data(), trailing.size(),
                                   reply) == RmiCodecStatus::INVALID &&
                  same_sentinel(reply),
              "GET actual reply rejects trailing bytes atomically");
        const std::vector<uint8_t> short_value = bytes({0xfe});
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::UINT16, 0, short_value.data(),
                                   short_value.size(), reply) == RmiCodecStatus::INVALID &&
                  same_sentinel(reply),
              "GET actual reply rejects a wrong fixed width atomically");

        const std::vector<uint8_t> text_value = bytes({'h', 'i', 0});
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::TEXT, 8, text_value.data(), text_value.size(),
                                   reply) == RmiCodecStatus::OK &&
                  reply.read_part == 0x10 && reply.has_actual && !reply.has_range && !reply.has_step &&
                  reply.actual.representation == Representation::TEXT &&
                  reply.actual.text_length == 2 && reply.actual.encoded_length == 3 &&
                  reply.actual.encoded == text_value.data() && absent_value(reply.minimum) &&
                  absent_value(reply.maximum) && absent_value(reply.step),
              "GET actual TEXT consumes NUL-inclusive bytes");
        const std::vector<uint8_t> text_trailing = bytes({'h', 0, 'x'});
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::TEXT, 8, text_trailing.data(),
                                   text_trailing.size(), reply) == RmiCodecStatus::INVALID &&
                  same_sentinel(reply),
              "GET actual TEXT rejects bytes after the terminating NUL as trailing body");
        const std::vector<uint8_t> empty_text = bytes({0});
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::TEXT, 1, empty_text.data(),
                                   empty_text.size(), reply) == RmiCodecStatus::OK &&
                  reply.actual.text_length == 0 && reply.actual.encoded_length == 1,
              "GET actual empty TEXT fits a NUL-inclusive capacity of one");
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::TEXT, 0, empty_text.data(),
                                   empty_text.size(), reply) == RmiCodecStatus::UNSUPPORTED &&
                  same_sentinel(reply),
              "GET actual TEXT without explicit capacity is unsupported");
        const std::vector<uint8_t> unterminated = bytes({'h', 'i'});
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::TEXT, 8, unterminated.data(),
                                   unterminated.size(), reply) == RmiCodecStatus::INVALID &&
                  same_sentinel(reply),
              "GET actual unterminated TEXT is invalid");
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual, Representation::TEXT, 1, text_value.data(),
                                   text_value.size(), reply) == RmiCodecStatus::INVALID &&
                  same_sentinel(reply),
              "GET actual over-budget TEXT is invalid");

        struct Uint8ReplyCase {
            uint8_t type;
            const uint8_t *body;
            std::size_t length;
            bool has_actual;
            bool has_range;
            bool has_step;
            uint8_t actual;
            uint8_t minimum;
            uint8_t maximum;
            uint8_t step;
        };
        const uint8_t body10[] = {1};
        const uint8_t body20[] = {0, 1};
        const uint8_t body30[] = {1, 0, 1};
        const uint8_t body40[] = {1};
        const uint8_t body50[] = {1, 1};
        const uint8_t body60[] = {0, 1, 1};
        const uint8_t body70[] = {1, 0, 1, 1};
        const Uint8ReplyCase cases[] = {
            {0x10, body10, sizeof(body10), true, false, false, 1, 0, 0, 0},
            {0x20, body20, sizeof(body20), false, true, false, 0, 0, 1, 0},
            {0x30, body30, sizeof(body30), true, true, false, 1, 0, 1, 0},
            {0x40, body40, sizeof(body40), false, false, true, 0, 0, 0, 1},
            {0x50, body50, sizeof(body50), true, false, true, 1, 0, 0, 1},
            {0x60, body60, sizeof(body60), false, true, true, 0, 0, 1, 1},
            {0x70, body70, sizeof(body70), true, true, true, 1, 0, 1, 1},
        };
        for (const auto &entry : cases) {
            RmiGetRequest request;
            request.unit = 29;
            request.subunit = 1;
            request.property = 8;
            request.type = entry.type;
            reply = sentinel_reply();
            check(decode_rmi_get_reply(request, Representation::UINT8, 0, entry.body, entry.length, reply) ==
                          RmiCodecStatus::OK &&
                      reply.read_part == entry.type && reply.has_actual == entry.has_actual &&
                      reply.has_range == entry.has_range && reply.has_step == entry.has_step,
                  "selector-1 GET reply selects literal Type fields and truthful presence");
            std::size_t field_offset = 0;
            auto check_field = [&](bool selected, const RepresentationValue &field, uint8_t expected) {
                if (selected) {
                    check(field.representation == Representation::UINT8 && field.numeric.raw == expected &&
                              !field.numeric.is_signed && field.encoded == entry.body + field_offset &&
                              field.encoded_length == 1 && field.text_length == 0,
                          "selected GET reply field matches literal value and borrowed span");
                    ++field_offset;
                } else {
                    check(absent_value(field), "unselected GET reply field stays absent default");
                }
            };
            check_field(entry.has_actual, reply.actual, entry.actual);
            check_field(entry.has_range, reply.minimum, entry.minimum);
            check_field(entry.has_range, reply.maximum, entry.maximum);
            check_field(entry.has_step, reply.step, entry.step);
            check(field_offset == entry.length, "GET reply consumes exactly selected field width");

            if (entry.type != 0x70) {
                const uint8_t unrequested_four[] = {1, 0, 1, 1};
                reply = sentinel_reply();
                check(decode_rmi_get_reply(request, Representation::UINT8, 0, unrequested_four,
                                           sizeof(unrequested_four), reply) == RmiCodecStatus::INVALID &&
                          same_sentinel(reply),
                      "GET reply rejects unrequested four-value body atomically");
            }
            std::vector<uint8_t> short_body(entry.body, entry.body + entry.length - 1);
            const uint8_t short_dummy = 0;
            const uint8_t *short_data = short_body.empty() ? &short_dummy : short_body.data();
            reply = sentinel_reply();
            check(decode_rmi_get_reply(request, Representation::UINT8, 0, short_data, short_body.size(),
                                       reply) == RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply rejects short selected-field body atomically");
            std::vector<uint8_t> trailing_body(entry.body, entry.body + entry.length);
            trailing_body.push_back(0xaa);
            reply = sentinel_reply();
            check(decode_rmi_get_reply(request, Representation::UINT8, 0, trailing_body.data(),
                                       trailing_body.size(), reply) == RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply rejects trailing byte after selected fields atomically");
        }

        // Equal-length reply bodies are distinguished by the correlated request Type.
        {
            RmiGetRequest actual_request = {29, 1, 8, 0x10};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual_request, Representation::UINT8, 0, body10,
                                       sizeof(body10), reply) == RmiCodecStatus::OK &&
                      reply.has_actual && !reply.has_range && !reply.has_step &&
                      reply.actual.numeric.raw == 1 && absent_value(reply.step),
                  "one-byte body with Type 0x10 selects actual, not step");
            RmiGetRequest step_request = {29, 1, 8, 0x40};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(step_request, Representation::UINT8, 0, body40,
                                       sizeof(body40), reply) == RmiCodecStatus::OK &&
                      !reply.has_actual && !reply.has_range && reply.has_step &&
                      reply.step.numeric.raw == 1 && absent_value(reply.actual),
                  "one-byte body with Type 0x40 selects step without manufacturing actual/range");

            const std::vector<uint8_t> two_bytes = bytes({0x0c, 0x02});
            RmiGetRequest range_request = {29, 1, 8, 0x20};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(range_request, Representation::UINT8, 0, two_bytes.data(),
                                       two_bytes.size(), reply) == RmiCodecStatus::OK &&
                      !reply.has_actual && reply.has_range && !reply.has_step &&
                      reply.minimum.numeric.raw == 0x0c && reply.maximum.numeric.raw == 2 &&
                      absent_value(reply.actual) && absent_value(reply.step),
                  "two-byte body with Type 0x20 selects min,max without actual/step");
            RmiGetRequest actual_step_request = {29, 1, 8, 0x50};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual_step_request, Representation::UINT8, 0, two_bytes.data(),
                                       two_bytes.size(), reply) == RmiCodecStatus::OK &&
                      reply.has_actual && !reply.has_range && reply.has_step &&
                      reply.actual.numeric.raw == 0x0c && reply.step.numeric.raw == 2 &&
                      absent_value(reply.minimum) && absent_value(reply.maximum),
                  "two-byte body with Type 0x50 selects actual,step with success value 0x0c");

            const std::vector<uint8_t> three_bytes = bytes({0x0c, 0x00, 0x01});
            RmiGetRequest actual_range_request = {29, 1, 8, 0x30};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual_range_request, Representation::UINT8, 0,
                                       three_bytes.data(), three_bytes.size(), reply) == RmiCodecStatus::OK &&
                      reply.has_actual && reply.has_range && !reply.has_step &&
                      reply.actual.numeric.raw == 0x0c && reply.minimum.numeric.raw == 0 &&
                      reply.maximum.numeric.raw == 1 && absent_value(reply.step),
                  "three-byte body with Type 0x30 selects actual,min,max");
            RmiGetRequest range_step_request = {29, 1, 8, 0x60};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(range_step_request, Representation::UINT8, 0,
                                       three_bytes.data(), three_bytes.size(), reply) == RmiCodecStatus::OK &&
                      !reply.has_actual && reply.has_range && reply.has_step &&
                      absent_value(reply.actual) && reply.minimum.numeric.raw == 0x0c &&
                      reply.maximum.numeric.raw == 0 && reply.step.numeric.raw == 1,
                  "three-byte body with Type 0x60 selects min,max,step with no actual");
        }

        // Representative multi-byte signed/unsigned widths and encoded offsets.
        const std::vector<uint8_t> uint16_range = bytes({0x34, 0x12, 0xfe, 0xff});
        RmiGetRequest range16 = {29, 1, 8, 0x20};
        reply = sentinel_reply();
        check(decode_rmi_get_reply(range16, Representation::UINT16, 0, uint16_range.data(),
                                   uint16_range.size(), reply) == RmiCodecStatus::OK &&
                  !reply.has_actual && reply.has_range && !reply.has_step &&
                  reply.minimum.numeric.raw == 0x1234 && reply.maximum.numeric.raw == 0xfffe &&
                  reply.minimum.encoded == uint16_range.data() && reply.minimum.encoded_length == 2 &&
                  reply.maximum.encoded == uint16_range.data() + 2 && reply.maximum.encoded_length == 2 &&
                  absent_value(reply.actual) && absent_value(reply.step),
              "GET Type 0x20 UINT16 selects min,max at declared width with borrowed spans");

        const std::vector<uint8_t> uint32_actual_step =
            bytes({0x04, 0x03, 0x02, 0x01, 0x02, 0x00, 0x00, 0x00});
        RmiGetRequest actual_step32 = {29, 1, 8, 0x50};
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual_step32, Representation::UINT32, 0, uint32_actual_step.data(),
                                   uint32_actual_step.size(), reply) == RmiCodecStatus::OK &&
                  reply.has_actual && !reply.has_range && reply.has_step &&
                  reply.actual.numeric.raw == 0x01020304u && reply.step.numeric.raw == 2u &&
                  reply.actual.encoded == uint32_actual_step.data() && reply.actual.encoded_length == 4 &&
                  reply.step.encoded == uint32_actual_step.data() + 4 && reply.step.encoded_length == 4 &&
                  absent_value(reply.minimum) && absent_value(reply.maximum),
              "GET Type 0x50 UINT32 keeps actual/step offsets and widths");

        const std::vector<uint8_t> int16_range_step = bytes({0x00, 0x80, 0xff, 0x7f, 0xff, 0xff});
        RmiGetRequest range_step16 = {29, 1, 8, 0x60};
        reply = sentinel_reply();
        check(decode_rmi_get_reply(range_step16, Representation::INT16, 0, int16_range_step.data(),
                                   int16_range_step.size(), reply) == RmiCodecStatus::OK &&
                  !reply.has_actual && reply.has_range && reply.has_step && absent_value(reply.actual) &&
                  reply.minimum.numeric.is_signed && reply.minimum.numeric.signed_value() == -32768 &&
                  reply.maximum.numeric.signed_value() == 32767 &&
                  reply.step.numeric.signed_value() == -1 &&
                  reply.minimum.encoded == int16_range_step.data() &&
                  reply.maximum.encoded == int16_range_step.data() + 2 &&
                  reply.step.encoded == int16_range_step.data() + 4,
              "GET Type 0x60 INT16 selects signed min,max,step without actual");

        const std::vector<uint8_t> int64_actual_range =
            bytes({0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
                   0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff});
        RmiGetRequest actual_range64 = {29, 1, 8, 0x30};
        reply = sentinel_reply();
        check(decode_rmi_get_reply(actual_range64, Representation::INT64, 0, int64_actual_range.data(),
                                   int64_actual_range.size(), reply) == RmiCodecStatus::OK &&
                  reply.has_actual && reply.has_range && !reply.has_step &&
                  reply.actual.numeric.signed_value() == -1 &&
                  reply.minimum.numeric.raw == 0x8000000000000000ULL &&
                  reply.minimum.numeric.is_signed && reply.maximum.numeric.signed_value() == -2 &&
                  reply.minimum.encoded == int64_actual_range.data() + 8 &&
                  reply.maximum.encoded == int64_actual_range.data() + 16 && absent_value(reply.step),
              "GET Type 0x30 INT64 preserves signed 64-bit boundaries and offsets");

        for (uint8_t flags : {uint8_t(0x20), uint8_t(0x30), uint8_t(0x40), uint8_t(0x50),
                              uint8_t(0x60), uint8_t(0x70)}) {
            RmiGetRequest text_request = {29, 1, 8, flags};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(text_request, Representation::TEXT, 8, text_value.data(),
                                       text_value.size(), reply) == RmiCodecStatus::UNSUPPORTED &&
                      same_sentinel(reply),
                  "GET range/step or combined Type for TEXT is unsupported");
        }
        for (uint8_t flags : {uint8_t(0x10), uint8_t(0x60), uint8_t(0x70)}) {
            RmiGetRequest unsupported_request = {29, 1, 8, flags};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(unsupported_request, Representation::INT32, 0,
                                       uint16_range.data(), uint16_range.size(), reply) ==
                          RmiCodecStatus::UNSUPPORTED &&
                      same_sentinel(reply),
                  "GET reply for unadopted INT32 is unsupported for every Type");
            reply = sentinel_reply();
            check(decode_rmi_get_reply(unsupported_request, Representation::TIME, 0,
                                       uint16_range.data(), uint16_range.size(), reply) ==
                          RmiCodecStatus::UNSUPPORTED &&
                      same_sentinel(reply),
                  "GET reply for unadopted TIME is unsupported for every Type");
        }
        {
            RmiGetRequest invalid_request = actual;
            invalid_request.type = 0x90;
            reply = sentinel_reply();
            check(decode_rmi_get_reply(invalid_request, Representation::UINT16, 0, value.data(),
                                       value.size(), reply) == RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply with invalid request flags is rejected atomically");
            invalid_request.type = 0x00;
            reply = sentinel_reply();
            check(decode_rmi_get_reply(invalid_request, Representation::UINT16, 0, value.data(),
                                       value.size(), reply) == RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply with zero request flags is rejected atomically");
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual, static_cast<Representation>(0x0C), 0, value.data(),
                                       value.size(), reply) == RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply for unknown selector is invalid");
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual, Representation::UNKNOWN, 0, value.data(),
                                       value.size(), reply) == RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply for unset representation is invalid");
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual, Representation::UINT16, 0, nullptr, 0, reply) ==
                          RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET reply with null payload is rejected atomically");
            const std::vector<uint8_t> one_field_body = bytes({0x00, 0x00});
            RmiGetRequest short_request = {29, 1, 8, 0x20};
            reply = sentinel_reply();
            check(decode_rmi_get_reply(short_request, Representation::UINT16, 0,
                                       one_field_body.data(), one_field_body.size(), reply) ==
                          RmiCodecStatus::INVALID &&
                      same_sentinel(reply),
                  "GET Type 0x20 with a one-field UINT16 body is rejected atomically");
            std::vector<uint8_t> overlong(257, 0x00);
            reply = sentinel_reply();
            check(decode_rmi_get_reply(actual, Representation::TEXT, 300, overlong.data(), overlong.size(),
                                       reply) == RmiCodecStatus::TOO_LARGE &&
                      same_sentinel(reply),
                  "GET reply above the 256-byte assembly bound is refused");
        }
    }

    // Multi-GET request encoding: group-count-first, explicit grouping and bounds.
    {
        RmiMultiGetBindingItem items[2];
        items[0] = {29, 1, 4, Representation::UINT8, 0x10, 0};
        items[1] = {29, 1, 8, Representation::UINT8, 0x10, 0};
        RmiMultiGetBinding binding;
        binding.items = items;
        binding.count = 2;
        uint8_t output[300];
        std::size_t written = 0;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) == RmiCodecStatus::OK &&
                  written == 7 && output[0] == 0x02 && output[1] == 0x01 && output[2] == 29 &&
                  output[3] == 1 && output[4] == 0x12 && output[5] == 4 && output[6] == 8,
              "multi-GET request encodes one literal group-count-first group");

        items[1].unit = 28;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) == RmiCodecStatus::OK &&
                  written == 10 && output[1] == 0x02 && output[2] == 29 && output[3] == 1 &&
                  output[4] == 0x11 && output[5] == 4 && output[6] == 28 && output[7] == 1 &&
                  output[8] == 0x11 && output[9] == 8,
              "multi-GET request encodes consecutive changed units as separate groups");

        RmiMultiGetBinding empty;
        check(encode_rmi_multi_get(empty, output, sizeof(output), written) == RmiCodecStatus::OK &&
                  written == 2 && output[0] == 0x02 && output[1] == 0x00,
              "empty multi-GET binding encodes wire-valid GroupCount zero");

        RmiMultiGetBindingItem text_item[1];
        text_item[0] = {1, 1, 4, Representation::TEXT, 0x10, 16};
        RmiMultiGetBinding text_binding;
        text_binding.items = text_item;
        text_binding.count = 1;
        check(encode_rmi_multi_get(text_binding, output, sizeof(output), written) ==
                      RmiCodecStatus::OK &&
                  written == 6 && output[0] == 0x02 && output[1] == 0x01 && output[2] == 1 &&
                  output[3] == 1 && output[4] == 0x11 && output[5] == 4,
              "multi-GET TEXT member request uses caller-declared capacity without wire tags");

        RmiMultiGetBindingItem too_many[16];
        for (std::size_t i = 0; i < 16; ++i)
            too_many[i] = {1, 1, uint8_t(i + 1), Representation::UINT8, 0x10, 0};
        RmiMultiGetBinding too_many_binding;
        too_many_binding.items = too_many;
        too_many_binding.count = 16;
        for (std::size_t i = 0; i < 12; ++i)
            output[i] = 0xa5;
        check(encode_rmi_multi_get(too_many_binding, output, sizeof(output), written) ==
                      RmiCodecStatus::UNSUPPORTED &&
                  written == 0 && output[0] == 0xa5 && output[11] == 0xa5,
              "more than 15 properties in one consecutive group is refused atomically");

        RmiMultiGetBindingItem groups20[20];
        for (std::size_t i = 0; i < 20; ++i)
            groups20[i] = {1, uint8_t(i), 4, Representation::UINT8, 0x10, 0};
        RmiMultiGetBinding binding20;
        binding20.items = groups20;
        binding20.count = 20;
        std::vector<uint8_t> output20(82, 0xa5);
        check(encode_rmi_multi_get(binding20, output20.data(), output20.size(), written) ==
                      RmiCodecStatus::OK &&
                  written == 82 && output20[1] == 20,
              "twenty wire groups are accepted without an invented sixteen-group limit");

        RmiMultiGetBindingItem groups64[64];
        for (std::size_t i = 0; i < 64; ++i)
            groups64[i] = {1, uint8_t(i), 4, Representation::UINT8, 0x10, 0};
        RmiMultiGetBinding binding64;
        binding64.items = groups64;
        binding64.count = 64;
        std::vector<uint8_t> output64(300, 0xa5);
        check(encode_rmi_multi_get(binding64, output64.data(), output64.size(), written) ==
                      RmiCodecStatus::TOO_LARGE &&
                  written == 0 && output64[0] == 0xa5 && output64[299] == 0xa5,
              "multi-GET request above the 256-byte assembly bound is refused atomically");

        check(encode_rmi_multi_get(binding, output, 9, written) == RmiCodecStatus::TOO_LARGE &&
                  written == 0 && output[0] == 0xa5,
              "undersized multi-GET output buffer is refused without writing");
        check(encode_rmi_multi_get(binding, nullptr, 64, written) == RmiCodecStatus::INVALID &&
                  written == 0,
              "null multi-GET output is invalid");
    }

    // Multi-GET binding structural validation.
    {
        uint8_t output[64];
        std::size_t written = 0;
        RmiMultiGetBinding binding;
        RmiMultiGetBindingItem item;
        item = {1, 1, 4, Representation::UINT8, 0x10, 0};
        binding.count = 1;
        binding.items = nullptr;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::INVALID &&
                  written == 0,
              "nonempty multi-GET binding with null item array is invalid");
        binding.items = &item;
        item.representation = static_cast<Representation>(0x0C);
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::INVALID,
              "multi-GET binding with unknown selector is invalid");
        item.representation = Representation::INT32;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::UNSUPPORTED,
              "multi-GET binding with unadopted INT32 is unsupported");
        item.representation = Representation::UINT8;
        item.type_flags = 0;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::INVALID,
              "multi-GET binding with invalid GET flags is invalid");
        item.type_flags = 0x20;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::UNSUPPORTED,
              "multi-GET descriptor/range member is unsupported");
        item.type_flags = 0x10;
        item.representation = Representation::TEXT;
        item.text_capacity = 0;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::INVALID,
              "multi-GET TEXT member without explicit capacity is invalid");
        item.representation = Representation::UINT8;
        item.text_capacity = 4;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) ==
                      RmiCodecStatus::INVALID,
              "multi-GET numeric member with a text capacity is invalid");
        item.representation = Representation::TEXT;
        item.text_capacity = 16;
        check(encode_rmi_multi_get(binding, output, sizeof(output), written) == RmiCodecStatus::OK,
              "multi-GET TEXT member with explicit capacity is valid");
    }

    // Multi-GET reply decoding: untagged ordered values, exact offsets and atomic failure.
    {
        RmiMultiGetBindingItem items[2];
        items[0] = {29, 1, 4, Representation::UINT8, 0x10, 0};
        items[1] = {28, 1, 8, Representation::UINT8, 0x10, 0};
        RmiMultiGetBinding binding;
        binding.items = items;
        binding.count = 2;
        RmiMultiGetItemResult results[2];
        for (auto &entry : results) {
            entry.unit = 0xaa;
            entry.subunit = 0xbb;
            entry.property = 0xcc;
            entry.representation = Representation::INT64;
            entry.value = sentinel_value();
            entry.encoded_offset = 999;
        }
        RmiMultiGetResult result;
        result.items = results;
        result.capacity = 2;
        result.count = 99;
        const std::vector<uint8_t> values = bytes({2, 1});
        check(decode_rmi_multi_get_reply(binding, values.data(), values.size(), result) ==
                      RmiCodecStatus::OK &&
                  result.count == 2 && results[0].unit == 29 && results[0].subunit == 1 &&
                  results[0].property == 4 && results[0].representation == Representation::UINT8 &&
                  results[0].value.numeric.raw == 2 && results[0].value.encoded == values.data() &&
                  results[0].encoded_offset == 0 && results[1].unit == 28 &&
                  results[1].property == 8 && results[1].value.numeric.raw == 1 &&
                  results[1].encoded_offset == 1 &&
                  results[1].value.encoded == values.data() + 1,
              "multi-GET reply keeps binding identities and exact literal offsets");
        check(result.items == results && result.capacity == 2,
              "multi-GET reply preserves caller result storage and capacity");

        // Failure leaves caller result entries and count unchanged.
        auto reset_results = [&]() {
            for (auto &entry : results) {
                entry.unit = 0xaa;
                entry.subunit = 0xbb;
                entry.property = 0xcc;
                entry.representation = Representation::INT64;
                entry.value = sentinel_value();
                entry.encoded_offset = 999;
            }
            result.items = results;
            result.capacity = 2;
            result.count = 99;
        };
        auto same_sentinel_result = [&]() {
            for (const auto &entry : results) {
                if (entry.unit != 0xaa || entry.subunit != 0xbb || entry.property != 0xcc ||
                    entry.representation != Representation::INT64 || !same_sentinel(entry.value) ||
                    entry.encoded_offset != 999)
                    return false;
            }
            return result.items == results && result.capacity == 2 && result.count == 99;
        };

        std::vector<uint8_t> truncated = bytes({2});
        reset_results();
        check(decode_rmi_multi_get_reply(binding, truncated.data(), truncated.size(), result) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "truncated multi-GET reply is rejected atomically");
        std::vector<uint8_t> trailing = bytes({2, 1, 0});
        reset_results();
        check(decode_rmi_multi_get_reply(binding, trailing.data(), trailing.size(), result) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "multi-GET reply with trailing bytes is rejected atomically");
        reset_results();
        result.capacity = 1;
        result.count = 99;
        check(decode_rmi_multi_get_reply(binding, values.data(), values.size(), result) ==
                      RmiCodecStatus::TOO_LARGE,
              "insufficient multi-GET result capacity is refused");
        reset_results();
        result.items = nullptr;
        check(decode_rmi_multi_get_reply(binding, values.data(), values.size(), result) ==
                      RmiCodecStatus::INVALID &&
                  result.items == nullptr && result.capacity == 2 && result.count == 99 &&
                  results[0].unit == 0xaa && results[1].unit == 0xaa &&
                  same_sentinel(results[0].value) && same_sentinel(results[1].value),
              "null multi-GET result storage is invalid for a nonempty binding");

        RmiMultiGetBindingItem text_items[2];
        text_items[0] = {1, 1, 4, Representation::TEXT, 0x10, 16};
        text_items[1] = {1, 1, 8, Representation::UINT8, 0x10, 0};
        RmiMultiGetBinding text_binding;
        text_binding.items = text_items;
        text_binding.count = 2;
        const std::vector<uint8_t> text_values = bytes({'h', 'i', 0, 7});
        reset_results();
        check(decode_rmi_multi_get_reply(text_binding, text_values.data(), text_values.size(),
                                         result) == RmiCodecStatus::OK &&
                  result.count == 2 && results[0].representation == Representation::TEXT &&
                  results[0].value.text_length == 2 && results[0].value.encoded_length == 3 &&
                  results[0].encoded_offset == 0 && results[1].value.numeric.raw == 7 &&
                  results[1].encoded_offset == 3 && results[1].value.encoded_length == 1,
              "multi-GET reply TEXT boundary consumes through NUL then decodes the next member");
        std::vector<uint8_t> text_trailing = bytes({'h', 0, 'x', 7});
        reset_results();
        check(decode_rmi_multi_get_reply(text_binding, text_trailing.data(), text_trailing.size(),
                                         result) == RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "multi-GET reply TEXT member with over-budget/trailing bytes is rejected atomically");
        std::vector<uint8_t> text_unterminated = bytes({'h', 'i', 'j', 'k', 7});
        reset_results();
        check(decode_rmi_multi_get_reply(text_binding, text_unterminated.data(),
                                         text_unterminated.size(), result) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "multi-GET reply unterminated TEXT member is rejected atomically");
        std::vector<uint8_t> missing_second = bytes({'h', 'i', 0});
        reset_results();
        check(decode_rmi_multi_get_reply(text_binding, missing_second.data(), missing_second.size(),
                                         result) == RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "multi-GET reply missing a later member is rejected atomically");

        RmiMultiGetBinding empty_binding;
        RmiMultiGetResult empty_result;
        empty_result.count = 99;
        const uint8_t empty_payload[1] = {0};
        check(decode_rmi_multi_get_reply(empty_binding, empty_payload, 0, empty_result) ==
                      RmiCodecStatus::OK &&
                  empty_result.count == 0,
              "empty multi-GET reply consumes zero bytes");
        std::vector<uint8_t> unexpected = bytes({0});
        empty_result.count = 99;
        check(decode_rmi_multi_get_reply(empty_binding, unexpected.data(), unexpected.size(),
                                         empty_result) == RmiCodecStatus::INVALID &&
                  empty_result.count == 99,
              "empty multi-GET reply rejects unexpected body bytes atomically");
        RmiMultiGetBinding null_binding;
        null_binding.count = 1;
        reset_results();
        check(decode_rmi_multi_get_reply(null_binding, values.data(), values.size(), result) ==
                      RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "multi-GET reply with invalid binding is rejected atomically");
        std::vector<uint8_t> overlong(257, 0x00);
        reset_results();
        check(decode_rmi_multi_get_reply(binding, overlong.data(), overlong.size(), result) ==
                      RmiCodecStatus::TOO_LARGE &&
                  same_sentinel_result(),
              "multi-GET reply above the 256-byte assembly bound is refused");
        reset_results();
        check(decode_rmi_multi_get_reply(binding, nullptr, 0, result) == RmiCodecStatus::INVALID &&
                  same_sentinel_result(),
              "multi-GET reply with null payload is invalid");
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d RMI codec check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: pure RMI wire codec checks\n");
    return 0;
}
