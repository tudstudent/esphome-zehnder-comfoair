#pragma once

// Established RMI read wire contract: identifiers, GET, errors and multi-GET.
//
// This header is standard C++ only. It models the reviewed RMI framing directly;
// it is not a generic RPC layer and it does not invent request ids, type bytes or
// multi-SET operations.
//
// Identifier (29-bit extended, RTR clear):
//   bits 28..24 0x1F base, bits 23..19 zero
//   bits 18..17 sequence (0..3), bit 16 request
//   bit 15 error, bit 14 multi
//   bits 13..12 counter (0..3), bits 11..6 destination, bits 5..0 source
//
// Correlation mask 0x9FFF0FFF preserves source/destination, sequence, request and
// the base bits, and ignores counter, multi and error. A reply swaps source and
// destination, clears request and keeps sequence/counter.

#include <array>
#include <cstddef>
#include <cstdint>

#include "representation.h"

namespace zehnder_comfoair_q {

inline constexpr std::size_t RMI_MAX_PAYLOAD = 256;

#ifndef ZEHNDER_RMI_BATCH_CAPACITY
#define ZEHNDER_RMI_BATCH_CAPACITY 0
#endif
inline constexpr std::size_t RMI_MAX_MULTI_GET_ITEMS = ZEHNDER_RMI_BATCH_CAPACITY;
#ifndef ZEHNDER_RMI_WIRE_GROUP_CAPACITY
#define ZEHNDER_RMI_WIRE_GROUP_CAPACITY 0
#endif
inline constexpr std::size_t RMI_MAX_MULTI_GET_GROUPS = ZEHNDER_RMI_WIRE_GROUP_CAPACITY;
inline constexpr uint32_t RMI_ID_BASE = 0x1F000000u;
inline constexpr uint32_t RMI_CORRELATION_MASK = 0x9FFF0FFFu;

struct RmiIdentifier {
    uint8_t source = 0;
    uint8_t destination = 0;
    uint8_t sequence = 0;
    uint8_t counter = 0;
    bool request = false;
    bool error = false;
    bool multi = false;
};

inline bool rmi_identifier_fields_valid(const RmiIdentifier &identifier) {
    return identifier.source <= 0x3F && identifier.destination <= 0x3F && identifier.sequence <= 3 &&
           identifier.counter <= 3;
}

inline uint32_t make_rmi_identifier(const RmiIdentifier &identifier) {
    return RMI_ID_BASE | uint32_t(identifier.source & 0x3F) |
           (uint32_t(identifier.destination & 0x3F) << 6) | (uint32_t(identifier.counter & 0x3) << 12) |
           (uint32_t(identifier.multi ? 1 : 0) << 14) | (uint32_t(identifier.error ? 1 : 0) << 15) |
           (uint32_t(identifier.request ? 1 : 0) << 16) | (uint32_t(identifier.sequence & 0x3) << 17);
}

inline bool parse_rmi_identifier(uint32_t can_id, bool extended, bool remote_transmission_request,
                                 RmiIdentifier &identifier) {
    if (!extended || remote_transmission_request)
        return false;
    if ((can_id & 0xFFF80000u) != RMI_ID_BASE)
        return false;
    RmiIdentifier parsed;
    parsed.source = uint8_t(can_id & 0x3F);
    parsed.destination = uint8_t((can_id >> 6) & 0x3F);
    parsed.counter = uint8_t((can_id >> 12) & 0x3);
    parsed.multi = ((can_id >> 14) & 1) != 0;
    parsed.error = ((can_id >> 15) & 1) != 0;
    parsed.request = ((can_id >> 16) & 1) != 0;
    parsed.sequence = uint8_t((can_id >> 17) & 0x3);
    identifier = parsed;
    return true;
}

inline bool rmi_ids_correlate(uint32_t left, uint32_t right) {
    return ((left ^ right) & RMI_CORRELATION_MASK) == 0;
}

// Expected reply identifier for a request: base/sequence/counter preserved,
// request cleared, source and destination swapped. Error/multi are per-frame
// and therefore irrelevant to this expectation.
inline uint32_t make_rmi_response_expectation(uint32_t request_id) {
    const uint8_t source = uint8_t(request_id & 0x3F);
    const uint8_t destination = uint8_t((request_id >> 6) & 0x3F);
    uint32_t base = request_id & 0x9FFF3000u;
    base &= ~uint32_t(1u << 16);
    base &= ~uint32_t(0xFFFu);
    return base | uint32_t(destination) | (uint32_t(source) << 6);
}

enum class RmiOpcode : uint8_t {
    GET = 0x01,
    MULTI_GET = 0x02,
    ERROR_BITMAP = 0x80,
};

enum class RmiError : uint8_t {
    NONE = 0x00,
    UNKNOWN_OPCODE = 0x0B,
    UNKNOWN_UNIT = 0x0C,
    UNKNOWN_SUBUNIT = 0x0D,
    UNKNOWN_PROPERTY = 0x0E,
    NO_RANGE = 0x0F,
    UNIT_INDEX_UNAVAILABLE = 0x11,
    OUT_OF_RANGE = 0x1E,
    PERMISSION_DENIED = 0x1F,
    NOT_ACCESSIBLE = 0x20,
    REPLY_OVERFLOW = 0x28,
    MALFORMED = 0x29,
    CLIENT_CANCELLED = 0x2D,
    BUSY = 0x34,
    FRAGMENT_INDEX = 0x38,
    NO_SESSION = 0x39,
    UNKNOWN_CODE = 0xFF,
};

inline RmiError rmi_error_from_byte(uint8_t code) {
    switch (code) {
        case 0x00:
            return RmiError::NONE;
        case 0x0B:
            return RmiError::UNKNOWN_OPCODE;
        case 0x0C:
            return RmiError::UNKNOWN_UNIT;
        case 0x0D:
            return RmiError::UNKNOWN_SUBUNIT;
        case 0x0E:
            return RmiError::UNKNOWN_PROPERTY;
        case 0x0F:
            return RmiError::NO_RANGE;
        case 0x11:
            return RmiError::UNIT_INDEX_UNAVAILABLE;
        case 0x1E:
            return RmiError::OUT_OF_RANGE;
        case 0x1F:
            return RmiError::PERMISSION_DENIED;
        case 0x20:
            return RmiError::NOT_ACCESSIBLE;
        case 0x28:
            return RmiError::REPLY_OVERFLOW;
        case 0x29:
            return RmiError::MALFORMED;
        case 0x2D:
            return RmiError::CLIENT_CANCELLED;
        case 0x34:
            return RmiError::BUSY;
        case 0x38:
            return RmiError::FRAGMENT_INDEX;
        case 0x39:
            return RmiError::NO_SESSION;
        default:
            return RmiError::UNKNOWN_CODE;
    }
}

enum class RmiCodecStatus : uint8_t {
    OK,
    INVALID,
    UNSUPPORTED,
    TOO_LARGE,
};

// GET Type flags. They are not representation codes and are OR-able.
enum class RmiGetType : uint8_t {
    ACTUAL = 0x10,
    RANGE = 0x20,
    STEP = 0x40,
};

inline bool rmi_get_type_valid(uint8_t value) {
    return value != 0 && (value & uint8_t(~0x70u)) == 0;
}

inline uint8_t rmi_get_type_flags(RmiGetType type) {
    return static_cast<uint8_t>(type);
}

struct RmiGetRequest {
    uint8_t unit = 0;
    uint8_t subunit = 0;
    uint8_t property = 0;
    RmiGetType type = RmiGetType::ACTUAL;
};

inline RmiCodecStatus encode_rmi_get(const RmiGetRequest &request, uint8_t *output, std::size_t capacity,
                                    std::size_t &written) {
    written = 0;
    if (output == nullptr)
        return RmiCodecStatus::INVALID;
    if (capacity < 5)
        return RmiCodecStatus::TOO_LARGE;
    const uint8_t type = rmi_get_type_flags(request.type);
    if (!rmi_get_type_valid(type))
        return RmiCodecStatus::INVALID;
    output[0] = static_cast<uint8_t>(RmiOpcode::GET);
    output[1] = request.unit;
    output[2] = request.subunit;
    output[3] = type;
    output[4] = request.property;
    written = 5;
    return RmiCodecStatus::OK;
}

inline RmiCodecStatus decode_rmi_get(const uint8_t *payload, std::size_t length, RmiGetRequest &request) {
    if (payload == nullptr || length != 5)
        return RmiCodecStatus::INVALID;
    if (payload[0] != static_cast<uint8_t>(RmiOpcode::GET) || !rmi_get_type_valid(payload[3]))
        return RmiCodecStatus::INVALID;
    request.unit = payload[1];
    request.subunit = payload[2];
    request.type = static_cast<RmiGetType>(payload[3]);
    request.property = payload[4];
    return RmiCodecStatus::OK;
}

struct RmiGetReply {
    RmiGetType read_part = RmiGetType::ACTUAL;
    RepresentationValue actual{};
    RepresentationValue minimum{};
    RepresentationValue maximum{};
    RepresentationValue step{};
    bool has_range = false;
};

// Decodes the reply body for one GET. ACTUAL is one selector-width value; range
// and step replies are actual,min,max,step in that order. Range/step for text is
// not a defined representation request and is rejected locally.
inline RmiCodecStatus decode_rmi_get_reply(const RmiGetRequest &request, Representation representation,
                                           uint8_t text_capacity, const uint8_t *payload, std::size_t length,
                                           RmiGetReply &reply) {
    if (payload == nullptr)
        return RmiCodecStatus::INVALID;

    const uint8_t flags = rmi_get_type_flags(request.type);
    if (flags == static_cast<uint8_t>(RmiGetType::ACTUAL)) {
        RepresentationValue value;
        if (decode_representation(representation, DecodeContext::RMI, payload, length, text_capacity, value) !=
            DecodeStatus::OK)
            return RmiCodecStatus::INVALID;
        if (value.encoded_length != 0 && std::size_t(value.encoded_length) != length)
            return RmiCodecStatus::INVALID;
        reply = RmiGetReply{};
        reply.read_part = request.type;
        reply.actual = value;
        return RmiCodecStatus::OK;
    }

    if (representation == Representation::TEXT)
        return RmiCodecStatus::UNSUPPORTED;

    const std::size_t width = representation_width(representation);
    if (width == 0 || length != width * 4)
        return RmiCodecStatus::INVALID;

    RmiGetReply parsed;
    parsed.read_part = request.type;
    RepresentationValue *values[4] = {&parsed.actual, &parsed.minimum, &parsed.maximum, &parsed.step};
    for (std::size_t i = 0; i < 4; ++i) {
        if (decode_representation(representation, DecodeContext::RMI, payload + i * width, width, 0, *values[i]) !=
            DecodeStatus::OK)
            return RmiCodecStatus::INVALID;
    }
    parsed.has_range = true;
    reply = parsed;
    return RmiCodecStatus::OK;
}

// Multi-GET is group-count-first:
//   02 GroupCount { Unit SubUnit TypeAndCount Property[count] } * GroupCount
// The response is the untagged concatenation of values in group/property order.
// Text is only supported when the exact capacity is declared; otherwise the
// batch is refused instead of guessing boundaries.
struct RmiMultiGetBindingItem {
    uint8_t unit = 0;
    uint8_t subunit = 0;
    uint8_t property = 0;
    Representation representation = Representation::UNKNOWN;
    uint8_t type_flags = static_cast<uint8_t>(RmiGetType::ACTUAL);
    uint8_t text_capacity = 0;
};

struct RmiMultiGetBinding {
    std::array<RmiMultiGetBindingItem, RMI_MAX_MULTI_GET_ITEMS> items{};
    uint8_t count = 0;
};

struct RmiMultiGetItemResult {
    uint8_t unit = 0;
    uint8_t subunit = 0;
    uint8_t property = 0;
    Representation representation = Representation::UNKNOWN;
    bool ok = false;
    RmiError error = RmiError::NONE;
    RepresentationValue value{};
    uint8_t encoded_offset = 0;
};

struct RmiMultiGetResult {
    std::array<RmiMultiGetItemResult, RMI_MAX_MULTI_GET_ITEMS> items{};
    uint8_t count = 0;
};

inline bool rmi_multi_get_binding_valid(const RmiMultiGetBinding &binding) {
    if (binding.count == 0 || binding.count > RMI_MAX_MULTI_GET_ITEMS)
        return false;
    for (std::size_t i = 0; i < binding.count; ++i) {
        const RmiMultiGetBindingItem &item = binding.items[i];
        if (!representation_known(item.representation) || item.type_flags != static_cast<uint8_t>(RmiGetType::ACTUAL))
            return false;
        if (item.representation == Representation::TEXT) {
            if (item.text_capacity == 0 || item.text_capacity > REPRESENTATION_MAX_TEXT)
                return false;
        }
    }
    return true;
}

inline RmiCodecStatus encode_rmi_multi_get(const RmiMultiGetBinding &binding, uint8_t *output,
                                           std::size_t capacity, std::size_t &written) {
    written = 0;
    if (output == nullptr)
        return RmiCodecStatus::INVALID;
    if (!rmi_multi_get_binding_valid(binding))
        return RmiCodecStatus::UNSUPPORTED;
    if (capacity < 2)
        return RmiCodecStatus::TOO_LARGE;
    output[0] = static_cast<uint8_t>(RmiOpcode::MULTI_GET);

    std::size_t position = 2;
    std::size_t group_count = 0;
    std::size_t index = 0;
    while (index < binding.count) {
        const RmiMultiGetBindingItem &first = binding.items[index];
        std::size_t group_items = 0;
        std::size_t scan = index;
        while (scan < binding.count && binding.items[scan].unit == first.unit &&
               binding.items[scan].subunit == first.subunit &&
               binding.items[scan].type_flags == first.type_flags) {
            ++group_items;
            ++scan;
        }
        if (group_items > 15)
            return RmiCodecStatus::UNSUPPORTED;
        if (position + 3 + group_items > capacity)
            return RmiCodecStatus::TOO_LARGE;
        if (group_count >= RMI_MAX_MULTI_GET_GROUPS)
            return RmiCodecStatus::UNSUPPORTED;
        output[position++] = first.unit;
        output[position++] = first.subunit;
        output[position++] = uint8_t(first.type_flags | uint8_t(group_items));
        for (std::size_t i = 0; i < group_items; ++i)
            output[position++] = binding.items[index + i].property;
        index += group_items;
        ++group_count;
    }
    output[1] = uint8_t(group_count);
    written = position;
    return RmiCodecStatus::OK;
}

// Decodes a multi-GET reply against the exact binding that produced it. Items
// are filled in order. A short or malformed value marks that item and every
// later item as failed; trailing bytes are an overall invalid reply.
inline RmiCodecStatus decode_rmi_multi_get_reply(const RmiMultiGetBinding &binding, const uint8_t *payload,
                                                 std::size_t length, RmiMultiGetResult &result) {
    if (!rmi_multi_get_binding_valid(binding) || payload == nullptr)
        return RmiCodecStatus::INVALID;

    RmiMultiGetResult parsed;
    parsed.count = binding.count;
    std::size_t offset = 0;
    bool failed = false;
    for (std::size_t i = 0; i < binding.count; ++i) {
        const RmiMultiGetBindingItem &definition = binding.items[i];
        RmiMultiGetItemResult &item = parsed.items[i];
        item.unit = definition.unit;
        item.subunit = definition.subunit;
        item.property = definition.property;
        item.representation = definition.representation;
        if (failed) {
            item.error = RmiError::MALFORMED;
            continue;
        }
        RepresentationValue value;
        const std::size_t remaining = length - offset;
        DecodeStatus decoded;
        if (definition.representation == Representation::TEXT) {
            decoded = decode_representation(definition.representation, DecodeContext::RMI, payload + offset,
                                            remaining, definition.text_capacity, value);
        } else {
            const std::size_t width = representation_width(definition.representation);
            if (remaining < width) {
                item.error = RmiError::MALFORMED;
                failed = true;
                continue;
            }
            decoded = decode_representation(definition.representation, DecodeContext::RMI, payload + offset,
                                            width, 0, value);
        }
        if (decoded != DecodeStatus::OK) {
            item.error = RmiError::MALFORMED;
            failed = true;
            continue;
        }
        item.ok = true;
        item.value = value;
        item.encoded_offset = uint8_t(offset);
        offset += value.encoded_length != 0 ? std::size_t(value.encoded_length)
                                            : representation_width(definition.representation);
    }
    if (failed || offset != length)
        return RmiCodecStatus::INVALID;
    result = parsed;
    return RmiCodecStatus::OK;
}

// The one established shared Q error bitmap read: fixed unit 3, subunit 1,
// opcode 0x80, no argument. The reply is exactly four little-endian UINT64 words
// at offsets 0/8/16/24; bit N is error id N. The read never clears or acknowledges.
struct RmiErrorBitmapRequest {
    uint8_t unit = 0x03;
    uint8_t subunit = 0x01;
};

struct RmiErrorBitmapReply {
    std::array<WireValue, 4> words{};
    std::array<uint8_t, 32> encoded{};
    uint8_t length = 0;
};

inline RmiCodecStatus encode_rmi_error_bitmap(const RmiErrorBitmapRequest &request, uint8_t *output,
                                              std::size_t capacity, std::size_t &written) {
    written = 0;
    if (output == nullptr) return RmiCodecStatus::INVALID;
    if (request.unit != 0x03 || request.subunit != 0x01) return RmiCodecStatus::INVALID;
    if (capacity < 3) return RmiCodecStatus::TOO_LARGE;
    output[0] = static_cast<uint8_t>(RmiOpcode::ERROR_BITMAP);
    output[1] = request.unit;
    output[2] = request.subunit;
    written = 3;
    return RmiCodecStatus::OK;
}

// The single bitmap decoder: exactly 32 bytes, four UINT64 words decoded once.
inline RmiCodecStatus decode_rmi_error_bitmap_reply(const uint8_t *payload, std::size_t length,
                                                    RmiErrorBitmapReply &reply) {
    if (payload == nullptr || length != 32) return RmiCodecStatus::INVALID;
    RmiErrorBitmapReply parsed;
    for (std::size_t i = 0; i < 4; ++i) {
        RepresentationValue value;
        if (decode_representation(Representation::UINT64, DecodeContext::RMI, payload + i * 8, 8, 0, value) !=
            DecodeStatus::OK)
            return RmiCodecStatus::INVALID;
        parsed.words[i] = value.numeric;
    }
    for (std::size_t i = 0; i < 32; ++i) parsed.encoded[i] = payload[i];
    parsed.length = 32;
    reply = parsed;
    return RmiCodecStatus::OK;
}

}  // namespace zehnder_comfoair_q
