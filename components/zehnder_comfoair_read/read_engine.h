#pragma once

// Bounded RMI read transaction engine (client side).
//
// This header is standard C++ only. It implements the reviewed RMI request and
// reply path: session/sequence/counter allocation, fragmented request/reply
// assembly, correlation, error replies with explicit local/remote origin, the
// 1000 ms timeout, cancellation and bounded concurrency. Pure wire shapes and
// representation/member decoding come from the accepted shared P2 codecs
// (../zehnder_comfoair_q/rmi_codec.h and representation.h); this executor owns
// only active transaction state, matching, assembly, outcomes and timeouts. It
// never retries an operation automatically.
//
// Sessions: at most one transaction per destination/sequence, four sequences per
// destination. The fifth concurrent transaction to one destination is declined.
// A session is released by the caller after its outcome and reply have been
// consumed; this prevents an unreleased result from being overwritten.

#include <array>
#include <cstddef>
#include <cstdint>

#include "../zehnder_comfoair_q/rmi_codec.h"
#include "read_sequences.h"
#include "read_value.h"

namespace zehnder_comfoair_q {

#ifndef ZEHNDER_READ_REQUEST_CAPACITY
#define ZEHNDER_READ_REQUEST_CAPACITY 0
#endif
inline constexpr std::size_t RMI_MAX_FRAMES = ZEHNDER_READ_REQUEST_CAPACITY <= 8 ? 1 :
    (ZEHNDER_READ_REQUEST_CAPACITY + 6) / 7;
inline constexpr uint32_t RMI_TIMEOUT_MS = READ_TIMEOUT_MS;
#ifndef ZEHNDER_READ_VALUE_CAPACITY
#define ZEHNDER_READ_VALUE_CAPACITY 0
#endif

struct RmiFrame {
    uint32_t can_id = 0;
    uint8_t length = 0;
    uint8_t data[8] = {};
};

struct RmiOutbound {
    std::array<RmiFrame, RMI_MAX_FRAMES> frames{};
    std::size_t count = 0;
};

enum class RmiRequestKind : uint8_t {
    GET,
    MULTI_GET,
};

enum class RmiOutcomeStatus : uint8_t {
    OK,
    ERROR,
    TIMEOUT,
    CANCELLED,
};

// Explicit origin of a failed outcome. Numeric codes alone cannot distinguish a
// local diagnosis from a received remote error; OK outcomes use NONE. A local
// cause never reuses the remote wire-error table, and a received 0x2D byte is
// retained as an unknown remote code rather than treated as a local cancel.
enum class RmiOutcomeOrigin : uint8_t {
    NONE,
    LOCAL,
    REMOTE,
};

enum class RmiLocalCause : uint8_t {
    NONE,
    TIMEOUT,
    CANCELLED,
    MALFORMED_REPLY,
    FRAGMENT_INDEX,
    REPLY_OVERFLOW,
    MALFORMED_ERROR_FRAME,
    TRANSPORT_SEND_FAILED,
    STORE_REJECTED,
    IDENTITY_EXHAUSTED,
};

struct RmiOutcome {
    uint32_t transaction = 0;
    RmiRequestKind kind = RmiRequestKind::GET;
    RmiOutcomeStatus status = RmiOutcomeStatus::OK;
    RmiOutcomeOrigin origin = RmiOutcomeOrigin::NONE;
    RmiLocalCause local_cause = RmiLocalCause::NONE;
    bool remote_error_known = false;
    RmiWireError remote_error = RmiWireError::UNKNOWN_OPCODE;
    uint8_t remote_error_code = 0;
    uint8_t session_index = 0;
    uint32_t can_id = 0;
    bool extended = false;
    bool remote_transmission_request = false;
    uint32_t received_ms = 0;
};

enum class RmiFeedResult : uint8_t {
    NOT_RMI,
    UNMATCHED,
    FRAGMENT_ACCEPTED,
    COMPLETED,
    REJECTED_FRAGMENT,
    REJECTED_OVERFLOW,
    REJECTED_MALFORMED,
    REJECTED_INPUT,
    IGNORED_COMPLETED_SESSION,
};

enum class RmiStartResult : uint8_t {
    STARTED,
    NO_SESSION,
    NO_SEQUENCE,
    DUPLICATE_TRANSACTION,
    INVALID_REQUEST,
    INVALID_BINDING,
    LOCAL_DESTINATION_UNSUPPORTED,
    TOO_LARGE,
};

template <std::size_t SessionCapacity, std::size_t DestinationCapacity, std::size_t ReplyCapacity>
class RmiEngine {
 public:
    explicit RmiEngine(uint8_t own_node = 0x2A, uint32_t timeout_ms = RMI_TIMEOUT_MS)
        : own_node_(own_node), timeout_ms_(timeout_ms), timing_valid_(read_timeout_supported(timeout_ms)) {}

    uint8_t own_node() const { return own_node_; }
    uint32_t timeout_ms() const { return timeout_ms_; }
    bool timing_valid() const { return timing_valid_; }
    void set_own_node(uint8_t own_node) { own_node_ = own_node; }
    ReadSequences<DestinationCapacity> &sequence_allocator() { return sequence_allocator_; }

    RmiStartResult start_get(uint8_t destination, const RmiGetRequest &request, Representation representation,
                             std::size_t text_capacity, uint32_t transaction, uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_ || !own_node_valid_()) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const RmiStartResult destination_result = validate_destination_(destination);
        if (destination_result != RmiStartResult::STARTED)
            return destination_result;
        if (transaction_in_use_(transaction))
            return RmiStartResult::DUPLICATE_TRANSACTION;
        uint8_t payload[ZEHNDER_READ_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_READ_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_get(request, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_REQUEST;
        if (!representation_supported(representation)) return RmiStartResult::INVALID_BINDING;
        const std::size_t width = representation_width(representation);
        const bool actual = request.type == static_cast<uint8_t>(RmiGetType::ACTUAL);
        std::size_t expected_reply = 0;
        std::size_t value_slots = 0;
        if (representation == Representation::TEXT) {
            if (text_capacity == 0 || text_capacity > RMI_MAX_PAYLOAD || !actual)
                return RmiStartResult::INVALID_BINDING;
            expected_reply = text_capacity;
            value_slots = 1;
        } else {
            if (width == 0) return RmiStartResult::INVALID_BINDING;
            value_slots = actual ? 1 : 4;
            expected_reply = width * value_slots;
        }
        if (expected_reply == 0 || expected_reply > ReplyCapacity || expected_reply > RMI_MAX_PAYLOAD ||
            value_slots > kValueSlots)
            return RmiStartResult::INVALID_BINDING;
        RmiStartResult allocation_failure = RmiStartResult::STARTED;
        Session *session = allocate_(destination, allocation_failure, now_ms);
        if (session == nullptr)
            return allocation_failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            session->state = SessionState::FREE;
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::GET;
        session->transaction = transaction;
        session->representation = representation;
        session->text_capacity = text_capacity;
        session->get_request = request;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_multi_get(uint8_t destination, const RmiMultiGetBinding &binding, uint32_t transaction,
                                   uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_ || !own_node_valid_()) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const RmiStartResult destination_result = validate_destination_(destination);
        if (destination_result != RmiStartResult::STARTED)
            return destination_result;
        if (transaction_in_use_(transaction))
            return RmiStartResult::DUPLICATE_TRANSACTION;
        // The shared P2 codec accepts the wire-valid empty binding; the selected
        // P5 operation policy requires a non-empty bounded batch.
        if (binding.count == 0 || binding.count > kValueSlots ||
            rmi_multi_get_binding_status(binding) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_BINDING;
        uint8_t payload[ZEHNDER_READ_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_READ_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_multi_get(binding, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_BINDING;
        std::size_t expected_reply = 0;
        for (std::size_t i = 0; i < binding.count; ++i) {
            if (!representation_supported(binding.items[i].representation))
                return RmiStartResult::INVALID_BINDING;
            if (binding.items[i].representation == Representation::TEXT) {
                if (binding.items[i].text_capacity == 0) return RmiStartResult::INVALID_BINDING;
                expected_reply += binding.items[i].text_capacity;
            } else {
                expected_reply += representation_width(binding.items[i].representation);
            }
            if (expected_reply > ReplyCapacity || expected_reply > RMI_MAX_PAYLOAD)
                return RmiStartResult::INVALID_BINDING;
        }
        RmiStartResult allocation_failure = RmiStartResult::STARTED;
        Session *session = allocate_(destination, allocation_failure, now_ms);
        if (session == nullptr)
            return allocation_failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            session->state = SessionState::FREE;
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::MULTI_GET;
        session->transaction = transaction;
        for (std::size_t i = 0; i < binding.count; ++i)
            session->binding_items[i] = binding.items[i];
        session->multi_binding.items = session->binding_items.data();
        session->multi_binding.count = binding.count;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    // Feeds one received frame. Only replies addressed to this node that match an
    // active session's source/sequence/counter are consumed. The completion
    // outcome retains the last accepted frame's CAN origin receipt context.
    RmiFeedResult feed(uint32_t can_id, bool extended, bool remote_transmission_request, const uint8_t *data,
                       std::size_t length, uint32_t now_ms) {
        expire(now_ms);
        RmiIdentifier identifier;
        if (!parse_rmi_identifier(can_id, extended, remote_transmission_request, identifier))
            return RmiFeedResult::NOT_RMI;
        if (identifier.request)
            return RmiFeedResult::UNMATCHED;
        if (length > 8 || (length != 0 && data == nullptr))
            return RmiFeedResult::REJECTED_INPUT;

        Session *session = identifier.destination == own_node_
            ? find_session_(identifier.source, identifier.sequence, identifier.counter) : nullptr;
        if (session == nullptr)
            return RmiFeedResult::UNMATCHED;
        if (session->state == SessionState::COMPLETED)
            return RmiFeedResult::IGNORED_COMPLETED_SESSION;
        if (session->state != SessionState::ACTIVE)
            return RmiFeedResult::UNMATCHED;
        session->reply_can_id = can_id;
        session->reply_extended = extended;
        session->reply_remote_transmission_request = remote_transmission_request;
        session->reply_ms = now_ms;

        if (identifier.error) {
            if (identifier.multi || length != 1) {
                complete_local_error_(*session, RmiLocalCause::MALFORMED_ERROR_FRAME);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            const uint8_t code = data[0];
            RmiWireError wire_error = RmiWireError::UNKNOWN_OPCODE;
            const bool known = decode_rmi_wire_error(code, wire_error) == RmiWireErrorStatus::OK;
            complete_remote_error_(*session, code, known, wire_error);
            return RmiFeedResult::COMPLETED;
        }

        if (identifier.multi) {
            if (length < 1) {
                complete_local_error_(*session, RmiLocalCause::FRAGMENT_INDEX);
                return RmiFeedResult::REJECTED_FRAGMENT;
            }
            const uint8_t header = data[0];
            const std::size_t index = header & 0x7F;
            const bool final = (header & 0x80) != 0;
            if (index != session->expected_index) {
                complete_local_error_(*session, RmiLocalCause::FRAGMENT_INDEX);
                return RmiFeedResult::REJECTED_FRAGMENT;
            }
            const std::size_t chunk = length - 1;
            if (std::size_t(session->assembly_length) + chunk > ReplyCapacity ||
                std::size_t(session->assembly_length) + chunk > RMI_MAX_PAYLOAD) {
                complete_local_error_(*session, RmiLocalCause::REPLY_OVERFLOW);
                return RmiFeedResult::REJECTED_OVERFLOW;
            }
            if (!session->saw_multi && final) {
                // The established contract reserves the multi flag for payloads
                // larger than one frame.
                complete_local_error_(*session, RmiLocalCause::MALFORMED_REPLY);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            for (std::size_t i = 0; i < chunk; ++i)
                session->assembly[session->assembly_length + i] = data[1 + i];
            session->assembly_length = uint16_t(session->assembly_length + chunk);
            session->saw_multi = true;
            if (!final) {
                ++session->expected_index;
                return RmiFeedResult::FRAGMENT_ACCEPTED;
            }
            return complete_success_(*session);
        }

        if (session->expected_index != 0 || session->saw_multi) {
            complete_local_error_(*session, RmiLocalCause::FRAGMENT_INDEX);
            return RmiFeedResult::REJECTED_FRAGMENT;
        }
        if (length > ReplyCapacity || length > RMI_MAX_PAYLOAD) {
            complete_local_error_(*session, RmiLocalCause::REPLY_OVERFLOW);
            return RmiFeedResult::REJECTED_OVERFLOW;
        }
        for (std::size_t i = 0; i < length; ++i)
            session->assembly[i] = data[i];
        session->assembly_length = uint16_t(length);
        return complete_success_(*session);
    }

    // Expires active sessions. A timed-out session is freed with a local TIMEOUT
    // outcome; no retry is attempted.
    void expire(uint32_t now_ms) {
        now_ms_ = now_ms;
        sequence_allocator_.expire(now_ms);
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            Session &session = sessions_[i];
            if (session.state == SessionState::ACTIVE && uint32_t(now_ms - session.started_ms) >= timeout_ms_) {
                session.assembly_length = 0;
                session.value_count = 0;
                set_local_outcome_(i, RmiOutcomeStatus::TIMEOUT, RmiLocalCause::TIMEOUT);
            }
        }
    }

    bool cancel(uint32_t transaction) {
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            Session &session = sessions_[i];
            if (session.state == SessionState::ACTIVE && session.transaction == transaction) {
                session.assembly_length = 0;
                session.value_count = 0;
                set_local_outcome_(i, RmiOutcomeStatus::CANCELLED, RmiLocalCause::CANCELLED);
                return true;
            }
        }
        return false;
    }

    // Records a local executor failure (for example a transport send refusal) as
    // an explicit local ERROR outcome instead of fabricating a remote wire code.
    bool local_failure(uint32_t transaction, RmiLocalCause cause) {
        if (cause == RmiLocalCause::NONE) return false;
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            Session &session = sessions_[i];
            if (session.state == SessionState::ACTIVE && session.transaction == transaction) {
                session.assembly_length = 0;
                session.value_count = 0;
                set_local_outcome_(i, RmiOutcomeStatus::ERROR, cause);
                return true;
            }
        }
        return false;
    }

    // Pops one completed outcome. The session remains allocated until release().
    bool pop_outcome(RmiOutcome &outcome) {
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            Session &session = sessions_[i];
            if (session.state == SessionState::COMPLETED && !session.popped) {
                session.popped = true;
                outcome = session.outcome;
                outcome.session_index = uint8_t(i);
                return true;
            }
        }
        return false;
    }

    void release(uint8_t session_index) {
        if (session_index >= SessionCapacity)
            return;
        Session &session = sessions_[session_index];
        if (session.state != SessionState::FREE)
            sequence_allocator_.release_engine(session.destination, session.sequence, now_ms_);
        sessions_[session_index] = Session{};
    }

    std::size_t active_count() const {
        std::size_t count = 0;
        for (const Session &session : sessions_)
            if (session.state == SessionState::ACTIVE)
                ++count;
        return count;
    }

    std::size_t completed_count() const {
        std::size_t count = 0;
        for (const Session &session : sessions_)
            if (session.state == SessionState::COMPLETED)
                ++count;
        return count;
    }

    const uint8_t *completed_payload(uint8_t session_index, std::size_t &length) const {
        length = 0;
        if (session_index >= SessionCapacity)
            return nullptr;
        const Session &session = sessions_[session_index];
        if (session.state != SessionState::COMPLETED)
            return nullptr;
        length = session.assembly_length;
        return session.assembly;
    }

    // Copies the executor's already validated typed result as borrowed P2 views
    // into the retained session buffer. No wire re-decoding occurs. The session
    // must remain allocated until the caller has copied/prepared its data.
    RmiCodecStatus decode_completed_get(uint8_t session_index, RmiGetReply &reply) const {
        if (session_index >= SessionCapacity)
            return RmiCodecStatus::INVALID;
        const Session &session = sessions_[session_index];
        if (session.state != SessionState::COMPLETED || session.outcome.status != RmiOutcomeStatus::OK ||
            session.kind != RmiRequestKind::GET)
            return RmiCodecStatus::INVALID;
        reply = RmiGetReply{};
        reply.read_part = session.get_request.type;
        if (session.value_count == 0) return RmiCodecStatus::INVALID;
        reply.actual = copy_read_value(session.values[0], session.assembly);
        if (session.value_count == 4) {
            reply.minimum = copy_read_value(session.values[1], session.assembly);
            reply.maximum = copy_read_value(session.values[2], session.assembly);
            reply.step = copy_read_value(session.values[3], session.assembly);
            reply.has_range = true;
        }
        return RmiCodecStatus::OK;
    }

    RmiCodecStatus decode_completed_multi_get(uint8_t session_index, RmiMultiGetResult &result) const {
        if (session_index >= SessionCapacity)
            return RmiCodecStatus::INVALID;
        const Session &session = sessions_[session_index];
        if (session.state != SessionState::COMPLETED || session.outcome.status != RmiOutcomeStatus::OK ||
            session.kind != RmiRequestKind::MULTI_GET)
            return RmiCodecStatus::INVALID;
        if (session.value_count != 0 && result.items == nullptr)
            return RmiCodecStatus::INVALID;
        if (result.capacity < session.value_count)
            return RmiCodecStatus::TOO_LARGE;
        result.count = session.value_count;
        for (std::size_t i = 0; i < session.value_count; ++i) {
            const auto &binding = session.multi_binding.items[i];
            auto &item = result.items[i];
            item.unit = binding.unit;
            item.subunit = binding.subunit;
            item.property = binding.property;
            item.representation = binding.representation;
            item.value = copy_read_value(session.values[i], session.assembly);
            item.encoded_offset = session.values[i].encoded_offset;
        }
        return RmiCodecStatus::OK;
    }

    const ValidatedReadValue *completed_values(uint8_t session_index, std::size_t &count) const {
        count = 0;
        if (session_index >= SessionCapacity) return nullptr;
        const auto &session = sessions_[session_index];
        if (session.state != SessionState::COMPLETED || session.outcome.status != RmiOutcomeStatus::OK) return nullptr;
        count = session.value_count;
        return session.values.data();
    }

 private:
    static constexpr std::size_t kValueSlots = ZEHNDER_READ_VALUE_CAPACITY == 0 ? 1 : ZEHNDER_READ_VALUE_CAPACITY;

    enum class SessionState : uint8_t {
        FREE,
        ACTIVE,
        COMPLETED,
    };

    struct Session {
        SessionState state = SessionState::FREE;
        bool popped = false;
        RmiRequestKind kind = RmiRequestKind::GET;
        uint32_t transaction = 0;
        uint8_t destination = 0;
        uint8_t sequence = 0;
        uint8_t counter = 0;
        uint32_t started_ms = 0;
        uint8_t expected_index = 0;
        bool saw_multi = false;
        uint8_t assembly[ReplyCapacity == 0 ? 1 : ReplyCapacity] = {};
        uint16_t assembly_length = 0;
        uint32_t reply_can_id = 0;
        bool reply_extended = false;
        bool reply_remote_transmission_request = false;
        uint32_t reply_ms = 0;
        Representation representation = Representation::UNKNOWN;
        std::size_t text_capacity = 0;
        RmiGetRequest get_request{};
        std::array<RmiMultiGetBindingItem, kValueSlots> binding_items{};
        RmiMultiGetBinding multi_binding{};
        RmiOutcome outcome{};
        std::array<ValidatedReadValue, kValueSlots> values{};
        uint8_t value_count = 0;
    };

    bool own_node_valid_() const { return own_node_ <= 0x3F; }

    static RmiStartResult validate_destination_(uint8_t destination, uint8_t own_node) {
        if (own_node > 0x3F)
            return RmiStartResult::INVALID_REQUEST;
        if (destination == own_node || destination == 0xFF)
            return RmiStartResult::LOCAL_DESTINATION_UNSUPPORTED;
        if (destination == 0 || destination > 0x3F)
            return RmiStartResult::INVALID_REQUEST;
        return RmiStartResult::STARTED;
    }

    RmiStartResult validate_destination_(uint8_t destination) const {
        return validate_destination_(destination, own_node_);
    }

    Session *find_session_(uint8_t destination, uint8_t sequence, uint8_t counter) {
        for (Session &session : sessions_)
            if (session.state != SessionState::FREE && session.destination == destination &&
                session.sequence == sequence && session.counter == counter)
                return &session;
        return nullptr;
    }

    bool transaction_in_use_(uint32_t transaction) const {
        for (const Session &session : sessions_)
            if (session.state != SessionState::FREE && session.transaction == transaction)
                return true;
        return false;
    }

    Session *allocate_(uint8_t destination, RmiStartResult &failure, uint32_t now_ms) {
        failure = RmiStartResult::STARTED;
        if (destination == 0 || destination > 0x3F) {
            failure = RmiStartResult::INVALID_REQUEST;
            return nullptr;
        }
        if (destination == own_node_ || destination == 0xFF) {
            failure = RmiStartResult::LOCAL_DESTINATION_UNSUPPORTED;
            return nullptr;
        }
        Session *slot = nullptr;
        for (Session &session : sessions_) {
            if (session.state == SessionState::FREE) {
                slot = &session;
                break;
            }
        }
        if (slot == nullptr) {
            failure = RmiStartResult::NO_SESSION;
            return nullptr;
        }
        uint8_t sequence = 0;
        if (!sequence_allocator_.reserve_engine(destination, now_ms, sequence)) {
            failure = RmiStartResult::NO_SEQUENCE;
            return nullptr;
        }
        *slot = Session{};
        slot->destination = destination;
        slot->sequence = sequence;
        slot->counter = next_counter_;
        next_counter_ = uint8_t((next_counter_ + 1) & 0x3);
        return slot;
    }

    bool build_frames_(uint8_t sequence, uint8_t counter, uint8_t destination, const uint8_t *payload,
                       std::size_t length, RmiOutbound &out) {
        if (length > RMI_MAX_PAYLOAD)
            return false;
        out.count = 0;
        const bool fragmented = length > 8;
        if (!fragmented) {
            RmiIdentifier identifier;
            identifier.source = own_node_;
            identifier.destination = destination;
            identifier.sequence = sequence;
            identifier.counter = counter;
            identifier.request = true;
            RmiFrame &frame = out.frames[out.count++];
            if (!make_rmi_identifier(identifier, frame.can_id)) return false;
            frame.length = uint8_t(length);
            for (std::size_t i = 0; i < length; ++i)
                frame.data[i] = payload[i];
            return true;
        }

        std::size_t offset = 0;
        uint8_t index = 0;
        while (offset < length) {
            if (out.count >= RMI_MAX_FRAMES)
                return false;
            const std::size_t chunk = length - offset > 7 ? 7 : length - offset;
            const bool final = offset + chunk == length;
            RmiIdentifier identifier;
            identifier.source = own_node_;
            identifier.destination = destination;
            identifier.sequence = sequence;
            identifier.counter = counter;
            identifier.request = true;
            identifier.multi = true;
            RmiFrame &frame = out.frames[out.count++];
            if (!make_rmi_identifier(identifier, frame.can_id)) return false;
            frame.length = uint8_t(chunk + 1);
            frame.data[0] = uint8_t(index | (final ? 0x80 : 0));
            for (std::size_t i = 0; i < chunk; ++i)
                frame.data[1 + i] = payload[offset + i];
            offset += chunk;
            ++index;
        }
        return true;
    }

    RmiFeedResult complete_success_(Session &session) {
        if (session.kind == RmiRequestKind::GET) {
            RmiGetReply single;
            const RmiCodecStatus status =
                decode_rmi_get_reply(session.get_request, session.representation, session.text_capacity,
                                     session.assembly, session.assembly_length, single);
            if (status != RmiCodecStatus::OK) {
                complete_local_error_(session, RmiLocalCause::MALFORMED_REPLY);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            std::size_t offset = 0;
            session.values[0] = retain_read_value(single.actual, offset);
            offset += single.actual.encoded_length;
            if (single.has_range) {
                session.values[1] = retain_read_value(single.minimum, offset);
                offset += single.minimum.encoded_length;
                session.values[2] = retain_read_value(single.maximum, offset);
                offset += single.maximum.encoded_length;
                session.values[3] = retain_read_value(single.step, offset);
                session.value_count = 4;
            } else {
                session.value_count = 1;
            }
        } else {
            std::array<RmiMultiGetItemResult, kValueSlots> items{};
            RmiMultiGetResult batch;
            batch.items = items.data();
            batch.capacity = kValueSlots;
            batch.count = 0;
            const RmiCodecStatus status = decode_rmi_multi_get_reply(
                session.multi_binding, session.assembly, session.assembly_length, batch);
            if (status != RmiCodecStatus::OK || batch.count != session.multi_binding.count ||
                batch.count > kValueSlots) {
                complete_local_error_(session, RmiLocalCause::MALFORMED_REPLY);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            session.value_count = uint8_t(batch.count);
            for (std::size_t i = 0; i < batch.count; ++i)
                session.values[i] = retain_read_value(items[i].value, items[i].encoded_offset);
        }
        const std::size_t index = std::size_t(&session - sessions_.data());
        set_ok_outcome_(index);
        return RmiFeedResult::COMPLETED;
    }

    void complete_local_error_(Session &session, RmiLocalCause cause) {
        session.value_count = 0;
        session.assembly_length = 0;
        const std::size_t index = std::size_t(&session - sessions_.data());
        set_local_outcome_(index, RmiOutcomeStatus::ERROR, cause);
    }

    void complete_remote_error_(Session &session, uint8_t code, bool known, RmiWireError wire_error) {
        session.value_count = 0;
        session.assembly_length = 0;
        const std::size_t index = std::size_t(&session - sessions_.data());
        set_outcome_base_(index, RmiOutcomeStatus::ERROR, RmiOutcomeOrigin::REMOTE, RmiLocalCause::NONE);
        Session &target = sessions_[index];
        target.outcome.remote_error_known = known;
        target.outcome.remote_error_code = code;
        if (known) target.outcome.remote_error = wire_error;
    }

    void set_ok_outcome_(std::size_t index) {
        set_outcome_base_(index, RmiOutcomeStatus::OK, RmiOutcomeOrigin::NONE, RmiLocalCause::NONE);
    }

    void set_local_outcome_(std::size_t index, RmiOutcomeStatus status, RmiLocalCause cause) {
        set_outcome_base_(index, status, RmiOutcomeOrigin::LOCAL, cause);
    }

    void set_outcome_base_(std::size_t index, RmiOutcomeStatus status, RmiOutcomeOrigin origin,
                           RmiLocalCause cause) {
        Session &session = sessions_[index];
        session.outcome = RmiOutcome{};
        session.outcome.transaction = session.transaction;
        session.outcome.kind = session.kind;
        session.outcome.status = status;
        session.outcome.origin = origin;
        session.outcome.local_cause = cause;
        session.outcome.can_id = session.reply_can_id;
        session.outcome.extended = session.reply_extended;
        session.outcome.remote_transmission_request = session.reply_remote_transmission_request;
        session.outcome.received_ms = session.reply_ms;
        session.state = SessionState::COMPLETED;
        session.popped = false;
    }

    uint32_t now_ms_ = 0;
    uint8_t own_node_ = 0x2A;
    uint32_t timeout_ms_ = RMI_TIMEOUT_MS;
    bool timing_valid_ = true;
    uint8_t next_counter_ = 0;
    ReadSequences<DestinationCapacity> sequence_allocator_{};
    std::array<Session, SessionCapacity> sessions_{};
};

}  // namespace zehnder_comfoair_q
