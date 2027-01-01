#pragma once

// Pure established RMI wire codecs: identifier, GET, multi-GET, wire error codes.
//
// This header is standard C++ only. It declares and encodes/decodes wire shapes;
// it does not allocate sessions or sequences, admit operations, schedule requests,
// match active transactions, assemble frames, store samples or expose entities.
// Frame assembly, matching/timeout/cancel behavior and remote-versus-local error
// origin belong to the shared read executor introduced later.
//
// Identifier (29-bit extended, RTR clear):
//   bits 28..24 0x1F base, bits 23..19 zero
//   bits 18..17 sequence (0..3), bit 16 request
//   bit 15 error, bit 14 multi
//   bits 13..12 counter (0..3), bits 11..6 destination, bits 5..0 source

#include <cstddef>
#include <cstdint>

#include "representation.h"

namespace zehnder_comfoair_q {

inline constexpr uint32_t RMI_ID_BASE = 0x1F000000u;
inline constexpr uint32_t RMI_ID_BASE_MASK = 0xFFF80000u;
inline constexpr std::size_t RMI_MAX_PAYLOAD = 256;

enum class RmiCodecStatus : uint8_t {
    OK,
    INVALID,
    UNSUPPORTED,
    TOO_LARGE,
};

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
    return identifier.source <= 0x3F && identifier.destination <= 0x3F &&
           identifier.sequence <= 3 && identifier.counter <= 3;
}

// Encodes validated fields. Invalid fields are refused without modifying
// `can_id`; fields are never silently masked.
inline bool make_rmi_identifier(const RmiIdentifier &identifier, uint32_t &can_id) {
    if (!rmi_identifier_fields_valid(identifier))
        return false;
    const uint32_t encoded =
        RMI_ID_BASE | uint32_t(identifier.source) | (uint32_t(identifier.destination) << 6) |
        (uint32_t(identifier.counter) << 12) | (uint32_t(identifier.multi ? 1 : 0) << 14) |
        (uint32_t(identifier.error ? 1 : 0) << 15) | (uint32_t(identifier.request ? 1 : 0) << 16) |
        (uint32_t(identifier.sequence) << 17);
    can_id = encoded;
    return true;
}

// Parses an extended, non-RTR RMI identifier. Non-RMI base bits or standard/RTR
// frames are refused without modifying `identifier`.
inline bool parse_rmi_identifier(uint32_t can_id, bool extended, bool remote_transmission_request,
                                 RmiIdentifier &identifier) {
    if (!extended || remote_transmission_request)
        return false;
    if ((can_id & RMI_ID_BASE_MASK) != RMI_ID_BASE)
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

// Closed established read opcodes. SET and arbitrary raw opcodes are not part
// of this read-wire codec.
enum class RmiOpcode : uint8_t {
    GET = 0x01,
    MULTI_GET = 0x02,
};

// Established wire error-table codes. 0x2D is deliberately absent: it is a
// client-internal cancel/result value, not a received wire error code. Local
// outcome causes and origin remain executor state.
enum class RmiWireError : uint8_t {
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
    BUSY = 0x34,
    FRAGMENT_INDEX = 0x38,
    NO_SESSION = 0x39,
};

enum class RmiWireErrorStatus : uint8_t {
    OK,
    UNKNOWN_CODE,
};

// Decodes one received error payload byte. Unknown raw codes are retained by the
// caller's input byte; this function reports UNKNOWN_CODE without inventing a
// known code or modifying `error`.
inline RmiWireErrorStatus decode_rmi_wire_error(uint8_t code, RmiWireError &error) {
    RmiWireError decoded;
    switch (code) {
        case 0x0B: decoded = RmiWireError::UNKNOWN_OPCODE; break;
        case 0x0C: decoded = RmiWireError::UNKNOWN_UNIT; break;
        case 0x0D: decoded = RmiWireError::UNKNOWN_SUBUNIT; break;
        case 0x0E: decoded = RmiWireError::UNKNOWN_PROPERTY; break;
        case 0x0F: decoded = RmiWireError::NO_RANGE; break;
        case 0x11: decoded = RmiWireError::UNIT_INDEX_UNAVAILABLE; break;
        case 0x1E: decoded = RmiWireError::OUT_OF_RANGE; break;
        case 0x1F: decoded = RmiWireError::PERMISSION_DENIED; break;
        case 0x20: decoded = RmiWireError::NOT_ACCESSIBLE; break;
        case 0x28: decoded = RmiWireError::REPLY_OVERFLOW; break;
        case 0x29: decoded = RmiWireError::MALFORMED; break;
        case 0x34: decoded = RmiWireError::BUSY; break;
        case 0x38: decoded = RmiWireError::FRAGMENT_INDEX; break;
        case 0x39: decoded = RmiWireError::NO_SESSION; break;
        default: return RmiWireErrorStatus::UNKNOWN_CODE;
    }
    error = decoded;
    return RmiWireErrorStatus::OK;
}

// GET Type flags. They are not representation codes and are OR-able in the wire
// byte. Formability does not authorize a combined selected operation; selection
// and admission remain with the read executor/planner.
enum class RmiGetType : uint8_t {
    ACTUAL = 0x10,
    RANGE = 0x20,
    STEP = 0x40,
};

inline bool rmi_get_type_valid(uint8_t value) {
    return value != 0 && (value & uint8_t(~0x70u)) == 0;
}

struct RmiGetRequest {
    uint8_t unit = 0;
    uint8_t subunit = 0;
    uint8_t property = 0;
    uint8_t type = static_cast<uint8_t>(RmiGetType::ACTUAL);
};

// GET request: 01 Unit SubUnit Type Property.
inline RmiCodecStatus encode_rmi_get(const RmiGetRequest &request, uint8_t *output,
                                     std::size_t capacity, std::size_t &written) {
    written = 0;
    if (output == nullptr)
        return RmiCodecStatus::INVALID;
    if (capacity < 5)
        return RmiCodecStatus::TOO_LARGE;
    if (!rmi_get_type_valid(request.type))
        return RmiCodecStatus::INVALID;
    output[0] = static_cast<uint8_t>(RmiOpcode::GET);
    output[1] = request.unit;
    output[2] = request.subunit;
    output[3] = request.type;
    output[4] = request.property;
    written = 5;
    return RmiCodecStatus::OK;
}

// Decodes the established five-byte GET request prefix. The firmware consumes
// exactly four bytes after the opcode and does not reject trailing bytes at this
// layer; outer framing owns the frame length, so longer payloads decode the same
// first five bytes. Malformed/truncated input leaves `request` unchanged.
inline RmiCodecStatus decode_rmi_get(const uint8_t *payload, std::size_t length,
                                     RmiGetRequest &request) {
    if (payload == nullptr || length < 5)
        return RmiCodecStatus::INVALID;
    if (length > RMI_MAX_PAYLOAD)
        return RmiCodecStatus::TOO_LARGE;
    if (payload[0] != static_cast<uint8_t>(RmiOpcode::GET) || !rmi_get_type_valid(payload[3]))
        return RmiCodecStatus::INVALID;
    RmiGetRequest parsed;
    parsed.unit = payload[1];
    parsed.subunit = payload[2];
    parsed.type = payload[3];
    parsed.property = payload[4];
    request = parsed;
    return RmiCodecStatus::OK;
}

struct RmiGetReply {
    // Request Type mask of the selected fields in this success reply:
    // 0x10 actual, 0x20 minimum+maximum, 0x40 step. Default zero means no
    // selected fields have been received.
    uint8_t read_part = 0;
    bool has_actual = false;
    bool has_range = false;  // true only when minimum and maximum are both present
    bool has_step = false;
    // Only selected fields are populated. Unselected values remain default
    // RepresentationValue{} (UNKNOWN representation, no encoded span) and are
    // never received zero/default data.
    RepresentationValue actual{};
    RepresentationValue minimum{};
    RepresentationValue maximum{};
    RepresentationValue step{};
};

inline RmiCodecStatus rmi_status_from_decode(DecodeStatus status) {
    if (status == DecodeStatus::OK)
        return RmiCodecStatus::OK;
    if (status == DecodeStatus::UNSUPPORTED_REPRESENTATION || status == DecodeStatus::TEXT_UNSUPPORTED)
        return RmiCodecStatus::UNSUPPORTED;
    return RmiCodecStatus::INVALID;
}

// Decodes one GET success reply body from the caller-supplied correlated request
// Type mask. Type bits are independent and select fields in this wire order:
// 0x10 actual, 0x20 minimum and maximum, 0x40 step. The fields are serialized at
// the supplied descriptor selector width (TEXT only for ACTUAL-only requests):
//   Type  fields                       selector-1 bytes
//   0x10  actual                       1
//   0x20  minimum,maximum              2
//   0x30  actual,minimum,maximum       3
//   0x40  step                         1
//   0x50  actual,step                  2
//   0x60  minimum,maximum,step         3  (no actual)
//   0x70  actual,minimum,maximum,step  4
// Equal-length bodies are distinguished by request.type, never inferred from
// length or reply tags. The complete body must equal the selected field count;
// there is no trailing status or error byte in a success reply. `read_part`
// records the selected mask and has_actual/has_range/has_step record presence;
// unselected RepresentationValue fields remain default UNKNOWN values with no
// encoded span. Decoded values are borrowed views into `payload`; every failure
// leaves `reply` unchanged.
inline RmiCodecStatus decode_rmi_get_reply(const RmiGetRequest &request, Representation representation,
                                           std::size_t text_capacity, const uint8_t *payload,
                                           std::size_t length, RmiGetReply &reply) {
    if (payload == nullptr)
        return RmiCodecStatus::INVALID;
    if (!rmi_get_type_valid(request.type))
        return RmiCodecStatus::INVALID;
    if (length > RMI_MAX_PAYLOAD)
        return RmiCodecStatus::TOO_LARGE;

    const bool has_actual = (request.type & static_cast<uint8_t>(RmiGetType::ACTUAL)) != 0;
    const bool has_range = (request.type & static_cast<uint8_t>(RmiGetType::RANGE)) != 0;
    const bool has_step = (request.type & static_cast<uint8_t>(RmiGetType::STEP)) != 0;

    if (representation == Representation::TEXT) {
        if (has_range || has_step)
            return RmiCodecStatus::UNSUPPORTED;
        RepresentationValue value;
        const DecodeStatus decoded =
            decode_representation(representation, payload, length, text_capacity, value);
        if (decoded != DecodeStatus::OK)
            return rmi_status_from_decode(decoded);
        if (value.encoded_length != length)
            return RmiCodecStatus::INVALID;
        RmiGetReply parsed;
        parsed.read_part = request.type;
        parsed.has_actual = has_actual;
        parsed.actual = value;
        reply = parsed;
        return RmiCodecStatus::OK;
    }

    if (!representation_known(representation))
        return RmiCodecStatus::INVALID;
    if (!representation_supported(representation))
        return RmiCodecStatus::UNSUPPORTED;
    const std::size_t width = representation_width(representation);
    if (width == 0)
        return RmiCodecStatus::INVALID;
    const std::size_t field_count = (has_actual ? 1 : 0) + (has_range ? 2 : 0) + (has_step ? 1 : 0);
    if (length != width * field_count)
        return RmiCodecStatus::INVALID;

    RmiGetReply parsed;
    parsed.read_part = request.type;
    parsed.has_actual = has_actual;
    parsed.has_range = has_range;
    parsed.has_step = has_step;
    RepresentationValue *selected[4] = {&parsed.actual, &parsed.minimum, &parsed.maximum, &parsed.step};
    const bool include[4] = {has_actual, has_range, has_range, has_step};
    std::size_t offset = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        if (!include[i])
            continue;
        const DecodeStatus decoded =
            decode_representation(representation, payload + offset, width, 0, *selected[i]);
        if (decoded != DecodeStatus::OK)
            return rmi_status_from_decode(decoded);
        if (selected[i]->encoded_length != width)
            return RmiCodecStatus::INVALID;
        offset += width;
    }
    if (offset != length)
        return RmiCodecStatus::INVALID;
    reply = parsed;
    return RmiCodecStatus::OK;
}

// Multi-GET binding: ordered caller-owned property identities and declared
// representations. The binding carries no firmware permission and no selected
// storage capacity; array/storage budgets remain with the caller. Consecutive
// entries with the same unit, subunit and type flags form one wire group with
// 0..15 property ids. Empty bindings are wire-valid (GroupCount 0) and leave the
// non-empty selection policy to the caller.
struct RmiMultiGetBindingItem {
    uint8_t unit = 0;
    uint8_t subunit = 0;
    uint8_t property = 0;
    Representation representation = Representation::UNKNOWN;
    uint8_t type_flags = static_cast<uint8_t>(RmiGetType::ACTUAL);
    std::size_t text_capacity = 0;
};

struct RmiMultiGetBinding {
    const RmiMultiGetBindingItem *items = nullptr;
    std::size_t count = 0;
};

// Result of decoding one multi-GET reply member. Identities are the caller's
// binding identities, not echoed reply tags. `encoded_offset` and the borrowed
// `value` identify exact consumed bytes; there is no invented per-member
// firmware status field and the whole-group outcome remains executor state.
struct RmiMultiGetItemResult {
    uint8_t unit = 0;
    uint8_t subunit = 0;
    uint8_t property = 0;
    Representation representation = Representation::UNKNOWN;
    RepresentationValue value{};
    std::size_t encoded_offset = 0;
};

struct RmiMultiGetResult {
    RmiMultiGetItemResult *items = nullptr;
    std::size_t capacity = 0;
    std::size_t count = 0;
};

// Validates the binding contract for the established actual-value multi-GET
// form used by grouped reads. Descriptor/range/step multi-GET members have no
// established selected operation in this cut and are refused as UNSUPPORTED.
inline RmiCodecStatus rmi_multi_get_binding_status(const RmiMultiGetBinding &binding) {
    if (binding.count == 0)
        return RmiCodecStatus::OK;
    if (binding.items == nullptr)
        return RmiCodecStatus::INVALID;
    for (std::size_t i = 0; i < binding.count; ++i) {
        const RmiMultiGetBindingItem &item = binding.items[i];
        if (!representation_known(item.representation))
            return RmiCodecStatus::INVALID;
        if (!representation_supported(item.representation))
            return RmiCodecStatus::UNSUPPORTED;
        if (!rmi_get_type_valid(item.type_flags))
            return RmiCodecStatus::INVALID;
        if (item.type_flags != static_cast<uint8_t>(RmiGetType::ACTUAL))
            return RmiCodecStatus::UNSUPPORTED;
        if (item.representation == Representation::TEXT) {
            if (item.text_capacity == 0)
                return RmiCodecStatus::INVALID;
        } else if (item.text_capacity != 0) {
            return RmiCodecStatus::INVALID;
        }
    }

    std::size_t index = 0;
    while (index < binding.count) {
        const RmiMultiGetBindingItem &first = binding.items[index];
        std::size_t group_items = 0;
        while (index + group_items < binding.count) {
            const RmiMultiGetBindingItem &candidate = binding.items[index + group_items];
            if (candidate.unit != first.unit || candidate.subunit != first.subunit ||
                candidate.type_flags != first.type_flags)
                break;
            ++group_items;
        }
        if (group_items > 15)
            return RmiCodecStatus::UNSUPPORTED;
        index += group_items;
    }
    return RmiCodecStatus::OK;
}

// Multi-GET request:
//   02 GroupCount { Unit SubUnit TypeAndCount Property[count] } * GroupCount
// The response is the untagged concatenation of values in binding order. This
// pure encoder allocates no storage and applies no selected batch/wire-group
// capacity or non-empty policy; the caller supplies the buffer capacity and the
// protocol 256-byte assembly limit still applies. Failures do not modify output.
inline RmiCodecStatus encode_rmi_multi_get(const RmiMultiGetBinding &binding, uint8_t *output,
                                           std::size_t capacity, std::size_t &written) {
    written = 0;
    if (output == nullptr)
        return RmiCodecStatus::INVALID;
    const RmiCodecStatus binding_status = rmi_multi_get_binding_status(binding);
    if (binding_status != RmiCodecStatus::OK)
        return binding_status;
    if (capacity < 2)
        return RmiCodecStatus::TOO_LARGE;

    std::size_t position = 2;
    std::size_t group_count = 0;
    std::size_t index = 0;
    while (index < binding.count) {
        const RmiMultiGetBindingItem &first = binding.items[index];
        std::size_t group_items = 0;
        while (index + group_items < binding.count) {
            const RmiMultiGetBindingItem &candidate = binding.items[index + group_items];
            if (candidate.unit != first.unit || candidate.subunit != first.subunit ||
                candidate.type_flags != first.type_flags)
                break;
            ++group_items;
        }
        if (group_count == 255)
            return RmiCodecStatus::TOO_LARGE;
        const std::size_t group_bytes = 3 + group_items;
        if (group_bytes > capacity - position || group_bytes > RMI_MAX_PAYLOAD - position)
            return RmiCodecStatus::TOO_LARGE;
        position += group_bytes;
        ++group_count;
        index += group_items;
    }

    output[0] = static_cast<uint8_t>(RmiOpcode::MULTI_GET);
    output[1] = static_cast<uint8_t>(group_count);
    std::size_t write_position = 2;
    index = 0;
    while (index < binding.count) {
        const RmiMultiGetBindingItem &first = binding.items[index];
        std::size_t group_items = 0;
        while (index + group_items < binding.count) {
            const RmiMultiGetBindingItem &candidate = binding.items[index + group_items];
            if (candidate.unit != first.unit || candidate.subunit != first.subunit ||
                candidate.type_flags != first.type_flags)
                break;
            ++group_items;
        }
        output[write_position++] = first.unit;
        output[write_position++] = first.subunit;
        output[write_position++] = uint8_t(first.type_flags | uint8_t(group_items));
        for (std::size_t i = 0; i < group_items; ++i)
            output[write_position++] = binding.items[index + i].property;
        index += group_items;
    }
    written = write_position;
    return RmiCodecStatus::OK;
}

// Decodes a multi-GET reply against the exact binding that produced it. Values
// are decoded once in binding order with exact consumed offsets; TEXT consumes
// its NUL-inclusive bytes and allows the next member to begin immediately after.
// The whole body must be consumed and every member must decode. There is no
// partial success or per-member status: any failure leaves `result` unchanged.
inline RmiCodecStatus decode_rmi_multi_get_reply(const RmiMultiGetBinding &binding,
                                                 const uint8_t *payload, std::size_t length,
                                                 RmiMultiGetResult &result) {
    if (payload == nullptr)
        return RmiCodecStatus::INVALID;
    if (length > RMI_MAX_PAYLOAD)
        return RmiCodecStatus::TOO_LARGE;
    const RmiCodecStatus binding_status = rmi_multi_get_binding_status(binding);
    if (binding_status != RmiCodecStatus::OK)
        return binding_status;
    if (binding.count == 0) {
        if (length != 0)
            return RmiCodecStatus::INVALID;
        result.count = 0;
        return RmiCodecStatus::OK;
    }
    if (result.items == nullptr)
        return RmiCodecStatus::INVALID;
    if (result.capacity < binding.count)
        return RmiCodecStatus::TOO_LARGE;

    // Pass 1: validate every member and exact total consumption without writing
    // caller-visible result entries.
    std::size_t offset = 0;
    for (std::size_t i = 0; i < binding.count; ++i) {
        const RmiMultiGetBindingItem &item = binding.items[i];
        const std::size_t remaining = length - offset;
        RepresentationValue value;
        DecodeStatus decoded;
        if (item.representation == Representation::TEXT) {
            decoded = decode_representation(item.representation, payload + offset, remaining,
                                            item.text_capacity, value);
        } else {
            const std::size_t width = representation_width(item.representation);
            if (remaining < width)
                return RmiCodecStatus::INVALID;
            decoded = decode_representation(item.representation, payload + offset, width, 0, value);
        }
        if (decoded != DecodeStatus::OK)
            return rmi_status_from_decode(decoded);
        if (value.encoded_length == 0 || value.encoded_length > remaining)
            return RmiCodecStatus::INVALID;
        offset += value.encoded_length;
    }
    if (offset != length)
        return RmiCodecStatus::INVALID;

    // Pass 2: deterministic fill after the complete body is proven valid.
    offset = 0;
    for (std::size_t i = 0; i < binding.count; ++i) {
        const RmiMultiGetBindingItem &item = binding.items[i];
        const std::size_t remaining = length - offset;
        RepresentationValue value;
        DecodeStatus decoded;
        if (item.representation == Representation::TEXT) {
            decoded = decode_representation(item.representation, payload + offset, remaining,
                                            item.text_capacity, value);
        } else {
            decoded = decode_representation(item.representation, payload + offset,
                                            representation_width(item.representation), 0, value);
        }
        if (decoded != DecodeStatus::OK || value.encoded_length == 0 ||
            value.encoded_length > remaining)
            return RmiCodecStatus::INVALID;
        RmiMultiGetItemResult &entry = result.items[i];
        entry.unit = item.unit;
        entry.subunit = item.subunit;
        entry.property = item.property;
        entry.representation = item.representation;
        entry.value = value;
        entry.encoded_offset = offset;
        offset += value.encoded_length;
    }
    result.count = binding.count;
    return RmiCodecStatus::OK;
}

}  // namespace zehnder_comfoair_q
