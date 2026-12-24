// Pure checked PDO request identity checks. No ESPHome, CAN driver or traffic.
#include "pdo_request.h"

#include <cstdint>
#include <cstdio>

using namespace zehnder_comfoair_q;

static int failures = 0;

static void check(bool ok, const char *contract) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", contract);
    if (!ok)
        ++failures;
}

static PdoRequestDefinition row(uint16_t endpoint, PdoType type, uint8_t width,
                                uint8_t flags) {
    PdoRequestDefinition definition{};
    definition.endpoint_id = endpoint;
    definition.group_set = 1;
    definition.type = type;
    definition.registered_length = width;
    definition.flags = flags;
    return definition;
}

int main() {
    constexpr uint8_t REG = PDO_REQUEST_REGISTERED;
    constexpr uint8_t RX = PDO_REQUEST_RECEIVE_ROLE;
    constexpr uint8_t OP = PDO_REQUEST_ESTABLISHED;
    constexpr uint8_t COOL = PDO_REQUEST_COMFOCOOL;

    const PdoRequestDefinition definitions[] = {
        row(16, PdoType::UINT8, 1, REG | RX | OP),
        row(81, PdoType::UINT32, 4, REG | RX | OP),
        row(230, PdoType::UINT64, 8, REG | RX | OP),
        row(784, PdoType::UINT8, 1, REG | COOL),
        row(1024, PdoType::UINT16, 2, REG),
        row(1056, PdoType::NONE, 0, 0),
        row(1281, PdoType::UINT16, 2, REG | RX),
        row(1304, PdoType::BOOL, 1, REG | RX),
    };
    constexpr std::size_t count = sizeof(definitions) / sizeof(definitions[0]);

    uint32_t can_id = 0;
    check(pdo_request_table_valid(definitions, count), "request table validates once");
    check(pdo_request_can_id(definitions, count, 16, 0x2a, can_id) ==
              PdoRequestStatus::OK &&
              can_id == ((16u << 14) | 0x40 | 0x2a),
          "established low endpoint builds extended group1 request id");
    check((can_id & PDO_REQUEST_FAMILY_BIT) == 0, "request keeps bit28 clear");
    check(pdo_request_can_id(definitions, count, 81, 1, can_id) ==
              PdoRequestStatus::OK &&
              can_id == ((81u << 14) | 0x40 | 1),
          "direct request identity uses the supplied node");
    check(pdo_request_can_id(definitions, count, 230, 0x3f, can_id) ==
              PdoRequestStatus::OK && (can_id & 0x3f) == 0x3f,
          "node maximum 0x3F is accepted");
    check(pdo_request_can_id(definitions, count, 16, 1, can_id) ==
              PdoRequestStatus::OK && (can_id & 0x3f) == 1,
          "node minimum 1 is accepted");
    check(pdo_request_can_id(definitions, count, 16, 0, can_id) ==
              PdoRequestStatus::INVALID_NODE,
          "node zero is not an admitted request node");

    check(pdo_request_can_id(definitions, count, 1281, 1, can_id) ==
              PdoRequestStatus::NO_ESTABLISHED_OPERATION,
          "registered high TPDO alone is not a solicitation grant");
    check(pdo_request_can_id(definitions, count, 1024, 1, can_id) ==
              PdoRequestStatus::INPUT_ONLY,
          "RPDO input-only row is not a request grant");
    check(pdo_request_can_id(definitions, count, 1056, 1, can_id) ==
              PdoRequestStatus::UNREGISTERED,
          "unregistered row fails closed");
    check(pdo_request_can_id(definitions, count, 784, 1, can_id) ==
              PdoRequestStatus::INPUT_ONLY,
          "conditional input-only row fails closed");
    check(pdo_request_can_id(definitions, count, 999, 1, can_id) ==
              PdoRequestStatus::UNKNOWN_ENDPOINT,
          "unknown endpoint fails closed");
    check(pdo_request_can_id(definitions, count, 0x4000, 1, can_id) ==
              PdoRequestStatus::INVALID_ENDPOINT,
          "bit28 endpoint boundary is rejected before lookup");
    check(pdo_request_can_id(definitions, count, 16, 0x40, can_id) ==
              PdoRequestStatus::INVALID_NODE,
          "node above 0x3F is rejected");
    check(pdo_request_can_id(nullptr, 0, 16, 1, can_id) ==
              PdoRequestStatus::CONTRACT_UNAVAILABLE,
          "missing request contract fails closed");

    const PdoRequestDefinition boundary[] = {
        row(0x3fff, PdoType::UINT8, 1, REG | RX | OP),
    };
    check(pdo_request_can_id(boundary, 1, 0x3fff, 0x2a, can_id) ==
              PdoRequestStatus::OK &&
              can_id == ((uint32_t(0x3fff) << 14) | 0x40 | 0x2a) &&
              (can_id & PDO_REQUEST_FAMILY_BIT) == 0,
          "accepted 0x3FFF endpoint builds a bit28-clear request");
    const PdoRequestDefinition over[] = {
        row(0x4000, PdoType::UINT8, 1, REG | RX | OP),
    };
    check(!pdo_request_table_valid(over, 1) &&
              pdo_request_can_id(over, 1, 0x4000, 1, can_id) ==
                  PdoRequestStatus::INVALID_ENDPOINT,
          "0x4000 is not an accepted endpoint");

    PdoRequestDefinition bad_width[] = {
        row(16, PdoType::UINT32, 1, REG | RX | OP),
    };
    check(!pdo_request_table_valid(bad_width, 1) &&
              pdo_request_can_id(bad_width, 1, 16, 1, can_id) ==
                  PdoRequestStatus::INVALID_DEFINITION,
          "declared type/width mismatch is rejected, never inferred");
    PdoRequestDefinition duplicate[] = {
        row(16, PdoType::UINT8, 1, REG | RX | OP),
        row(16, PdoType::UINT8, 1, REG | RX | OP),
    };
    check(!pdo_request_table_valid(duplicate, 2), "duplicate request rows rejected");
    PdoRequestDefinition op_without_receive[] = {
        row(17, PdoType::UINT8, 1, REG | OP),
    };
    check(!pdo_request_table_valid(op_without_receive, 1),
          "operation without a receive role is rejected");
    PdoRequestDefinition wrong_group[] = {
        row(16, PdoType::UINT8, 1, REG | RX | OP),
    };
    wrong_group[0].group_set = 2;
    check(!pdo_request_table_valid(wrong_group, 1) &&
              pdo_request_can_id(wrong_group, 1, 16, 1, can_id) ==
                  PdoRequestStatus::INVALID_DEFINITION,
          "established group1 contract is not silently replaced");

    const uint16_t valid_list[] = {16, 81, 230};
    check(pdo_request_validate_ids(definitions, count, valid_list, 3, 0x2a) ==
              PdoRequestStatus::OK,
          "ordered known request list validates");
    check(pdo_request_validate_ids(definitions, count, nullptr, 0, 0x2a) ==
              PdoRequestStatus::OK,
          "empty null request list with default node is valid");
    const uint16_t empty_probe = 16;
    check(pdo_request_validate_ids(definitions, count, &empty_probe, 0, 0x2a) ==
              PdoRequestStatus::OK,
          "empty nonnull request list with default node is valid");
    for (uint8_t node : {uint8_t(1), uint8_t(42), uint8_t(63)}) {
        check(pdo_request_validate_ids(definitions, count, nullptr, 0, node) ==
                  PdoRequestStatus::OK,
              "empty null request list accepts in-range node");
        check(pdo_request_validate_ids(definitions, count, &empty_probe, 0, node) ==
                  PdoRequestStatus::OK,
              "empty nonnull request list accepts in-range node");
    }
    check(pdo_request_validate_ids(definitions, count, nullptr, 0, 0) ==
              PdoRequestStatus::INVALID_NODE,
          "empty null request list rejects node zero");
    check(pdo_request_validate_ids(definitions, count, nullptr, 0, 64) ==
              PdoRequestStatus::INVALID_NODE,
          "empty null request list rejects node above 0x3F");
    check(pdo_request_validate_ids(definitions, count, &empty_probe, 0, 0) ==
              PdoRequestStatus::INVALID_NODE,
          "empty nonnull request list rejects node zero");
    check(pdo_request_validate_ids(definitions, count, &empty_probe, 0, 64) ==
              PdoRequestStatus::INVALID_NODE,
          "empty nonnull request list rejects node above 0x3F");
    check(pdo_request_validate_ids(definitions, count, nullptr, 1, 0x2a) ==
              PdoRequestStatus::INVALID_ARGUMENT,
          "missing list storage with a count is still invalid");
    check(pdo_request_validate_ids(definitions, count, nullptr, 1, 0) ==
              PdoRequestStatus::INVALID_ARGUMENT,
          "invalid-list argument precedence is preserved for missing storage");
    const uint16_t high_list[] = {16, 1281};
    check(pdo_request_validate_ids(definitions, count, high_list, 2, 0x2a) ==
              PdoRequestStatus::NO_ESTABLISHED_OPERATION,
          "list with a high passive row is rejected as a whole");
    const uint16_t input_list[] = {16, 1024};
    check(pdo_request_validate_ids(definitions, count, input_list, 2, 0x2a) ==
              PdoRequestStatus::INPUT_ONLY,
          "list with an input-only row is rejected as a whole");
    const uint16_t over_list[] = {16, 0x4000};
    check(pdo_request_validate_ids(definitions, count, over_list, 2, 0x2a) ==
              PdoRequestStatus::INVALID_ENDPOINT,
          "list with an out-of-range endpoint is rejected as a whole");
    const uint16_t node_list[] = {16};
    check(pdo_request_validate_ids(definitions, count, node_list, 1, 0x40) ==
              PdoRequestStatus::INVALID_NODE,
          "list validation rejects node above 0x3F");
    check(pdo_request_validate_ids(definitions, count, node_list, 1, 0) ==
              PdoRequestStatus::INVALID_NODE,
          "list validation rejects node zero");
    check(pdo_request_validate_ids(definitions, count, node_list, 1, 1) ==
              PdoRequestStatus::OK,
          "list validation accepts node 1");

    std::printf("%s: %d failures\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
