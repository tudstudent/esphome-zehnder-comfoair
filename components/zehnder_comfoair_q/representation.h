#pragma once

// Shared pure representation contract for the established Zehnder wire types.
//
// The selector codes, declared widths, signedness and byte order match the
// R1.10.0 protocol representation table. A selector always determines the
// required width; a payload length never determines a type.
//
// Adopted decode support in this foundation:
//   0x00 BOOL      1 byte, any non-zero octet normalizes to canonical unsigned 1
//   0x01 UINT8     1 byte, unsigned
//   0x02 UINT16    2 bytes, little-endian, unsigned
//   0x03 UINT32    4 bytes, little-endian, unsigned
//   0x04 UINT64    8 bytes, little-endian, unsigned
//   0x05 INT8      1 byte, two's complement, sign-extended to 64 bits
//   0x06 INT16     2 bytes, little-endian, two's complement, sign-extended
//   0x08 INT64     8 bytes, little-endian, two's complement
//   0x09 TEXT      NUL-terminated bytes; the caller supplies the capacity bound
//   0x0B VERSION   4 bytes, little-endian raw unsigned value; meaning unresolved
//
// The firmware representation table also defines 0x07 INT32 (width 4,
// little-endian signed) and 0x0A TIME (width 4, little-endian unsigned raw
// layout). Neither selector is used by an adopted PDO, property declaration or
// read operation in this cut, so decoding them is explicitly unsupported rather
// than guessed or silently treated as another type. Semantic TIME or VERSION
// display is not established by four raw bytes. Canonical value-to-wire encoding
// is not adopted here because there is no real typed-value sender yet; this
// header grants no write, permission or traffic behavior.
//
// This header is standard C++ only: no ESPHome, CAN, entity, store or clock
// dependency. Decoded bytes are a borrowed view into the caller's input buffer;
// retain a copy when the bytes must outlive that buffer.

#include <cstddef>
#include <cstdint>

namespace zehnder_comfoair_q {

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

enum class DecodeStatus : uint8_t {
    OK,
    UNKNOWN_REPRESENTATION,
    UNSUPPORTED_REPRESENTATION,
    WIDTH_MISMATCH,
    TEXT_UNSUPPORTED,
    TEXT_TOO_LONG,
    TEXT_UNTERMINATED,
};

struct WireValue {
    uint64_t raw = 0;
    bool is_signed = false;

    int64_t signed_value() const {
        // Avoid an out-of-range unsigned-to-signed cast at the INT64 boundary.
        return raw <= uint64_t(INT64_MAX) ? int64_t(raw) : -1 - int64_t(~raw);
    }
};

// Tagged decoded value. For TEXT, `encoded_length` includes the terminating NUL,
// `text_length` excludes it, and `encoded` points at the first text byte. For
// fixed-width values, `encoded_length` is the declared width and `text_length`
// is zero. `encoded` is borrowed from the decode input for the input's lifetime.
struct RepresentationValue {
    Representation representation = Representation::UNKNOWN;
    WireValue numeric{};
    const uint8_t *encoded = nullptr;
    std::size_t encoded_length = 0;
    std::size_t text_length = 0;
};

// True for every established selector code in the firmware representation table,
// including selectors whose decoding is not adopted by this cut.
inline bool representation_known(Representation representation) {
    return static_cast<uint8_t>(representation) <= 0x0B;
}

// True only for selectors whose exact decode contract is implemented here.
inline bool representation_supported(Representation representation) {
    switch (representation) {
        case Representation::BOOL:
        case Representation::UINT8:
        case Representation::UINT16:
        case Representation::UINT32:
        case Representation::UINT64:
        case Representation::INT8:
        case Representation::INT16:
        case Representation::INT64:
        case Representation::TEXT:
        case Representation::VERSION:
            return true;
        default:
            return false;
    }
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

// Declared wire width in bytes. TEXT and UNKNOWN return zero; fixed-width
// selectors return their established width even when decoding is not adopted.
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
        case Representation::INT32:
        case Representation::TIME:
        case Representation::VERSION:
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

inline uint64_t representation_low_mask(std::size_t width) {
    return width >= 8 ? UINT64_MAX : (uint64_t(1) << (width * 8)) - 1;
}

// True when `value` is canonical for the declared fixed-width selector: matching
// signedness, no stray high bits and proper sign extension. This validates; it
// does not repair. TEXT is not a fixed-width canonical numeric value.
inline bool representation_value_fits(Representation representation, const WireValue &value) {
    if (!representation_supported(representation))
        return false;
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

// Decodes one fixed-width value or one bounded NUL-terminated text value.
//
// Fixed-width input must have exactly the declared width. BOOL accepts every
// one-byte value: 00 -> canonical unsigned 0, every non-zero octet -> canonical
// unsigned 1, while the original bytes stay available through `encoded`.
//
// TEXT requires a caller-supplied NUL-inclusive `text_capacity` greater than
// zero and a NUL at an index below both `length` and `text_capacity`. The
// established firmware text reader may truncate and drain; this pure host codec
// instead rejects over-budget or unterminated text rather than guessing a
// boundary. Bytes consumed include the NUL and never include bytes after it, so
// an untagged multi-member parser can advance by `encoded_length` while a
// complete single-value parser separately rejects trailing bytes.
//
// Every failure leaves `output` unchanged.
inline DecodeStatus decode_representation(Representation representation, const uint8_t *data,
                                          std::size_t length, std::size_t text_capacity,
                                          RepresentationValue &output) {
    if (!representation_known(representation))
        return DecodeStatus::UNKNOWN_REPRESENTATION;
    if (!representation_supported(representation))
        return DecodeStatus::UNSUPPORTED_REPRESENTATION;

    RepresentationValue result;
    result.representation = representation;

    if (representation == Representation::TEXT) {
        if (text_capacity == 0)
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
        result.encoded = data;
        result.encoded_length = terminator + 1;
        result.text_length = terminator;
        output = result;
        return DecodeStatus::OK;
    }

    const std::size_t width = representation_width(representation);
    if (data == nullptr || length != width)
        return DecodeStatus::WIDTH_MISMATCH;

    if (representation == Representation::BOOL) {
        result.numeric.raw = data[0] != 0 ? 1 : 0;
        result.numeric.is_signed = false;
        result.encoded = data;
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
    result.encoded = data;
    result.encoded_length = width;
    output = result;
    return DecodeStatus::OK;
}

}  // namespace zehnder_comfoair_q
