#pragma once
#include "rmi_read.h"

namespace zehnder_comfoair_q {
struct RmiSetRequest {
    uint8_t unit = 0, subunit = 0, property = 0;
    Representation representation = Representation::UNKNOWN;
};

// SET has no on-wire type byte; use the selected declared representation.
inline RmiCodecStatus encode_rmi_set(const RmiSetRequest &request, const RepresentationValue &value,
                                    uint8_t *output, std::size_t capacity, std::size_t &written) {
    written = 0;
    if (!output || value.representation != request.representation ||
        !representation_is_fixed_width(request.representation)) return RmiCodecStatus::INVALID;
    if (capacity < 4) return RmiCodecStatus::TOO_LARGE;
    std::size_t value_length = 0;
    if (encode_representation(request.representation, value, output + 4, capacity - 4, value_length) != EncodeStatus::OK)
        return RmiCodecStatus::INVALID;
    output[0] = 0x03;
    output[1] = request.unit; output[2] = request.subunit; output[3] = request.property;
    written = 4 + value_length;
    return RmiCodecStatus::OK;
}
}
