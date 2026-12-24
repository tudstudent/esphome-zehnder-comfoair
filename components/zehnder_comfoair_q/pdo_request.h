#pragma once

// Checked PDO solicitation identity. This is the separate active-request
// contract, not the passive receive role and not an RPDO data write. Only rows
// with an established operation may produce an RTR request; every other known
// row keeps its receive/input definition but fails closed here.

#include <cstddef>
#include <cstdint>

#include "pdo_decode.h"

namespace zehnder_comfoair_q {

inline constexpr uint16_t PDO_REQUEST_ENDPOINT_MAX = 0x3FFF;
inline constexpr uint8_t PDO_REQUEST_NODE_MIN = 1;
inline constexpr uint8_t PDO_REQUEST_NODE_MAX = 0x3F;
inline constexpr uint32_t PDO_REQUEST_FAMILY_BIT = 0x10000000u;

// The delivered protocol contract places requests in group 1. The accepted
// request evidence and all advertised polling operations use this group.
inline constexpr uint8_t PDO_REQUEST_GROUP = 1;

enum class PdoRequestStatus : uint8_t {
    OK,
    CONTRACT_UNAVAILABLE,
    INVALID_ARGUMENT,
    INVALID_ENDPOINT,
    INVALID_NODE,
    UNKNOWN_ENDPOINT,
    UNREGISTERED,
    INPUT_ONLY,
    NO_ESTABLISHED_OPERATION,
    AVAILABILITY_UNKNOWN,
    INVALID_DEFINITION,
    CONFIGURATION_LOCKED,
};

enum PdoRequestFlags : uint8_t {
    PDO_REQUEST_REGISTERED = 1u << 0,
    PDO_REQUEST_RECEIVE_ROLE = 1u << 1,
    PDO_REQUEST_ESTABLISHED = 1u << 2,
    PDO_REQUEST_COMFOCOOL = 1u << 3,
};

// One build-time catalogue row. The definition is a fact projection, not an
// operation grant: PDO_REQUEST_ESTABLISHED is set only for the accepted polling
// operations. A registered/passive/typed row without that bit is denied.
struct PdoRequestDefinition {
    uint16_t endpoint_id = 0;
    uint8_t group_set = 0;
    PdoType type = PdoType::NONE;
    uint8_t registered_length = 0;
    uint8_t flags = 0;
};

inline bool pdo_request_definition_valid(const PdoRequestDefinition &definition) {
    if (definition.endpoint_id > PDO_REQUEST_ENDPOINT_MAX ||
        definition.group_set != PDO_REQUEST_GROUP)
        return false;
    const bool registered = (definition.flags & PDO_REQUEST_REGISTERED) != 0;
    const bool receive_role = (definition.flags & PDO_REQUEST_RECEIVE_ROLE) != 0;
    const bool established = (definition.flags & PDO_REQUEST_ESTABLISHED) != 0;
    const bool comfocool = (definition.flags & PDO_REQUEST_COMFOCOOL) != 0;
    if (!registered) {
        return definition.type == PdoType::NONE && definition.registered_length == 0 &&
               !receive_role && !established && !comfocool;
    }
    if (pdo_type_size(definition.type) == 0 ||
        definition.registered_length != pdo_type_size(definition.type))
        return false;
    if (!receive_role && established)
        return false;
    if (comfocool && established)
        return false;
    return true;
}

inline const PdoRequestDefinition *pdo_request_find(
    const PdoRequestDefinition *definitions, std::size_t count, uint16_t endpoint_id) {
    if (definitions == nullptr)
        return nullptr;
    for (std::size_t i = 0; i < count; ++i)
        if (definitions[i].endpoint_id == endpoint_id)
            return &definitions[i];
    return nullptr;
}

// A complete request table is immutable configuration. Reject duplicates and
// malformed fact projections before the component can use them.
inline bool pdo_request_table_valid(const PdoRequestDefinition *definitions,
                                    std::size_t count) {
    if (definitions == nullptr || count == 0)
        return false;
    for (std::size_t i = 0; i < count; ++i) {
        if (!pdo_request_definition_valid(definitions[i]))
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if (definitions[i].endpoint_id == definitions[j].endpoint_id)
                return false;
    }
    return true;
}

// Pure checked request identity builder. Range, known row, registration,
// receive role, declared type/width, availability condition and the explicit
// established operation are checked before any identifier is produced.
inline PdoRequestStatus pdo_request_can_id(
    const PdoRequestDefinition *definitions, std::size_t count, uint16_t endpoint_id,
    uint8_t node, uint32_t &can_id) {
    if (definitions == nullptr || count == 0)
        return PdoRequestStatus::CONTRACT_UNAVAILABLE;
    if (endpoint_id > PDO_REQUEST_ENDPOINT_MAX)
        return PdoRequestStatus::INVALID_ENDPOINT;
    if (node < PDO_REQUEST_NODE_MIN || node > PDO_REQUEST_NODE_MAX)
        return PdoRequestStatus::INVALID_NODE;
    const PdoRequestDefinition *definition =
        pdo_request_find(definitions, count, endpoint_id);
    if (definition == nullptr)
        return PdoRequestStatus::UNKNOWN_ENDPOINT;
    if (!pdo_request_definition_valid(*definition))
        return PdoRequestStatus::INVALID_DEFINITION;
    if ((definition->flags & PDO_REQUEST_REGISTERED) == 0)
        return PdoRequestStatus::UNREGISTERED;
    if ((definition->flags & PDO_REQUEST_RECEIVE_ROLE) == 0)
        return PdoRequestStatus::INPUT_ONLY;
    if ((definition->flags & PDO_REQUEST_COMFOCOOL) != 0)
        return PdoRequestStatus::AVAILABILITY_UNKNOWN;
    if ((definition->flags & PDO_REQUEST_ESTABLISHED) == 0)
        return PdoRequestStatus::NO_ESTABLISHED_OPERATION;

    const uint32_t identifier =
        (uint32_t(endpoint_id) << 14) | (uint32_t(definition->group_set) << 6) | node;
    // The accepted endpoint maximum already keeps the family bit clear. Keep the
    // explicit guard so a malformed table cannot silently build an RMI id.
    if ((identifier & PDO_REQUEST_FAMILY_BIT) != 0)
        return PdoRequestStatus::INVALID_ENDPOINT;
    can_id = identifier;
    return PdoRequestStatus::OK;
}

// Validate a complete ordered list before a caller mutates any configuration.
// Returns the first failure; the caller keeps its previous list on failure.
inline PdoRequestStatus pdo_request_validate_ids(
    const PdoRequestDefinition *definitions, std::size_t count,
    const uint16_t *request_ids, std::size_t request_count, uint8_t node) {
    if (request_ids == nullptr && request_count != 0)
        return PdoRequestStatus::INVALID_ARGUMENT;
    // The node contract applies to the complete list, including an empty list
    // whose representation has no entries to run through the per-entry builder.
    if (node < PDO_REQUEST_NODE_MIN || node > PDO_REQUEST_NODE_MAX)
        return PdoRequestStatus::INVALID_NODE;
    for (std::size_t i = 0; i < request_count; ++i) {
        uint32_t ignored = 0;
        const PdoRequestStatus status = pdo_request_can_id(
            definitions, count, request_ids[i], node, ignored);
        if (status != PdoRequestStatus::OK)
            return status;
    }
    return PdoRequestStatus::OK;
}

}  // namespace zehnder_comfoair_q
