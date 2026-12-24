#pragma once

// Bounded RMI read transaction engine (client side).
//
// This header is standard C++ only. It implements the reviewed RMI request and
// reply path: session/sequence/counter allocation, fragmented request/reply
// assembly, correlation, error replies, the 1000 ms timeout, cancellation and
// bounded concurrency. It is not a generic RPC framework, does not invent a
// request id and never retries an operation automatically.
//
// Sessions: at most one transaction per destination/sequence, four sequences per
// destination. The fifth concurrent transaction to one destination is declined.
// A session is released by the caller after its outcome and reply have been
// consumed; this prevents an unreleased result from being overwritten.

#include <array>
#include <cstddef>
#include <cstdint>

#include "rmi_read.h"
#include "rmi_set.h"
#include "rmi_timer.h"
#include "rmi_controller_action.h"
#include "rmi_sequences.h"
#include "rmi_value.h"
#include "rmi_log.h"

namespace zehnder_comfoair_q {

#ifndef ZEHNDER_RMI_REQUEST_CAPACITY
#define ZEHNDER_RMI_REQUEST_CAPACITY 0
#endif
inline constexpr std::size_t RMI_MAX_FRAMES = ZEHNDER_RMI_REQUEST_CAPACITY <= 8 ? 1 :
    (ZEHNDER_RMI_REQUEST_CAPACITY + 6) / 7;
inline constexpr uint32_t RMI_TIMEOUT_MS = READ_TIMEOUT_MS;
#ifndef ZEHNDER_RMI_VALUE_CAPACITY
#define ZEHNDER_RMI_VALUE_CAPACITY 0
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
    ERROR_BITMAP,
    SET,
    ACTION,
    TIMER_EVALUATION,
    LOG_COUNT,
    LOG_RECORD,
};

enum class RmiOutcomeStatus : uint8_t {
    OK,
    ERROR,
    TIMEOUT,
    CANCELLED,
    TRANSPORT_ERROR,
};

// The producer records provenance where it classifies a result, never from a code.
enum class RmiOutcomeOrigin : uint8_t { LOCAL, REMOTE };

struct RmiOutcome {
    uint32_t transaction = 0;
    RmiRequestKind kind = RmiRequestKind::GET;
    RmiOutcomeStatus status = RmiOutcomeStatus::OK;
    RmiOutcomeOrigin origin = RmiOutcomeOrigin::LOCAL;
    uint8_t error_code = 0;
    RmiError error = RmiError::NONE;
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

template <std::size_t SessionCapacity, std::size_t DestinationCapacity, std::size_t ReplyCapacity, std::size_t ReadSessionCapacity = SessionCapacity>
class RmiEngine {
public:
    explicit RmiEngine(uint8_t own_node = 0x2A, uint32_t timeout_ms = RMI_TIMEOUT_MS)
        : own_node_(own_node & 0x3F), timing_valid_(read_timeout_supported(timeout_ms)) {}

    uint8_t own_node() const { return own_node_; }
    uint32_t timeout_ms() const { return timeout_ms_; }
    bool timing_valid() const { return timing_valid_; }
    void set_own_node(uint8_t own_node) { own_node_ = own_node & 0x3F; }
    ReadSequences<DestinationCapacity> &sequence_allocator() { return sequence_allocator_; }

    RmiStartResult start_get(uint8_t destination, const RmiGetRequest &request, Representation representation,
                             uint8_t text_capacity, uint32_t transaction, uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const RmiStartResult destination_result = validate_destination_(destination);
        if (destination_result != RmiStartResult::STARTED)
            return destination_result;
        if (transaction_in_use_(transaction))
            return RmiStartResult::DUPLICATE_TRANSACTION;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_RMI_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_get(request, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_REQUEST;
        if (representation == Representation::TEXT &&
            (text_capacity == 0 || text_capacity > REPRESENTATION_MAX_TEXT || request.type != RmiGetType::ACTUAL))
            return RmiStartResult::INVALID_BINDING;
        const std::size_t expected_reply = representation == Representation::TEXT ? text_capacity
            : representation_width(representation) * (request.type == RmiGetType::ACTUAL ? 1 : 4);
        if (expected_reply == 0 || expected_reply > ReplyCapacity)
            return RmiStartResult::INVALID_BINDING;
        if ((request.type == RmiGetType::ACTUAL ? 1u : 4u) > ZEHNDER_RMI_VALUE_CAPACITY)
            return RmiStartResult::INVALID_BINDING;
        RmiStartResult allocation_failure = RmiStartResult::STARTED;
        Session *session = allocate_(destination, allocation_failure, now_ms);
        if (session == nullptr)
            return allocation_failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            if (session->read) { *session->read = ReadPayload{}; session->read = nullptr; }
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
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const RmiStartResult destination_result = validate_destination_(destination);
        if (destination_result != RmiStartResult::STARTED)
            return destination_result;
        if (transaction_in_use_(transaction))
            return RmiStartResult::DUPLICATE_TRANSACTION;
        if (!rmi_multi_get_binding_valid(binding))
            return RmiStartResult::INVALID_BINDING;
        if (binding.count > ZEHNDER_RMI_VALUE_CAPACITY) return RmiStartResult::INVALID_BINDING;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_RMI_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_multi_get(binding, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_BINDING;
        std::size_t expected_reply = 0;
        for (std::size_t i = 0; i < binding.count; ++i)
            expected_reply += binding.items[i].representation == Representation::TEXT
                ? binding.items[i].text_capacity : representation_width(binding.items[i].representation);
        if (expected_reply > ReplyCapacity)
            return RmiStartResult::INVALID_BINDING;
        RmiStartResult allocation_failure = RmiStartResult::STARTED;
        Session *session = allocate_(destination, allocation_failure, now_ms);
        if (session == nullptr)
            return allocation_failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            if (session->read) { *session->read = ReadPayload{}; session->read = nullptr; }
            session->state = SessionState::FREE;
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::MULTI_GET;
        session->transaction = transaction;
        session->read->multi_binding = binding;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_error_bitmap(uint8_t destination, const RmiErrorBitmapRequest &request,
                                      uint32_t transaction, uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const RmiStartResult destination_result = validate_destination_(destination);
        if (destination_result != RmiStartResult::STARTED)
            return destination_result;
        if (transaction_in_use_(transaction))
            return RmiStartResult::DUPLICATE_TRANSACTION;
        if (ReplyCapacity < 32 || ZEHNDER_RMI_VALUE_CAPACITY < 4)
            return RmiStartResult::INVALID_BINDING;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_RMI_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_error_bitmap(request, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_REQUEST;
        RmiStartResult allocation_failure = RmiStartResult::STARTED;
        Session *session = allocate_(destination, allocation_failure, now_ms);
        if (session == nullptr)
            return allocation_failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            if (session->read) { *session->read = ReadPayload{}; session->read = nullptr; }
            session->state = SessionState::FREE;
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::ERROR_BITMAP;
        session->transaction = transaction;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_timer_evaluation(const TimerTarget &target, uint32_t transaction,
                                         uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const auto destination_result = validate_destination_(target.peer);
        if (destination_result != RmiStartResult::STARTED) return destination_result;
        if (transaction_in_use_(transaction)) return RmiStartResult::DUPLICATE_TRANSACTION;
        if (ReplyCapacity < 14 || ZEHNDER_RMI_VALUE_CAPACITY < 5) return RmiStartResult::INVALID_BINDING;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_RMI_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_timer_evaluation(target, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_REQUEST;
        RmiStartResult failure;
        Session *session = allocate_(target.peer, failure, now_ms);
        if (!session) return failure;
        if (!build_frames_(session->sequence, session->counter, target.peer, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            if (session->read) { *session->read = ReadPayload{}; session->read = nullptr; }
            session->state = SessionState::FREE;
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::TIMER_EVALUATION;
        session->transaction = transaction;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_set(uint8_t destination, const RmiSetRequest &request, const RepresentationValue &value,
                             uint32_t transaction, uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const auto valid_destination = validate_destination_(destination);
        if (valid_destination != RmiStartResult::STARTED) return valid_destination;
        if (transaction_in_use_(transaction)) return RmiStartResult::DUPLICATE_TRANSACTION;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_RMI_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_set(request, value, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_BINDING;
        RmiStartResult failure;
        Session *session = allocate_(destination, failure, now_ms, false);
        if (!session) return failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            *session = Session{};
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::SET;
        session->transaction = transaction;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_action(const TimerTarget &target, const TimerArguments &args,
                             uint32_t transaction, uint32_t now_ms, RmiOutbound &out) {
        const uint8_t destination = target.peer;
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const auto valid_destination = validate_destination_(destination);
        if (valid_destination != RmiStartResult::STARTED) return valid_destination;
        if (transaction_in_use_(transaction)) return RmiStartResult::DUPLICATE_TRANSACTION;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY == 0 ? 1 : ZEHNDER_RMI_REQUEST_CAPACITY] = {};
        std::size_t length = 0;
        if (encode_rmi_timer(target, args, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_BINDING;
        RmiStartResult failure;
        Session *session = allocate_(destination, failure, now_ms, false);
        if (!session) return failure;
        if (!build_frames_(session->sequence, session->counter, destination, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            *session = Session{};
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::ACTION;
        session->transaction = transaction;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_controller_action(const ControllerActionTarget &target, uint32_t transaction,
                                     uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        if (ZEHNDER_RMI_REQUEST_CAPACITY < 3) return RmiStartResult::INVALID_BINDING;
        expire(now_ms);
        const auto valid_destination = validate_destination_(target.peer);
        if (valid_destination != RmiStartResult::STARTED) return valid_destination;
        if (transaction_in_use_(transaction)) return RmiStartResult::DUPLICATE_TRANSACTION;
        uint8_t payload[3];
        std::size_t length = 0;
        if (encode_rmi_controller_action(target, payload, sizeof(payload), length) != RmiCodecStatus::OK)
            return RmiStartResult::INVALID_BINDING;
        RmiStartResult failure;
        Session *session = allocate_(target.peer, failure, now_ms, false);
        if (!session) return failure;
        if (!build_frames_(session->sequence, session->counter, target.peer, payload, length, out)) {
            sequence_allocator_.release_engine(session->destination, session->sequence, now_ms);
            *session = Session{};
            return RmiStartResult::TOO_LARGE;
        }
        session->kind = RmiRequestKind::ACTION;
        session->transaction = transaction;
        session->started_ms = now_ms;
        session->state = SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    RmiStartResult start_log(const LogTarget &target, uint8_t text_capacity, uint32_t transaction,
                             uint32_t now_ms, RmiOutbound &out) {
        if (!timing_valid_) return RmiStartResult::INVALID_REQUEST;
        expire(now_ms);
        const auto destination_result=validate_destination_(target.peer);
        if (destination_result!=RmiStartResult::STARTED) return destination_result;
        if (transaction_in_use_(transaction)) return RmiStartResult::DUPLICATE_TRANSACTION;
        const bool record=target.operation==LogOperation::RECORD;
        if (!log_binding_valid(target,text_capacity) || (record && text_capacity>REPRESENTATION_MAX_TEXT) ||
            ReplyCapacity<(record?7u+text_capacity:4u) || ZEHNDER_RMI_VALUE_CAPACITY<(record?4u:1u)) return RmiStartResult::INVALID_BINDING;
        uint8_t payload[ZEHNDER_RMI_REQUEST_CAPACITY==0?1:ZEHNDER_RMI_REQUEST_CAPACITY]{};
        std::size_t length=0;
        if (encode_rmi_log(target,payload,sizeof(payload),length)!=RmiCodecStatus::OK) return RmiStartResult::INVALID_REQUEST;
        RmiStartResult failure;
        auto *session=allocate_(target.peer,failure,now_ms);
        if (!session) return failure;
        if (!build_frames_(session->sequence,session->counter,target.peer,payload,length,out)) {
            sequence_allocator_.release_engine(session->destination,session->sequence,now_ms);
            if (session->read) *session->read=ReadPayload{};
            *session=Session{};return RmiStartResult::TOO_LARGE;
        }
        session->kind=record?RmiRequestKind::LOG_RECORD:RmiRequestKind::LOG_COUNT;
        session->text_capacity=text_capacity;session->transaction=transaction;
        session->started_ms=now_ms;session->state=SessionState::ACTIVE;
        return RmiStartResult::STARTED;
    }

    void discard_prepared(uint32_t transaction) {
        for (std::size_t i = 0; i < SessionCapacity; ++i)
            if (sessions_[i].state == SessionState::ACTIVE && sessions_[i].transaction == transaction) {
                auto &session = sessions_[i];
                sequence_allocator_.discard_engine(session.destination, session.sequence);
                if (session.read) *session.read = ReadPayload{};
                session = Session{}; return;
            }
    }

    bool transport_failed(uint32_t transaction) {
        for (std::size_t i = 0; i < SessionCapacity; ++i)
            if (sessions_[i].state == SessionState::ACTIVE && sessions_[i].transaction == transaction) {
                set_outcome_(i, RmiOutcomeStatus::TRANSPORT_ERROR, RmiOutcomeOrigin::LOCAL, RmiError::NONE, 0);
                return true;
            }
        return false;
    }

    // Feeds one received frame. Only replies addressed to this node that match an
    // active session's source/sequence/counter are consumed.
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

        Session *session = find_active_(identifier);
        if (session == nullptr)
            return RmiFeedResult::UNMATCHED;
        if (session->state != SessionState::ACTIVE)
            return RmiFeedResult::IGNORED_COMPLETED_SESSION;
        session->reply_can_id = can_id;
        session->reply_extended = extended;
        session->reply_remote_transmission_request = remote_transmission_request;
        session->reply_ms = now_ms;

        if (identifier.error) {
            if (identifier.multi || length != 1) {
                complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            const uint8_t code = data != nullptr ? data[0] : 0x29;
            complete_error_(*session, RmiOutcomeOrigin::REMOTE, rmi_error_from_byte(code), code);
            return RmiFeedResult::COMPLETED;
        }

        if (session->kind == RmiRequestKind::SET || session->kind == RmiRequestKind::ACTION) {
            if (identifier.multi || length != 0) {
                complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            return complete_success_(*session);
        }

        if (identifier.multi) {
            if (length < 1) {
                complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::FRAGMENT_INDEX, 0x38);
                return RmiFeedResult::REJECTED_FRAGMENT;
            }
            const uint8_t header = data[0];
            const std::size_t index = header & 0x7F;
            const bool final = (header & 0x80) != 0;
            if (index != session->expected_index) {
                complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::FRAGMENT_INDEX, 0x38);
                return RmiFeedResult::REJECTED_FRAGMENT;
            }
            const std::size_t chunk = length - 1;
            if (std::size_t(session->read->assembly_length) + chunk > ReplyCapacity) {
                complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::REPLY_OVERFLOW, 0x28);
                return RmiFeedResult::REJECTED_OVERFLOW;
            }
            if (!session->saw_multi && final) {
                // The established contract reserves the multi flag for payloads
                // larger than one frame.
                complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            for (std::size_t i = 0; i < chunk; ++i)
                session->read->assembly[session->read->assembly_length + i] = data[1 + i];
            session->read->assembly_length = uint16_t(session->read->assembly_length + chunk);
            session->saw_multi = true;
            if (!final) {
                ++session->expected_index;
                return RmiFeedResult::FRAGMENT_ACCEPTED;
            }
            return complete_success_(*session);
        }

        if (session->expected_index != 0 || session->saw_multi) {
            complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::FRAGMENT_INDEX, 0x38);
            return RmiFeedResult::REJECTED_FRAGMENT;
        }
        if (length > ReplyCapacity) {
            complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::REPLY_OVERFLOW, 0x28);
            return RmiFeedResult::REJECTED_OVERFLOW;
        }
        for (std::size_t i = 0; i < length; ++i)
            session->read->assembly[i] = data[i];
        session->read->assembly_length = uint16_t(length);
        return complete_success_(*session);
    }

    // Expires active sessions. A timed-out session is freed with a TIMEOUT
    // outcome; no retry is attempted.
    void expire(uint32_t now_ms) {
        now_ms_ = now_ms;
        sequence_allocator_.expire(now_ms);
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            Session &session = sessions_[i];
            if (session.state == SessionState::ACTIVE && uint32_t(now_ms - session.started_ms) >= timeout_ms_) {
                if (session.read) session.read->assembly_length = 0;
                set_outcome_(i, RmiOutcomeStatus::TIMEOUT, RmiOutcomeOrigin::LOCAL, RmiError::NONE, 0);
            }
        }
    }

    bool cancel(uint32_t transaction) {
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            Session &session = sessions_[i];
            if (session.state == SessionState::ACTIVE && session.transaction == transaction) {
                if (session.read) session.read->assembly_length = 0;
                set_outcome_(i, RmiOutcomeStatus::CANCELLED, RmiOutcomeOrigin::LOCAL, RmiError::CLIENT_CANCELLED, 0x2D);
                return true;
            }
        }
        return false;
    }

    // Peek leaves the completed session retained until its actual consumer accepts it.
    bool peek_outcome(RmiOutcome &outcome) const {
        for (std::size_t i = 0; i < SessionCapacity; ++i) {
            const Session &session = sessions_[i];
            if (session.state == SessionState::COMPLETED && !session.popped) {
                outcome = session.outcome;
                outcome.session_index = uint8_t(i);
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
        if (session.read) *session.read = ReadPayload{};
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
        if (!session.read) return nullptr;
        length = session.read->assembly_length;
        return session.read->assembly;
    }

    // Copies the executor's already validated typed result. No wire re-decoding.
    RmiCodecStatus decode_completed_get(uint8_t session_index, RmiGetReply &reply) const {
        if (session_index >= SessionCapacity)
            return RmiCodecStatus::INVALID;
        const Session &session = sessions_[session_index];
        if (session.state != SessionState::COMPLETED || session.outcome.status != RmiOutcomeStatus::OK ||
            session.kind != RmiRequestKind::GET)
            return RmiCodecStatus::INVALID;
        reply = RmiGetReply{};
        reply.read_part = session.get_request.type;
        if (session.read->value_count == 0) return RmiCodecStatus::INVALID;
        reply.actual = copy_read_value(session.read->values[0], session.read->assembly);
        if (session.read->value_count == 4) {
            reply.minimum = copy_read_value(session.read->values[1], session.read->assembly);
            reply.maximum = copy_read_value(session.read->values[2], session.read->assembly);
            reply.step = copy_read_value(session.read->values[3], session.read->assembly);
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
        result = RmiMultiGetResult{};
        result.count = session.read->value_count;
        for (std::size_t i = 0; i < session.read->value_count; ++i) {
            const auto &binding = session.read->multi_binding.items[i];
            auto &item = result.items[i];
            item.unit = binding.unit; item.subunit = binding.subunit; item.property = binding.property;
            item.representation = binding.representation; item.ok = true;
            item.value = copy_read_value(session.read->values[i], session.read->assembly);
            item.encoded_offset = uint8_t(session.read->values[i].encoded_offset);
        }
        return RmiCodecStatus::OK;
    }

    const ValidatedReadValue *completed_values(uint8_t session_index, std::size_t &count) const {
        count = 0;
        if (session_index >= SessionCapacity) return nullptr;
        const auto &session = sessions_[session_index];
        if (session.state != SessionState::COMPLETED || session.outcome.status != RmiOutcomeStatus::OK) return nullptr;
        if (!session.read) return nullptr;
        count = session.read->value_count;
        return session.read->values.data();
    }


private:
    enum class SessionState : uint8_t {
        FREE,
        ACTIVE,
        COMPLETED,
    };

    struct ReadPayload {
        bool used = false;
        uint8_t assembly[ReplyCapacity == 0 ? 1 : ReplyCapacity] = {};
        uint16_t assembly_length = 0;
        RmiMultiGetBinding multi_binding{};
        std::array<ValidatedReadValue, ZEHNDER_RMI_VALUE_CAPACITY> values{};
        uint8_t value_count = 0;
    };

    struct Session {
        ReadPayload *read = nullptr;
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
        uint32_t reply_can_id = 0;
        bool reply_extended = false;
        bool reply_remote_transmission_request = false;
        uint32_t reply_ms = 0;
        Representation representation = Representation::UNKNOWN;
        uint8_t text_capacity = 0;
        RmiGetRequest get_request{};
        RmiOutcome outcome{};
    };

    static RmiStartResult validate_destination_(uint8_t destination, uint8_t own_node) {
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

    Session *find_active_(const RmiIdentifier &identifier) {
        if (identifier.destination != own_node_)
            return nullptr;
        Session *session = find_session_(identifier.source, identifier.sequence, identifier.counter);
        if (session == nullptr || session->state != SessionState::ACTIVE)
            return nullptr;
        return session;
    }

    Session *allocate_(uint8_t destination, RmiStartResult &failure, uint32_t now_ms, bool needs_read = true) {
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
        ReadPayload *read_payload = nullptr;
        if (needs_read) {
            for (auto &candidate : read_payloads_) if (!candidate.used) { read_payload = &candidate; break; }
            if (!read_payload) { failure = RmiStartResult::NO_SESSION; return nullptr; }
        }
        uint8_t sequence = 0;
        if (!sequence_allocator_.reserve_engine(destination, now_ms, sequence)) {
            failure = RmiStartResult::NO_SEQUENCE;
            return nullptr;
        }
        *slot = Session{};
        if (read_payload) { *read_payload = ReadPayload{}; read_payload->used = true; slot->read = read_payload; }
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
            frame.can_id = make_rmi_identifier(identifier);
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
            frame.can_id = make_rmi_identifier(identifier);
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
        if (session.kind == RmiRequestKind::SET || session.kind == RmiRequestKind::ACTION) {
            set_outcome_(std::size_t(&session - sessions_.data()), RmiOutcomeStatus::OK, RmiOutcomeOrigin::REMOTE, RmiError::NONE, 0);
            return RmiFeedResult::COMPLETED;
        }
        if (session.kind == RmiRequestKind::ERROR_BITMAP) {
            RmiErrorBitmapReply bitmap;
            if (decode_rmi_error_bitmap_reply(session.read->assembly, session.read->assembly_length, bitmap) !=
                RmiCodecStatus::OK) {
                complete_error_(session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            for (std::size_t i = 0; i < 4; ++i)
                session.read->values[i] = ValidatedReadValue{Representation::UINT64, bitmap.words[i],
                                                             uint16_t(i * 8), 8, 0};
            session.read->value_count = 4;
            const std::size_t index = std::size_t(&session - sessions_.data());
            set_outcome_(index, RmiOutcomeStatus::OK, RmiOutcomeOrigin::REMOTE, RmiError::NONE, 0);
            return RmiFeedResult::COMPLETED;
        }
        if (session.kind == RmiRequestKind::TIMER_EVALUATION) {
            RmiTimerEvaluationReply result;
            if (decode_rmi_timer_evaluation_reply(session.read->assembly, session.read->assembly_length, result) !=
                RmiCodecStatus::OK) {
                complete_error_(session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            session.read->values[0] = {Representation::UINT8, {result.raw_byte, false}, 0, 1, 0};
            for (std::size_t i = 0; i < 3; ++i)
                session.read->values[i + 1] = {Representation::UINT32, {result.raw_words[i], false},
                                              uint16_t(1 + i * 4), 4, 0};
            session.read->values[4] = {Representation::UINT8, {result.value_byte, false}, 13, 1, 0};
            session.read->value_count = 5;
            set_outcome_(std::size_t(&session - sessions_.data()), RmiOutcomeStatus::OK,
                         RmiOutcomeOrigin::REMOTE, RmiError::NONE, 0);
            return RmiFeedResult::COMPLETED;
        }
        if (session.kind==RmiRequestKind::LOG_COUNT || session.kind==RmiRequestKind::LOG_RECORD) {
            std::size_t count=0;
            const auto operation=session.kind==RmiRequestKind::LOG_COUNT?LogOperation::COUNT:LogOperation::RECORD;
            if (decode_rmi_log(operation,session.text_capacity,session.read->assembly,session.read->assembly_length,
                session.read->values.data(),session.read->values.size(),count)!=RmiCodecStatus::OK) {
                complete_error_(session,RmiOutcomeOrigin::LOCAL,RmiError::MALFORMED,0x29);
                return RmiFeedResult::REJECTED_MALFORMED;
            }
            session.read->value_count=uint8_t(count);
            set_outcome_(std::size_t(&session-sessions_.data()),RmiOutcomeStatus::OK,RmiOutcomeOrigin::REMOTE,RmiError::NONE,0);
            return RmiFeedResult::COMPLETED;
        }
        RmiGetReply single;
        RmiMultiGetResult batch;
        const auto status = session.kind == RmiRequestKind::GET
            ? decode_rmi_get_reply(session.get_request, session.representation, session.text_capacity,
                                   session.read->assembly, session.read->assembly_length, single)
            : decode_rmi_multi_get_reply(session.read->multi_binding, session.read->assembly, session.read->assembly_length, batch);
        if (status != RmiCodecStatus::OK) {
            complete_error_(session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);
            return RmiFeedResult::REJECTED_MALFORMED;
        }
        if (session.kind == RmiRequestKind::GET) {
            session.read->values[0] = retain_read_value(single.actual, 0);
            session.read->value_count = single.has_range ? 4 : 1;
            if (single.has_range) {
                const auto width = single.actual.encoded_length;
                session.read->values[1] = retain_read_value(single.minimum, width);
                session.read->values[2] = retain_read_value(single.maximum, uint16_t(width * 2));
                session.read->values[3] = retain_read_value(single.step, uint16_t(width * 3));
            }
        } else {
            session.read->value_count = batch.count;
            for (std::size_t i = 0; i < batch.count; ++i)
                session.read->values[i] = retain_read_value(batch.items[i].value, batch.items[i].encoded_offset);
        }
        const std::size_t index = std::size_t(&session - sessions_.data());
        set_outcome_(index, RmiOutcomeStatus::OK, RmiOutcomeOrigin::REMOTE, RmiError::NONE, 0);
        return RmiFeedResult::COMPLETED;
    }

    void complete_error_(Session &session, RmiOutcomeOrigin origin, RmiError error, uint8_t code) {
        if (session.read) { session.read->value_count = 0; session.read->assembly_length = 0; }
        const std::size_t index = std::size_t(&session - sessions_.data());
        set_outcome_(index, RmiOutcomeStatus::ERROR, origin, error, code);
    }

    void set_outcome_(std::size_t index, RmiOutcomeStatus status, RmiOutcomeOrigin origin, RmiError error, uint8_t code) {
        Session &session = sessions_[index];
        session.outcome = RmiOutcome{};
        session.outcome.transaction = session.transaction;
        session.outcome.kind = session.kind;
        session.outcome.status = status;
        session.outcome.origin = origin;
        session.outcome.error = error;
        session.outcome.error_code = code;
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
    std::array<ReadPayload, ReadSessionCapacity> read_payloads_{};
};

}  // namespace zehnder_comfoair_q
