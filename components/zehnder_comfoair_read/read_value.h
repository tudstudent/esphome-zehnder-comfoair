#pragma once

#include <cstddef>
#include <cstdint>

#include "../zehnder_comfoair_q/representation.h"

namespace zehnder_comfoair_q {
// Transient executor-retained result: canonical P2 decoded shape plus exact
// offsets into the completed reply buffer. P5 owns these session-buffer
// materialization helpers only; pure representation/TEXT/member decoding stays
// in the accepted P2 codec. No text copy is retained in this DTO and the store
// copies exact encoded bytes from the session buffer before release.
struct ValidatedReadValue {
    Representation representation = Representation::UNKNOWN;
    WireValue numeric{};
    std::size_t encoded_offset = 0;
    std::size_t encoded_length = 0;
    std::size_t text_length = 0;
};

inline ValidatedReadValue retain_read_value(const RepresentationValue &value, std::size_t offset) {
    ValidatedReadValue retained;
    retained.representation = value.representation;
    retained.numeric = value.numeric;
    retained.encoded_offset = offset;
    retained.encoded_length = value.encoded_length;
    retained.text_length = value.text_length;
    return retained;
}

// Returns the canonical borrowed P2 view into the retained executor buffer.
// The returned `encoded` pointer borrows `encoded + value.encoded_offset` and is
// valid only while that buffer/session remains alive (for example during the
// immediate store commit before release). It never reparses text or wire bytes.
inline RepresentationValue copy_read_value(const ValidatedReadValue &value, const uint8_t *encoded) {
    RepresentationValue result;
    result.representation = value.representation;
    result.numeric = value.numeric;
    result.encoded = encoded != nullptr ? encoded + value.encoded_offset : nullptr;
    result.encoded_length = value.encoded_length;
    result.text_length = value.text_length;
    return result;
}
}  // namespace zehnder_comfoair_q
