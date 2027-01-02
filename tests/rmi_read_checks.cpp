#include "components/zehnder_comfoair_read/read_engine.h"
#include "components/zehnder_comfoair_read/reported_store.h"
#include "tests/read_test_helpers.h"
#include <cassert>
#include <cstdio>

using namespace zehnder_comfoair_q;
using zehnder_read_test::response_id;

int main() {
    RmiEngine<3, 1, 16> engine;
    RmiOutbound outbound;
    RmiGetRequest get{0x1c, 1, 3, static_cast<uint8_t>(RmiGetType::ACTUAL)};
    assert(engine.start_get(1, get, Representation::UINT16, 0, 1, 0xfffffff0, outbound) == RmiStartResult::STARTED);
    assert(outbound.count == 1 && outbound.frames[0].length == 5);
    const uint8_t expected[] = {1, 28, 1, 0x10, 3};
    for (unsigned i = 0; i < 5; ++i) assert(outbound.frames[0].data[i] == expected[i]);
    const uint32_t reply_id = response_id(outbound.frames[0].can_id);
    const uint8_t value[] = {0xfe, 0xff};
    assert(engine.feed(reply_id ^ 1, true, false, value, 2, 1) == RmiFeedResult::UNMATCHED);
    assert(engine.feed(reply_id, false, false, value, 2, 1) == RmiFeedResult::NOT_RMI);
    assert(engine.feed(reply_id, true, true, value, 2, 1) == RmiFeedResult::NOT_RMI);
    assert(engine.feed(reply_id, true, false, value, 2, 1) == RmiFeedResult::COMPLETED);
    RmiOutcome outcome;
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    assert(outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE);
    assert(engine.feed(reply_id, true, false, value, 2, 1) == RmiFeedResult::IGNORED_COMPLETED_SESSION);
    RmiGetReply decoded;
    assert(engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK);
    assert(decoded.actual.numeric.raw == 65534 && decoded.actual.encoded != nullptr &&
           decoded.actual.encoded[0] == 0xfe && decoded.actual.encoded_length == 2);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.feed(reply_id, true, false, value, 2, 2) == RmiFeedResult::UNMATCHED);

    // Codec-only synthetic numeric pair: mechanism check, not endpoint permission.
    RmiMultiGetBindingItem numeric_items[2] = {
        {29, 1, 4, Representation::UINT8, 0x10, 0},
        {29, 1, 8, Representation::UINT8, 0x10, 0},
    };
    RmiMultiGetBinding binding{numeric_items, 2};
    assert(engine.start_multi_get(1, binding, 2, 2, outbound) == RmiStartResult::STARTED);
    const uint8_t expected_batch[] = {2, 1, 29, 1, 0x12, 4, 8};
    assert(outbound.frames[0].length == 7);
    for (unsigned i = 0; i < 7; ++i) assert(outbound.frames[0].data[i] == expected_batch[i]);
    const auto batch_id = response_id(outbound.frames[0].can_id);
    const uint8_t modes[] = {2, 1};
    assert(engine.feed(batch_id, true, false, modes, 2, 3) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    RmiMultiGetItemResult batch_items[2];
    RmiMultiGetResult batch;
    batch.items = batch_items;
    batch.capacity = 2;
    batch.count = 0;
    assert(engine.decode_completed_multi_get(outcome.session_index, batch) == RmiCodecStatus::OK);
    assert(batch.count == 2 && batch.items[0].value.numeric.raw == 2 && batch.items[1].value.numeric.raw == 1);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    // No partial result may appear as success on a truncated batch.
    assert(engine.start_multi_get(1, binding, 3, 4, outbound) == RmiStartResult::STARTED);
    assert(engine.feed(response_id(outbound.frames[0].can_id), true, false, modes, 1, 5) ==
           RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::MALFORMED_REPLY);
    std::size_t completed_count = 0;
    assert(engine.completed_values(outcome.session_index, completed_count) == nullptr && completed_count == 0);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Cross-unit wire grouping is a pure codec/mechanism property.
    auto cross_items = numeric_items;
    cross_items[1].unit = 28;
    RmiMultiGetBinding cross_binding{cross_items, 2};
    uint8_t grouped[16] = {};
    std::size_t grouped_length = 0;
    assert(encode_rmi_multi_get(cross_binding, grouped, sizeof(grouped), grouped_length) == RmiCodecStatus::OK);
    const uint8_t cross_expected[] = {2,2,29,1,0x11,4,28,1,0x11,8};
    assert(grouped_length == sizeof(cross_expected));
    for (unsigned i = 0; i < sizeof(cross_expected); ++i) assert(grouped[i] == cross_expected[i]);

    // Grouped two-member TEXT backend mechanism through the shared executor and
    // shared P3-backed P5 stores. Identities are synthetic mechanism inputs, not
    // endpoint permission; the real scoped pair depends on shared P2 declaration
    // reconciliation.
    RmiMultiGetBindingItem text_items[2] = {
        {1, 1, 20, Representation::TEXT, 0x10, 8},
        {26, 1, 4, Representation::TEXT, 0x10, 8},
    };
    RmiMultiGetBinding text_binding{text_items, 2};
    assert(engine.start_multi_get(1, text_binding, 20, 20, outbound) == RmiStartResult::STARTED);
    const uint8_t text_request[] = {2, 2, 1, 1, 0x11, 20, 26, 1, 0x11, 4};
    assert(outbound.count == 2);
    assert(outbound.frames[0].length == 8 && outbound.frames[1].length == 4);
    // 10-byte request => two frames: data[0]=index|final and 7 payload bytes.
    assert(outbound.frames[0].data[0] == 0x00 && outbound.frames[1].data[0] == 0x81);
    {
        std::size_t o = 0;
        for (std::size_t f = 0; f < outbound.count; ++f) {
            for (std::size_t b = 1; b < outbound.frames[f].length; ++b)
                assert(outbound.frames[f].data[b] == text_request[o++]);
        }
        assert(o == sizeof(text_request));
    }
    const auto text_reply_id = response_id(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t first_frame[] = {0x00, 'a', 'b', 'c', 0, 'h', 'e', 'l'};
    const uint8_t second_frame[] = {0x81, 'l', 'o', 0};
    assert(engine.feed(text_reply_id, true, false, first_frame, sizeof(first_frame), 21) ==
           RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(text_reply_id, true, false, second_frame, sizeof(second_frame), 22) ==
           RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    std::size_t length = 0;
    const uint8_t *payload = engine.completed_payload(outcome.session_index, length);
    std::size_t value_count = 0;
    const ValidatedReadValue *values = engine.completed_values(outcome.session_index, value_count);
    assert(payload != nullptr && length == 10 && values != nullptr && value_count == 2);
    assert(values[0].encoded_offset == 0 && values[0].encoded_length == 4 && values[0].text_length == 3);
    assert(values[1].encoded_offset == 4 && values[1].encoded_length == 6 && values[1].text_length == 5);
    ReadSelection text_selections[2] = {
        {{1, 1, 1, 20}, Representation::TEXT, 8, true, true, RmiGetType::ACTUAL},
        {{1, 26, 1, 4}, Representation::TEXT, 8, true, true, RmiGetType::ACTUAL},
    };
    ReportedStore<2, 8> text_store;
    assert(text_store.configure(text_selections, 2));
    const RawStateOrigin origin{outcome.can_id, outcome.extended, outcome.remote_transmission_request};
    auto commit0 = text_store.commit(text_selections[0].source,
        copy_read_value(values[0], payload), outcome.received_ms, origin);
    auto commit1 = text_store.commit(text_selections[1].source,
        copy_read_value(values[1], payload), outcome.received_ms, origin);
    assert(commit0.stored() && commit1.stored() && commit0.commit_id != 0 &&
           commit1.commit_id != 0 && commit0.commit_id != commit1.commit_id);
    ReportedSample<8> sample;
    assert(text_store.copy(text_selections[0].source, sample) && sample.length == 4 &&
           sample.text_length == 3 && sample.encoded[3] == 0);
    assert(text_store.copy(text_selections[1].source, sample) && sample.length == 6 &&
           sample.text_length == 5 && sample.encoded[4] == 'o' && sample.encoded[5] == 0);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // A short grouped text reply rejects the whole group with local origin and
    // never produces per-member success/values.
    assert(engine.start_multi_get(1, text_binding, 21, 30, outbound) == RmiStartResult::STARTED);
    const auto short_id = response_id(outbound.frames[0].can_id);
    const uint8_t short_body[] = {'a', 'b', 'c', 0};
    assert(engine.feed(short_id, true, false, short_body, sizeof(short_body), 31) ==
           RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::MALFORMED_REPLY);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Fragmented single TEXT GET uses a caller-selected NUL-inclusive budget.
    assert(engine.start_get(1, {1, 1, 4, static_cast<uint8_t>(RmiGetType::ACTUAL)},
                            Representation::TEXT, 16, 6, 6000, outbound) == RmiStartResult::STARTED);
    auto text_id = response_id(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t first[] = {0, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    const uint8_t last[] = {0x81, 'h', 0};
    assert(engine.feed(text_id, true, false, first, sizeof(first), 6001) == RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(text_id, true, false, last, sizeof(last), 6002) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    assert(engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK);
    assert(decoded.actual.text_length == 8 && decoded.actual.encoded != nullptr &&
           decoded.actual.encoded[7] == 'h' && decoded.actual.encoded[8] == 0);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Start validation and malformed/fragment/overflow local diagnoses.
    assert(engine.start_get(1, {28, 1, 3, static_cast<uint8_t>(0x90)}, Representation::UINT16, 0, 7, 8000, outbound) ==
           RmiStartResult::INVALID_REQUEST);
    assert(engine.start_get(1, get, Representation::UNKNOWN, 0, 7, 8000, outbound) ==
           RmiStartResult::INVALID_BINDING);
    assert(engine.start_multi_get(1, RmiMultiGetBinding{nullptr, 0}, 7, 8000, outbound) ==
           RmiStartResult::INVALID_BINDING);
    RmiMultiGetBindingItem invalid_text{29, 1, 4, Representation::TEXT, 0x10, 0};
    assert(engine.start_multi_get(1, RmiMultiGetBinding{&invalid_text, 1}, 7, 8000, outbound) ==
           RmiStartResult::INVALID_BINDING);

    // Remote error origin: known code, unknown 0x2D (not a wire error or local
    // cancel), and raw 0 (not NONE).
    assert(engine.start_get(1, get, Representation::UINT16, 0, 8, 10000, outbound) == RmiStartResult::STARTED);
    auto error_id = response_id(outbound.frames[0].can_id) | (1u << 15);
    const uint8_t error_1f[] = {0x1f};
    assert(engine.feed(error_id, true, false, error_1f, 1, 10001) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::REMOTE && outcome.local_cause == RmiLocalCause::NONE &&
           outcome.remote_error_known && outcome.remote_error == RmiWireError::PERMISSION_DENIED &&
           outcome.remote_error_code == 0x1f);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 9, 10010, outbound) == RmiStartResult::STARTED);
    error_id = response_id(outbound.frames[0].can_id) | (1u << 15);
    const uint8_t error_2d[] = {0x2d};
    assert(engine.feed(error_id, true, false, error_2d, 1, 10011) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::REMOTE && outcome.local_cause == RmiLocalCause::NONE &&
           !outcome.remote_error_known && outcome.remote_error_code == 0x2d);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 10, 10020, outbound) == RmiStartResult::STARTED);
    error_id = response_id(outbound.frames[0].can_id) | (1u << 15);
    const uint8_t error_00[] = {0x00};
    assert(engine.feed(error_id, true, false, error_00, 1, 10021) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::REMOTE && !outcome.remote_error_known &&
           outcome.remote_error_code == 0x00);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Remote code 0x29 stays remote origin, distinct from local malformed reply.
    assert(engine.start_get(1, get, Representation::UINT16, 0, 101, 10025, outbound) == RmiStartResult::STARTED);
    error_id = response_id(outbound.frames[0].can_id) | (1u << 15);
    const uint8_t error_29[] = {0x29};
    assert(engine.feed(error_id, true, false, error_29, 1, 10026) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::REMOTE && outcome.remote_error_known &&
           outcome.remote_error == RmiWireError::MALFORMED && outcome.remote_error_code == 0x29 &&
           outcome.local_cause == RmiLocalCause::NONE);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Error-bit-clear value 0x0C is an ordinary successful value.
    assert(engine.start_get(1, get, Representation::UINT16, 0, 11, 10030, outbound) == RmiStartResult::STARTED);
    const uint8_t value_0c[] = {0x0c, 0x00};
    assert(engine.feed(response_id(outbound.frames[0].can_id), true, false, value_0c, 2, 10031) ==
           RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK &&
           engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK &&
           decoded.actual.numeric.raw == 0x000c);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Locally rejected malformed error frame / malformed reply / fragment index /
    // overflow carry LOCAL origin and local cause, distinct from remote codes.
    assert(engine.start_get(1, get, Representation::UINT16, 0, 12, 10040, outbound) == RmiStartResult::STARTED);
    error_id = response_id(outbound.frames[0].can_id) | (1u << 15);
    assert(engine.feed(error_id, true, false, error_1f, 2, 10041) == RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::MALFORMED_ERROR_FRAME &&
           outcome.remote_error_code == 0 && !outcome.remote_error_known);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 13, 10050, outbound) == RmiStartResult::STARTED);
    assert(engine.feed(response_id(outbound.frames[0].can_id), true, false, value, 1, 10051) ==
           RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::MALFORMED_REPLY);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 14, 10060, outbound) == RmiStartResult::STARTED);
    auto fragment_id = response_id(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t wrong_index[] = {1, 1, 0};
    assert(engine.feed(fragment_id, true, false, wrong_index, 3, 10061) == RmiFeedResult::REJECTED_FRAGMENT);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::FRAGMENT_INDEX);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, {1, 1, 4, static_cast<uint8_t>(RmiGetType::ACTUAL)},
                            Representation::TEXT, 16, 15, 10070, outbound) == RmiStartResult::STARTED);
    fragment_id = response_id(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t middle[] = {1, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    const uint8_t overflow[] = {0x82, 'h', 'i', 0};
    assert(engine.feed(fragment_id, true, false, first, sizeof(first), 10071) == RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(fragment_id, true, false, middle, sizeof(middle), 10072) == RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(fragment_id, true, false, overflow, sizeof(overflow), 10073) == RmiFeedResult::REJECTED_OVERFLOW);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::REPLY_OVERFLOW);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Timeout, cancel and transport send failure are explicit local causes.
    engine.expire(10200);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 16, 10200, outbound) == RmiStartResult::STARTED);
    engine.expire(11200);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::TIMEOUT &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::TIMEOUT);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 17, 12000, outbound) == RmiStartResult::STARTED);
    assert(engine.cancel(17));
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::CANCELLED &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::CANCELLED);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 18, 13000, outbound) == RmiStartResult::STARTED);
    assert(engine.local_failure(18, RmiLocalCause::TRANSPORT_SEND_FAILED));
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::TRANSPORT_SEND_FAILED);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Sequence cooldown, lane reserve and bounded failure behavior.
    {
        ReadSequences<1> sequences;
        uint8_t s[4] = {};
        for (unsigned i = 0; i < 3; ++i)
            assert(sequences.reserve_engine(1, 0xfffffff0, s[i]) && s[i] == i);
        assert(!sequences.reserve_engine(1, 0xfffffff0, s[3]));
        assert(sequences.reserve_legacy(1, 3, 0xfffffff0, s[3]) && s[3] == 3);
        uint8_t exhausted = 9;
        assert(!sequences.reserve_legacy(1, 0, 0x10, exhausted) && exhausted == 9);
        sequences.release_engine(1, s[0], 0xfffffff0);
        assert(!sequences.reserve_engine(1, 0x10, s[0]));
        assert(sequences.reserve_engine(1, 0x400, s[0]));
    }
    {
        ReadSequences<1> legacy_held;
        uint8_t first_seq = 9, second_seq = 9, third = 9, fourth = 9;
        assert(legacy_held.reserve_legacy(1, 0, 0, first_seq) && first_seq == 0);
        // The held cooldown sequence 0 must be skipped even though not active.
        assert(legacy_held.reserve_legacy(1, 0, 1, second_seq) && second_seq == 1);
        assert(legacy_held.reserve_legacy(1, 0, 2, third) && third == 2);
        assert(legacy_held.reserve_legacy(1, 0, 3, fourth) && fourth == 3);
        uint8_t none = 9;
        assert(!legacy_held.reserve_legacy(1, 0, 4, none) && none == 9);
        assert(!legacy_held.reserve_engine(1, 4, none));
        // Sequence 0 cools down at t=1000; legacy sequences 1..3 still held.
        assert(legacy_held.reserve_engine(1, 1000, first_seq) && first_seq == 0);
    }

    std::puts("PASS: pure GET/multi-GET/state/fragment/timeout/cancel/origin/sequence checks (assertions not counted)");
}
