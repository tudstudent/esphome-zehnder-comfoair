#pragma once

// Selected numeric PDO receive pipeline. No serving or control dependencies.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pdo_decode.h"
#include "raw_state_store.h"

namespace zehnder_comfoair_q {

inline constexpr uint16_t PDO_ID_MAX = 0x3FFF;

struct PdoDefinition {
    uint16_t endpoint_id = 0;
    PdoType type = PdoType::NONE;
    uint8_t registered_length = 0;
    uint8_t group_set = 1;
    bool passive_receive_allowed = true;
    bool requires_comfocool = false;
};

inline bool pdo_definition_valid(const PdoDefinition &d) {
    return d.endpoint_id <= PDO_ID_MAX && d.group_set != 0 && pdo_type_size(d.type) != 0 &&
           d.registered_length == pdo_type_size(d.type);
}
inline bool pdo_definition_wire_equal(const PdoDefinition &a, const PdoDefinition &b) {
    return a.endpoint_id == b.endpoint_id && a.type == b.type &&
           a.registered_length == b.registered_length && a.group_set == b.group_set &&
           a.passive_receive_allowed == b.passive_receive_allowed && a.requires_comfocool == b.requires_comfocool;
}
inline std::size_t pdo_registered_length(const PdoDefinition &d) { return d.registered_length; }

// Explicit source scope. The wildcard form uses node 0 as the explicit unused
// normal form; it is not a ban on an actual wire node 0.
enum class ReceiveScope : uint8_t {
    WILDCARD_NODE,
    EXACT_NODE,
};

// One selected endpoint. Control admission is outside the receive pipeline.
struct PdoSelection {
    PdoDefinition definition{};
    ReceiveScope receive = ReceiveScope::WILDCARD_NODE;
    uint8_t node = 0;
    bool cache = false;
    bool expose = false;
};

enum class PdoSelectionStatus : uint8_t {
    OK,
    INVALID_INPUT,
    INVALID_DEFINITION,
    INVALID_SCOPE,
    INVALID_COMBINATION,
    PASSIVE_DENIED,
    CONFLICTING_DEFINITION,
    DUPLICATE_SCOPE,
    AMBIGUOUS_SCOPE,
};

inline PdoSelectionStatus pdo_selection_validate(const PdoSelection &selection) {
    if (!pdo_definition_valid(selection.definition))
        return PdoSelectionStatus::INVALID_DEFINITION;
    if (selection.receive == ReceiveScope::WILDCARD_NODE) {
        // Wildcard selects any source node; the field must use its normal zero.
        if (selection.node != 0)
            return PdoSelectionStatus::INVALID_SCOPE;
    } else if (selection.receive == ReceiveScope::EXACT_NODE) {
        // 0..0x3F is the established wire node range, including 0.
        if (selection.node > 0x3F)
            return PdoSelectionStatus::INVALID_SCOPE;
    }
    else return PdoSelectionStatus::INVALID_SCOPE;
    if (selection.expose && !selection.cache)
        return PdoSelectionStatus::INVALID_COMBINATION;
    if (!selection.definition.passive_receive_allowed)
        return PdoSelectionStatus::PASSIVE_DENIED;
    return PdoSelectionStatus::OK;
}

// Validates a complete selected set before any mutation. Identical scopes,
// wildcard+exact overlap and conflicting definitions for one endpoint are
// rejected; distinct exact nodes for one endpoint are valid.
inline PdoSelectionStatus pdo_selection_validate_set(const PdoSelection *selection, std::size_t count) {
    if (selection == nullptr && count != 0)
        return PdoSelectionStatus::INVALID_INPUT;
    for (std::size_t i = 0; i < count; ++i) {
        const PdoSelectionStatus status = pdo_selection_validate(selection[i]);
        if (status != PdoSelectionStatus::OK)
            return status;
    }
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            if (selection[i].definition.endpoint_id != selection[j].definition.endpoint_id)
                continue;
            if (!pdo_definition_wire_equal(selection[i].definition, selection[j].definition))
                return PdoSelectionStatus::CONFLICTING_DEFINITION;
            if (selection[i].receive == selection[j].receive && selection[i].node == selection[j].node)
                return PdoSelectionStatus::DUPLICATE_SCOPE;
            if (selection[i].receive != selection[j].receive)
                return PdoSelectionStatus::AMBIGUOUS_SCOPE;
        }
    }
    return PdoSelectionStatus::OK;
}

// Exact store identity for a selection. Group is receive metadata, not a key.
inline StateIdentity pdo_selection_identity(const PdoSelection &selection) {
    StateIdentity identity;
    identity.endpoint = selection.definition.endpoint_id;
    identity.any_node = selection.receive == ReceiveScope::WILDCARD_NODE;
    identity.node = identity.any_node ? 0 : selection.node;
    return identity;
}

struct PdoFrameIdentity {
    uint16_t endpoint_id = 0;
    uint8_t group = 0;
    uint8_t node = 0;
};

inline uint16_t pdo_id_from_can_id(uint32_t can_id) {
    return uint16_t((can_id >> 14) & PDO_ID_MAX);
}

inline uint32_t make_pdo_can_id(uint16_t endpoint_id, uint8_t group, uint8_t node) {
    return (uint32_t(endpoint_id) << 14) | (uint32_t(group) << 6) | uint32_t(node & 0x3F);
}

inline bool parse_pdo_can_id(uint32_t can_id, PdoFrameIdentity &identity) {
    identity.endpoint_id = pdo_id_from_can_id(can_id);
    identity.group = uint8_t((can_id >> 6) & 0xFF);
    identity.node = uint8_t(can_id & 0x3F);
    return identity.endpoint_id <= PDO_ID_MAX;
}

// Established receive match: the endpoint/template part must agree, at least
// one group bit must intersect the registered group set, and the DLC must equal
// the registered length. The source node is not part of this template match;
// exact-node selection is resolved separately by the pipeline.
inline bool pdo_frame_matches(uint32_t template_id, uint32_t received_id, std::size_t dlc,
                              std::size_t registered_length) {
    return ((received_id ^ template_id) & 0x1FFFC000u) == 0 &&
           (received_id & template_id & 0x3FC0u) != 0 && dlc == registered_length;
}

enum class PdoReceiveResult : uint8_t {
    STORED,
    IGNORED_UNSELECTED,
    REJECTED_UNKNOWN_DEFINITION,
    REJECTED_DUPLICATE_DEFINITION,
    REJECTED_INVALID_DEFINITION,
    REJECTED_DUPLICATE_SELECTION,
    REJECTED_INVALID_SELECTION,
    REJECTED_PASSIVE_DENIED,
    REJECTED_FRAME,
    REJECTED_STORE,
    REJECTED_REENTRANT,
    REJECTED_AVAILABILITY_UNKNOWN,
    // A valid receive-only selection decoded the frame but has no cache slot.
    ADMITTED_NOT_CACHED,
};

// Bounded selected receive set plus cache store. RxCapacity bounds the selected
// endpoints; CacheCapacity bounds the cache identities and may be zero. A
// receive-only selection consumes an RX entry but no cache slot.
//
// configure() validates everything before mutating. On false the previous
// configuration and samples are unchanged; on success samples are cleared and
// only cache identities are configured in the store.
template <std::size_t RxCapacity, std::size_t CacheCapacity>
class PdoPipeline {
public:
    PdoPipeline() = default;

    bool configure(const PdoSelection *selection, std::size_t count) {
        if (count > RxCapacity)
            return false;
        if (pdo_selection_validate_set(selection, count) != PdoSelectionStatus::OK)
            return false;

        std::size_t cache_count = 0;
        for (std::size_t i = 0; i < count; ++i)
            if (selection[i].cache)
                ++cache_count;
        if (cache_count > CacheCapacity)
            return false;

        // Build only the cache identities. This is a small bounded selection
        // array, never a duplicate of the store or of the RX array.
        std::array<typename RawStateStore<CacheCapacity>::Selection, CacheCapacity> cache_selections{};
        std::size_t cache_index = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (!selection[i].cache)
                continue;
            const PdoDefinition &definition = selection[i].definition;
            cache_selections[cache_index].identity = pdo_selection_identity(selection[i]);
            cache_selections[cache_index].type = definition.type;
            ++cache_index;
        }

        if (!store_.configure(cache_selections))
            return false;
        // All remaining assignments are bounded and non-failing.
        for (std::size_t i = 0; i < RxCapacity; ++i)
            selections_[i] = i < count ? selection[i] : PdoSelection{};
        selection_count_ = count;
        return true;
    }

    // Frame receive entry for selected endpoints. The selection is resolved by
    // actual endpoint and source node, decoded once and committed at most once.
    PdoReceiveResult receive(uint16_t endpoint_id, const std::vector<uint8_t> &encoded, uint32_t received_ms,
                             const RawStateOrigin &origin) {
        if (!origin.extended || origin.remote_transmission_request || origin.can_id > 0x0fffffff ||
            pdo_id_from_can_id(origin.can_id) != endpoint_id)
            return PdoReceiveResult::REJECTED_FRAME;
        PdoFrameIdentity frame;
        parse_pdo_can_id(origin.can_id, frame);
        const PdoSelection *selection = find_selection_(endpoint_id, frame.node);
        if (selection == nullptr)
            return PdoReceiveResult::IGNORED_UNSELECTED;

        const PdoDefinition &definition = selection->definition;
        if (!pdo_definition_valid(definition))
            return PdoReceiveResult::REJECTED_INVALID_DEFINITION;
        if (!definition.passive_receive_allowed)
            return PdoReceiveResult::REJECTED_PASSIVE_DENIED;

        // No established automatic availability provider exists for these rows.
        // Keep the definitions selectable but fail closed before decode/commit.
        if (definition.requires_comfocool)
            return PdoReceiveResult::REJECTED_AVAILABILITY_UNKNOWN;
        const std::size_t registered = pdo_registered_length(definition);
        const uint32_t template_id = make_pdo_can_id(endpoint_id, definition.group_set, 0);
        if (!pdo_frame_matches(template_id, origin.can_id, encoded.size(), registered))
            return PdoReceiveResult::REJECTED_FRAME;

        PdoValue value;
        if (!decode_pdo_value(definition.type, encoded, value))
            return PdoReceiveResult::REJECTED_FRAME;

        // Receive-only: one decode, no state slot, no commit.
        if (!selection->cache)
            return PdoReceiveResult::ADMITTED_NOT_CACHED;

        StateIdentity identity;
            identity.endpoint = endpoint_id;
        identity.node = frame.node;
        identity.any_node = false;
        identity.group = frame.group;

        const RawStateCommit commit =
            store_.commit(identity, definition.type, value, encoded.data(), encoded.size(), received_ms, origin);
        return commit == RawStateCommit::STORED ? PdoReceiveResult::STORED : PdoReceiveResult::REJECTED_STORE;
    }

    // Raw consumer read. This is independent of the expose permission; serving
    // adapters must additionally check is_exposed().
    const RawStateSample *get_raw_state(const StateIdentity &identity) const {
        return store_.get_raw_state(identity);
    }

    bool is_selected(const StateIdentity &identity) const {
        // Store membership: true only for a cache slot. A receive-only selection
        // is admitted by receive() but has no persistent state identity.
        return store_.is_selected(identity);
    }

    bool get_age_ms(const StateIdentity &identity, uint32_t now_ms, uint32_t &age_ms) const {
        return store_.get_age_ms(identity, now_ms, age_ms);
    }

    RawStateStatus status(const StateIdentity &identity, uint32_t now_ms, uint32_t max_age_ms) const {
        return store_.status(identity, now_ms, max_age_ms);
    }

    // Serving guard: true only for a selected cache entry whose expose flag is
    // set. Raw reads stay available regardless.
    bool is_exposed(const StateIdentity &identity) const {
        const PdoSelection *selection = find_selection_by_identity_(identity);
        return selection != nullptr && selection->expose;
    }

    // Resolve the configured selector identity for an actual endpoint/node using
    // the existing validated selection resolution. No exact-then-wildcard read
    // fallback and no duplicated scope algorithm.
    bool resolve_selection_identity(uint16_t endpoint_id, uint8_t node, StateIdentity &out) const {
        const PdoSelection *selection = find_selection_(endpoint_id, node);
        if (selection == nullptr)
            return false;
        out = pdo_selection_identity(*selection);
        return true;
    }

    // Unique wire-contract lookup for a selected endpoint. All selections for
    // one endpoint share an identical definition by construction.
    const PdoDefinition *definition(uint16_t endpoint_id) const {
        for (std::size_t i = 0; i < selection_count_; ++i)
            if (selections_[i].definition.endpoint_id == endpoint_id)
                return &selections_[i].definition;
        return nullptr;
    }

private:
    const PdoSelection *find_selection_(uint16_t endpoint_id, uint8_t node) const {
        const PdoSelection *wildcard = nullptr;
        const PdoSelection *exact = nullptr;
        for (std::size_t i = 0; i < selection_count_; ++i) {
            const PdoSelection &selection = selections_[i];
            if (selection.definition.endpoint_id != endpoint_id)
                continue;
            if (selection.receive == ReceiveScope::EXACT_NODE) {
                if (selection.node == node) {
                    if (exact != nullptr)
                        return nullptr;  // defensive; configure rejects duplicates
                    exact = &selection;
                }
            } else {
                if (wildcard != nullptr)
                    return nullptr;  // defensive; configure rejects duplicates
                wildcard = &selection;
            }
        }
        // configure rejects wildcard+exact overlap.
        if (exact != nullptr && wildcard != nullptr)
            return nullptr;
        return exact != nullptr ? exact : wildcard;
    }

    const PdoSelection *find_selection_by_identity_(const StateIdentity &identity) const {
        if (!state_identity_valid(identity))
            return nullptr;
        for (std::size_t i = 0; i < selection_count_; ++i) {
            const PdoSelection &selection = selections_[i];
            if (selection.definition.endpoint_id != identity.endpoint)
                continue;
            if (identity.any_node)
                return selection.receive == ReceiveScope::WILDCARD_NODE ? &selection : nullptr;
            if (selection.receive == ReceiveScope::EXACT_NODE && selection.node == identity.node)
                return &selection;
        }
        return nullptr;
    }

    std::array<PdoSelection, RxCapacity> selections_{};
    std::size_t selection_count_ = 0;
    RawStateStore<CacheCapacity> store_{};
};

}  // namespace zehnder_comfoair_q
