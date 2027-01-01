#pragma once

// Established representation selectors 0x00..0x0B.
//
// This optional read header is standard C++ only. Read decoding and reported
// state use these types; the separate numeric PDO cache does not include them.
// It must not depend on
// ESPHome, entities, CAN drivers or clocks.
//
// One selector has exactly one declared width and signedness. Unknown selectors
// are rejected; a type is never inferred from payload length. There is no float
// selector and no length-prefixed byte-array selector, so no floating-point or
// arbitrary-buffer wire type is introduced here.
//
// Selector semantics:
//   0x00 BOOL     1 byte, normalised per context (see DecodeContext)
//   0x01 UINT8    1 byte
//   0x02 UINT16   2 bytes, little endian
//   0x03 UINT32   4 bytes, little endian
//   0x04 UINT64   8 bytes, little endian
//   0x05 INT8     1 byte, two's complement
//   0x06 INT16    2 bytes, little endian, two's complement
//   0x07 INT32    4 bytes, little endian, two's complement
//   0x08 INT64    8 bytes, little endian, two's complement
//   0x09 TEXT     bounded NUL-terminated text; the caller declares capacity
//   0x0A TIME     4 bytes, little endian; raw time-like value, meaning unresolved
//   0x0B VERSION  4 bytes, little endian; raw version-like value, meaning unresolved
//
// BOOL is the only context-dependent selector. PDO definitions declare an exact
// registered payload and the existing production path treats BOOL as canonical
// 0/1, so PDO decoding rejects other bytes instead of inventing a transform.
// The RMI representation parser normalises any non-zero byte to true, which is
// the accepted RMI-level selector rule.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace zehnder_comfoair_q {

// Largest bounded text resource shared by the store and the codec. A definition
// may declare a smaller capacity; exceeding it is always an error, never a
// silent truncation.
#ifndef ZEHNDER_READ_TEXT_CAPACITY
#define ZEHNDER_READ_TEXT_CAPACITY 0
#endif
inline constexpr std::size_t REPRESENTATION_MAX_TEXT = ZEHNDER_READ_TEXT_CAPACITY;

enum class Representation : uint8_t {
    BOOL = 0x00,
    UINT8 = 0x01,
    UINT16 = 0x02,
    UINT32 = 0x03,
    UINT64 = 0x04,
    INT8 = 0x05,
    INT16 = 0x06,
    INT32 = 0x07,
    INT64 = 0x08,
    TEXT = 0x09,
    TIME = 0x0A,
    VERSION = 0x0B,
    UNKNOWN = 0xFF,
};

// Decode context selects the established BOOL rule. All other selectors decode
// identically in both contexts.
enum class DecodeContext : uint8_t {
    PDO,
    RMI,
};

enum class DecodeStatus : uint8_t {
    OK,
    UNKNOWN_REPRESENTATION,
    WIDTH_MISMATCH,
    INVALID_VALUE,
    TEXT_UNSUPPORTED,
    TEXT_TOO_LONG,
    TEXT_UNTERMINATED,
};

enum class EncodeStatus : uint8_t {
    OK,
    UNKNOWN_REPRESENTATION,
    INVALID_VALUE,
    TOO_LARGE,
};

inline bool representation_known(Representation representation) {
    return static_cast<uint8_t>(representation) <= 0x0B;
}

inline bool representation_is_text(Representation representation) {
    return representation == Representation::TEXT;
}

inline bool representation_is_signed(Representation representation) {
    return representation == Representation::INT8 || representation == Representation::INT16 ||
           representation == Representation::INT32 || representation == Representation::INT64;
}

inline bool representation_is_fixed_width(Representation representation) {
    return representation_known(representation) && !representation_is_text(representation);
}

// Declared wire width in bytes. TEXT has no fixed width and returns 0.
inline std::size_t representation_width(Representation representation) {
    switch (representation) {
        case Representation::BOOL:
        case Representation::UINT8:
        case Representation::INT8:
            return 1;
        case Representation::UINT16:
        case Representation::INT16:
            return 2;
        case Representation::UINT32:
        case Representation::TIME:
        case Representation::VERSION:
        case Representation::INT32:
            return 4;
        case Representation::UINT64:
        case Representation::INT64:
            return 8;
        case Representation::TEXT:
        case Representation::UNKNOWN:
            return 0;
    }
    return 0;
}

// Exact integer wire value. `raw` keeps the full bit pattern; signed values are
// stored sign-extended to 64 bits. There is no floating-point cache.
struct WireValue {
    uint64_t raw = 0;
    bool is_signed = false;

    int64_t signed_value() const {
        // Avoid an out-of-range unsigned-to-signed cast at the INT64 boundary.
        return raw <= uint64_t(INT64_MAX) ? int64_t(raw) : -1 - int64_t(~raw);
    }
};

// One decoded or to-be-encoded representation value. For TEXT only `text` and
// `text_length` are meaningful; for fixed-width representations only `numeric`.
struct RepresentationValue {
    Representation representation = Representation::UNKNOWN;
    WireValue numeric{};
    char text[REPRESENTATION_MAX_TEXT + 1] = {};
    uint8_t text_length = 0;
    // Number of wire bytes consumed/produced for this value. TEXT includes its
    // terminating NUL; fixed-width representations use their declared width.
    uint8_t encoded_length = 0;
};

inline uint64_t representation_low_mask(std::size_t width) {
    return width >= 8 ? UINT64_MAX : (uint64_t(1) << (width * 8)) - 1;
}

// True when `value` is a canonical representation of the declared type: the
// declared replay width, matching signedness, no stray high bits and proper sign
// extension. This validates, it does not repair.
inline bool representation_value_fits(Representation representation, const WireValue &value) {
    const std::size_t width = representation_width(representation);
    if (width == 0 || value.is_signed != representation_is_signed(representation))
        return false;
    if (representation == Representation::BOOL)
        return value.raw <= 1;
    if (width == 8)
        return true;

    const uint64_t low_mask = representation_low_mask(width);
    if (!value.is_signed)
        return (value.raw & ~low_mask) == 0;

    const uint64_t sign_bit = uint64_t(1) << (width * 8 - 1);
    const uint64_t upper = value.raw & ~low_mask;
    return upper == ((value.raw & sign_bit) != 0 ? ~low_mask : 0);
}

// Decodes exactly one fixed-width value or one bounded NUL-terminated text
// payload. TEXT requires `text_capacity` in 1..REPRESENTATION_MAX_TEXT and a NUL
// inside both the payload and the capacity; a longer or unterminated text is
// rejected. Fixed-width payloads must have exactly the declared width.
inline DecodeStatus decode_representation(Representation representation, DecodeContext context,
                                          const uint8_t *data, std::size_t length,
                                          std::size_t text_capacity, RepresentationValue &output) {
    if (!representation_known(representation))
        return DecodeStatus::UNKNOWN_REPRESENTATION;

    RepresentationValue result;
    result.representation = representation;

    if (representation == Representation::TEXT) {
        if (text_capacity == 0 || text_capacity > REPRESENTATION_MAX_TEXT)
            return DecodeStatus::TEXT_UNSUPPORTED;
        if (data == nullptr || length == 0)
            return DecodeStatus::TEXT_UNTERMINATED;
        std::size_t terminator = 0;
        while (terminator < length && data[terminator] != 0)
            ++terminator;
        if (terminator == length)
            return DecodeStatus::TEXT_UNTERMINATED;
        if (terminator >= text_capacity)
            return DecodeStatus::TEXT_TOO_LONG;
        for (std::size_t i = 0; i < terminator; ++i)
            result.text[i] = static_cast<char>(data[i]);
        result.text[terminator] = '\0';
        result.text_length = uint8_t(terminator);
        result.encoded_length = uint8_t(terminator + 1);
        output = result;
        return DecodeStatus::OK;
    }

    const std::size_t width = representation_width(representation);
    if (data == nullptr || length != width)
        return DecodeStatus::WIDTH_MISMATCH;

    if (representation == Representation::BOOL) {
        if (context == DecodeContext::PDO && data[0] > 1)
            return DecodeStatus::INVALID_VALUE;
        result.numeric.raw = data[0] != 0 ? 1 : 0;
        result.numeric.is_signed = false;
        result.encoded_length = 1;
        output = result;
        return DecodeStatus::OK;
    }

    uint64_t raw = 0;
    for (std::size_t i = 0; i < width; ++i)
        raw |= uint64_t(data[i]) << (8 * i);
    const bool is_signed = representation_is_signed(representation);
    if (is_signed && width < 8 && (raw & (uint64_t(1) << (width * 8 - 1))) != 0)
        raw |= UINT64_MAX << (width * 8);
    result.numeric.raw = raw;
    result.numeric.is_signed = is_signed;
    result.encoded_length = uint8_t(width);
    // TIME and VERSION are unsigned four-byte raw values; their meaning is not
    // established beyond the wire representation.
    output = result;
    return DecodeStatus::OK;
}

// Encodes one canonical value. Fixed-width values must be canonical; TEXT must
// be terminated within the destination capacity and contain no embedded NUL.
inline EncodeStatus encode_representation(Representation representation, const RepresentationValue &value,
                                          uint8_t *output, std::size_t capacity, std::size_t &written) {
    written = 0;
    if (!representation_known(representation) || value.representation != representation)
        return EncodeStatus::UNKNOWN_REPRESENTATION;

    if (representation == Representation::TEXT) {
        if (output == nullptr || std::size_t(value.text_length) + 1 > capacity)
            return EncodeStatus::TOO_LARGE;
        if (value.text_length > REPRESENTATION_MAX_TEXT)
            return EncodeStatus::INVALID_VALUE;
        if (value.text_length != 0 && std::memchr(value.text, '\0', value.text_length) != nullptr)
            return EncodeStatus::INVALID_VALUE;
        for (std::size_t i = 0; i < value.text_length; ++i)
            output[i] = static_cast<uint8_t>(value.text[i]);
        output[value.text_length] = 0;
        written = std::size_t(value.text_length) + 1;
        return EncodeStatus::OK;
    }

    const std::size_t width = representation_width(representation);
    if (output == nullptr || capacity < width)
        return EncodeStatus::TOO_LARGE;
    if (!representation_value_fits(representation, value.numeric))
        return EncodeStatus::INVALID_VALUE;
    const uint64_t raw = value.numeric.raw;
    for (std::size_t i = 0; i < width; ++i)
        output[i] = uint8_t((raw >> (8 * i)) & 0xFF);
    written = width;
    return EncodeStatus::OK;
}

}  // namespace zehnder_comfoair_q
