#pragma once
#include "representation.h"

namespace zehnder_comfoair_q {
struct ReadSource {
    uint8_t peer = 0, unit = 0, subunit = 0, property = 0;
    bool operator==(const ReadSource &other) const {
        return peer == other.peer && unit == other.unit && subunit == other.subunit && property == other.property;
    }
};

// Decoder-owned member boundaries; no second text copy or scan is required.
struct ValidatedReadValue {
    Representation representation = Representation::UNKNOWN;
    WireValue numeric{};
    uint16_t encoded_offset = 0;
    uint16_t encoded_length = 0;
    uint8_t text_length = 0;
};
inline ValidatedReadValue retain_read_value(const RepresentationValue &value, uint16_t offset) {
    return {value.representation, value.numeric, offset, value.encoded_length, value.text_length};
}
// Copies an already validated result for the public pure codec result API.
// Encoded text is copied at retained boundaries, never parsed again.
inline RepresentationValue copy_read_value(const ValidatedReadValue &value, const uint8_t *encoded) {
    RepresentationValue result;
    result.representation = value.representation;
    result.numeric = value.numeric;
    result.encoded_length = uint8_t(value.encoded_length);
    result.text_length = value.text_length;
    if (value.representation == Representation::TEXT)
        for (std::size_t i = 0; i <= value.text_length; ++i)
            result.text[i] = static_cast<char>(encoded[value.encoded_offset + i]);
    return result;
}
}
