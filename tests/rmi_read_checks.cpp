#include "components/zehnder_comfoair_read/read_engine.h"
#include "components/zehnder_comfoair_read/reported_store.h"
#include "tests/read_test_helpers.h"
#include <cassert>
#include <cstdio>

using namespace zehnder_comfoair_q;
using zehnder_read_test::response_id;

static bool absent_value(const RepresentationValue &value) {
    return value.representation == Representation::UNKNOWN && value.numeric.raw == 0 &&
           !value.numeric.is_signed && value.encoded == nullptr && value.encoded_length == 0 &&
           value.text_length == 0;
}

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
    assert(decoded.read_part == 0x10 && decoded.has_actual && !decoded.has_range && !decoded.has_step);
    assert(decoded.actual.numeric.raw == 65534 && decoded.actual.encoded != nullptr &&
           decoded.actual.encoded[0] == 0xfe && decoded.actual.encoded_length == 2);
    assert(absent_value(decoded.minimum) && absent_value(decoded.maximum) && absent_value(decoded.step));
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.feed(reply_id, true, false, value, 2, 2) == RmiFeedResult::UNMATCHED);

    // Canonical Type-selected GET reply layout: RANGE (minimum+maximum only),
    // STEP (step only), and the wire-formable combined masks. Unselected fields
    // stay absent/default and no ACTUAL placeholder is manufactured.
    const RmiGetRequest range_get{0x1c, 1, 3, static_cast<uint8_t>(RmiGetType::RANGE)};
    assert(engine.start_get(1, range_get, Representation::UINT16, 0, 100, 3000, outbound) ==
           RmiStartResult::STARTED);
    assert(outbound.frames[0].data[3] == 0x20);
    uint32_t layout_id = response_id(outbound.frames[0].can_id);
    const uint8_t range_body[] = {99, 0, 100, 0};
    assert(engine.feed(layout_id, true, false, range_body, 4, 3001) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    assert(engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK);
    assert(decoded.read_part == 0x20 && !decoded.has_actual && decoded.has_range && !decoded.has_step);
    assert(absent_value(decoded.actual) && absent_value(decoded.step));
    assert(decoded.minimum.representation == Representation::UINT16 && decoded.minimum.numeric.raw == 99 &&
           decoded.minimum.encoded != nullptr && decoded.minimum.encoded[0] == 99 &&
           decoded.minimum.encoded[1] == 0 && decoded.minimum.encoded_length == 2);
    assert(decoded.maximum.representation == Representation::UINT16 && decoded.maximum.numeric.raw == 100 &&
           decoded.maximum.encoded != nullptr && decoded.maximum.encoded[0] == 100 &&
           decoded.maximum.encoded[1] == 0 && decoded.maximum.encoded_length == 2 &&
           decoded.maximum.encoded == decoded.minimum.encoded + 2);
    {
        std::size_t count = 0;
        const ValidatedReadValue *values = engine.completed_values(outcome.session_index, count);
        assert(values != nullptr && count == 2 && values[0].encoded_offset == 0 &&
               values[0].encoded_length == 2 && values[0].numeric.raw == 99 &&
               values[1].encoded_offset == 2 && values[1].encoded_length == 2 &&
               values[1].numeric.raw == 100);
    }
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    const RmiGetRequest step_get{0x1c, 1, 3, static_cast<uint8_t>(RmiGetType::STEP)};
    assert(engine.start_get(1, step_get, Representation::UINT16, 0, 101, 3010, outbound) ==
           RmiStartResult::STARTED);
    assert(outbound.frames[0].data[3] == 0x40);
    layout_id = response_id(outbound.frames[0].can_id);
    const uint8_t step_body[] = {2, 0};
    assert(engine.feed(layout_id, true, false, step_body, 2, 3011) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    assert(engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK);
    assert(decoded.read_part == 0x40 && !decoded.has_actual && !decoded.has_range && decoded.has_step);
    assert(absent_value(decoded.actual) && absent_value(decoded.minimum) &&
           absent_value(decoded.maximum));
    assert(decoded.step.representation == Representation::UINT16 && decoded.step.numeric.raw == 2 &&
           decoded.step.encoded != nullptr && decoded.step.encoded[0] == 2 &&
           decoded.step.encoded[1] == 0 && decoded.step.encoded_length == 2);
    {
        std::size_t count = 0;
        const ValidatedReadValue *values = engine.completed_values(outcome.session_index, count);
        assert(values != nullptr && count == 1 && values[0].encoded_offset == 0 &&
               values[0].encoded_length == 2 && values[0].numeric.raw == 2);
    }
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // The superseded 8-byte RANGE body and 4-byte STEP body are malformed under
    // the correlated Type+width contract; no body-length type inference occurs.
    assert(engine.start_get(1, range_get, Representation::UINT16, 0, 102, 3020, outbound) ==
           RmiStartResult::STARTED);
    const uint8_t old_range_body[] = {99, 0, 0, 0, 100, 0, 1, 0};
    assert(engine.feed(response_id(outbound.frames[0].can_id), true, false, old_range_body, 8, 3021) ==
           RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::MALFORMED_REPLY);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, step_get, Representation::UINT16, 0, 103, 3030, outbound) ==
           RmiStartResult::STARTED);
    const uint8_t old_step_body[] = {10, 0, 20, 0};
    assert(engine.feed(response_id(outbound.frames[0].can_id), true, false, old_step_body, 4, 3031) ==
           RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::MALFORMED_REPLY);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, range_get, Representation::TEXT, 16, 104, 3040, outbound) ==
           RmiStartResult::INVALID_BINDING);
    assert(engine.start_get(1, step_get, Representation::TEXT, 16, 104, 3040, outbound) ==
           RmiStartResult::INVALID_BINDING);

    // Combined wire masks are a pure codec formability property: they decode
    // correctly when supplied with correlated Type bytes, while the public
    // selected-operation admission separately denies combined RANGE+STEP
    // requests. No engine request is started for these synthetic masks.
    struct CombinedLayout {
        uint8_t type;
        uint8_t length;
        uint8_t body[4];
        bool has_actual, has_range, has_step;
        uint8_t expected[4];
        std::size_t expected_count;
    };
    const CombinedLayout combined_layouts[] = {
        {0x30, 3, {7, 10, 20, 0}, true, true, false, {7, 10, 20, 0}, 3},
        {0x50, 2, {7, 2, 0, 0}, true, false, true, {7, 2, 0, 0}, 2},
        {0x60, 3, {10, 20, 2, 0}, false, true, true, {10, 20, 2, 0}, 3},
        {0x70, 4, {7, 10, 20, 2}, true, true, true, {7, 10, 20, 2}, 4},
    };
    for (const CombinedLayout &layout : combined_layouts) {
        const RmiGetRequest combined_get{0x1d, 1, 8, layout.type};
        RmiGetReply combined_reply;
        assert(decode_rmi_get_reply(combined_get, Representation::UINT8, 0, layout.body, layout.length,
                                    combined_reply) == RmiCodecStatus::OK);
        assert(combined_reply.read_part == layout.type && combined_reply.has_actual == layout.has_actual &&
               combined_reply.has_range == layout.has_range && combined_reply.has_step == layout.has_step);
        std::size_t expected_offset = 0;
        if (layout.has_actual) {
            assert(combined_reply.actual.representation == Representation::UINT8 &&
                   combined_reply.actual.numeric.raw == layout.expected[expected_offset] &&
                   combined_reply.actual.encoded == layout.body + expected_offset &&
                   combined_reply.actual.encoded_length == 1);
            ++expected_offset;
        } else {
            assert(absent_value(combined_reply.actual));
        }
        if (layout.has_range) {
            assert(combined_reply.minimum.representation == Representation::UINT8 &&
                   combined_reply.minimum.numeric.raw == layout.expected[expected_offset] &&
                   combined_reply.minimum.encoded == layout.body + expected_offset &&
                   combined_reply.minimum.encoded_length == 1);
            ++expected_offset;
            assert(combined_reply.maximum.representation == Representation::UINT8 &&
                   combined_reply.maximum.numeric.raw == layout.expected[expected_offset] &&
                   combined_reply.maximum.encoded == layout.body + expected_offset &&
                   combined_reply.maximum.encoded_length == 1);
            ++expected_offset;
        } else {
            assert(absent_value(combined_reply.minimum) && absent_value(combined_reply.maximum));
        }
        if (layout.has_step) {
            assert(combined_reply.step.representation == Representation::UINT8 &&
                   combined_reply.step.numeric.raw == layout.expected[expected_offset] &&
                   combined_reply.step.encoded == layout.body + expected_offset &&
                   combined_reply.step.encoded_length == 1);
            ++expected_offset;
        } else {
            assert(absent_value(combined_reply.step));
        }
        assert(expected_offset == layout.expected_count);
    }

    // Codec-only synthetic numeric pair: pure wire mechanism, not selected
    // operation permission. Public engine multi-GET admission still denies it.
    RmiMultiGetBindingItem numeric_items[2] = {
        {29, 1, 4, Representation::UINT8, 0x10, 0},
        {29, 1, 8, Representation::UINT8, 0x10, 0},
    };
    RmiMultiGetBinding binding{numeric_items, 2};
    uint8_t encoded_batch[16] = {};
    std::size_t encoded_length = 0;
    assert(encode_rmi_multi_get(binding, encoded_batch, sizeof(encoded_batch), encoded_length) ==
           RmiCodecStatus::OK);
    const uint8_t expected_batch[] = {2, 1, 29, 1, 0x12, 4, 8};
    assert(encoded_length == sizeof(expected_batch));
    for (unsigned i = 0; i < sizeof(expected_batch); ++i) assert(encoded_batch[i] == expected_batch[i]);
    const uint8_t modes[] = {2, 1};
    RmiMultiGetItemResult batch_items[2];
    RmiMultiGetResult batch;
    batch.items = batch_items;
    batch.capacity = 2;
    batch.count = 0;
    assert(decode_rmi_multi_get_reply(binding, modes, 2, batch) == RmiCodecStatus::OK);
    assert(batch.count == 2 && batch.items[0].value.numeric.raw == 2 && batch.items[1].value.numeric.raw == 1 &&
           batch.items[0].encoded_offset == 0 && batch.items[1].encoded_offset == 1);
    // No partial codec result may appear as success on a truncated batch.
    RmiMultiGetResult truncated{batch_items, 2, 0};
    assert(decode_rmi_multi_get_reply(binding, modes, 1, truncated) == RmiCodecStatus::INVALID &&
           truncated.count == 0);
    std::size_t completed_count = 0;
    assert(engine.completed_values(0, completed_count) == nullptr && completed_count == 0);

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

    // Grouped two-member scoped TEXT pair mechanism through the shared executor
    // and shared P3-backed P5 stores. These are the accepted NODE 01/01/20 and
    // HMI 0x1a/1/4 identities; the compiler separately pins the exact scoped
    // admission, while this mechanism fixture uses local text budgets of 8.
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

    // The scoped pair accepts a NUL-only empty NODE text value followed by HMI
    // text in a single non-fragmented untagged reply body.
    assert(engine.start_multi_get(1, text_binding, 22, 40, outbound) == RmiStartResult::STARTED);
    const auto empty_pair_id = response_id(outbound.frames[0].can_id);
    const uint8_t empty_pair_body[] = {0, 'x', 0};
    assert(engine.feed(empty_pair_id, true, false, empty_pair_body, sizeof(empty_pair_body), 41) ==
           RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    {
        std::size_t length = 0;
        const uint8_t *body = engine.completed_payload(outcome.session_index, length);
        std::size_t count = 0;
        const ValidatedReadValue *values = engine.completed_values(outcome.session_index, count);
        assert(body != nullptr && length == 3 && values != nullptr && count == 2);
        assert(values[0].encoded_offset == 0 && values[0].encoded_length == 1 &&
               values[0].text_length == 0 && body[0] == 0);
        assert(values[1].encoded_offset == 1 && values[1].encoded_length == 2 &&
               values[1].text_length == 1 && body[1] == 'x' && body[2] == 0);
    }
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Over-budget TEXT in the first pair member rejects the whole group without
    // partial per-member success or samples.
    assert(engine.start_multi_get(1, text_binding, 23, 50, outbound) == RmiStartResult::STARTED);
    const auto over_pair_id = response_id(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t over_first[] = {0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    const uint8_t over_last[] = {0x81, 'h', 0, 'x', 0};
    assert(engine.feed(over_pair_id, true, false, over_first, sizeof(over_first), 51) ==
           RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(over_pair_id, true, false, over_last, sizeof(over_last), 52) ==
           RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::MALFORMED_REPLY);
    std::size_t over_count = 0;
    assert(engine.completed_values(outcome.session_index, over_count) == nullptr && over_count == 0);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Fragmented pair reply overflow beyond the selected 16-byte reply capacity
    // completes locally with REPLY_OVERFLOW and no partial values.
    assert(engine.start_multi_get(1, text_binding, 24, 60, outbound) == RmiStartResult::STARTED);
    const auto overflow_pair_id = response_id(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t pair_frag0[] = {0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    const uint8_t pair_frag1[] = {0x01, 'h', 'i', 'j', 'k', 'l', 'm', 'n'};
    const uint8_t pair_frag2[] = {0x82, 'o', 'p', 0};
    assert(engine.feed(overflow_pair_id, true, false, pair_frag0, sizeof(pair_frag0), 61) ==
           RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(overflow_pair_id, true, false, pair_frag1, sizeof(pair_frag1), 62) ==
           RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(overflow_pair_id, true, false, pair_frag2, sizeof(pair_frag2), 63) ==
           RmiFeedResult::REJECTED_OVERFLOW);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::REPLY_OVERFLOW);
    std::size_t overflow_count = 0;
    assert(engine.completed_values(outcome.session_index, overflow_count) == nullptr && overflow_count == 0);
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
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::TIMEOUT &&
           outcome.received_ms == 0u && outcome.completed_ms == 11200u);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 17, 12000, outbound) == RmiStartResult::STARTED);
    assert(engine.cancel(17, 12500u));
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::CANCELLED &&
           outcome.origin == RmiOutcomeOrigin::LOCAL && outcome.local_cause == RmiLocalCause::CANCELLED &&
           outcome.received_ms == 0u && outcome.completed_ms == 12500u);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 18, 13000, outbound) == RmiStartResult::STARTED);
    assert(engine.local_failure(18, RmiLocalCause::TRANSPORT_SEND_FAILED, 13500u));
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
           outcome.origin == RmiOutcomeOrigin::LOCAL &&
           outcome.local_cause == RmiLocalCause::TRANSPORT_SEND_FAILED &&
           outcome.received_ms == 0u && outcome.completed_ms == 13500u);
    engine.release(outcome.session_index);
    engine.expire(0xFFFFFFF0u);

    // Explicit L3b completion timestamps: completed_ms is the local terminal
    // decision/finalization instant, distinct from received_ms (last accepted
    // reply-frame receipt) and never synthesized from defaults or poll times.
    {
        const RmiGetRequest actual_get{0x1c, 1, 3, static_cast<uint8_t>(RmiGetType::ACTUAL)};
        const RmiGetRequest text_get{1, 1, 4, static_cast<uint8_t>(RmiGetType::ACTUAL)};
        const uint8_t actual_body[] = {0x34, 0x12};
        RmiOutbound send;
        RmiOutcome result;

        RmiEngine<1, 1, 16> ok_engine;
        assert(ok_engine.start_get(1, actual_get, Representation::UINT16, 0, 40, 0x00001000u, send) ==
               RmiStartResult::STARTED);
        assert(ok_engine.feed(response_id(send.frames[0].can_id), true, false, actual_body, 2, 0x00001010u) ==
               RmiFeedResult::COMPLETED);
        assert(ok_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::OK &&
               result.received_ms == 0x00001010u && result.completed_ms == 0x00001010u);
        const RmiOutcome retained_ok = result;
        assert(!ok_engine.pop_outcome(result) && result.completed_ms == retained_ok.completed_ms);
        ok_engine.release(result.session_index);
        ok_engine.expire(0xFFFFFFF0u);
        const RmiGetRequest range_get{0x1c, 1, 3, static_cast<uint8_t>(RmiGetType::RANGE)};
        const uint8_t range_body[] = {1, 0, 2, 0};
        assert(ok_engine.start_get(1, range_get, Representation::UINT16, 0, 41, 0x00002000u, send) ==
               RmiStartResult::STARTED);
        assert(ok_engine.feed(response_id(send.frames[0].can_id), true, false, range_body, 4, 0x00002005u) ==
               RmiFeedResult::COMPLETED);
        assert(ok_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::OK &&
               result.received_ms == 0x00002005u && result.completed_ms == 0x00002005u);
        ok_engine.release(result.session_index);
        ok_engine.expire(0xFFFFFFF0u);
        RmiMultiGetBindingItem multi_items[1] = {
            {26, 1, 4, Representation::TEXT, 0x10, 1},
        };
        const RmiMultiGetBinding multi_binding{multi_items, 1};
        assert(ok_engine.start_multi_get(1, multi_binding, 42, 0x00003000u, send) == RmiStartResult::STARTED);
        const uint8_t multi_body[] = {0};
        assert(ok_engine.feed(response_id(send.frames[0].can_id), true, false, multi_body, 1, 0x00003002u) ==
               RmiFeedResult::COMPLETED);
        assert(ok_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::OK &&
               result.received_ms == 0x00003002u && result.completed_ms == 0x00003002u);
        ok_engine.release(result.session_index);

        RmiEngine<1, 1, 16> remote_engine;
        assert(remote_engine.start_get(1, actual_get, Representation::UINT16, 0, 43, 0x00004000u, send) ==
               RmiStartResult::STARTED);
        const auto error_id = response_id(send.frames[0].can_id) | (1u << 15);
        const uint8_t error_1f[] = {0x1f};
        assert(remote_engine.feed(error_id, true, false, error_1f, 1, 0x00004020u) == RmiFeedResult::COMPLETED);
        assert(remote_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::REMOTE && result.local_cause == RmiLocalCause::NONE &&
               result.remote_error_known && result.remote_error == RmiWireError::PERMISSION_DENIED &&
               result.remote_error_code == 0x1f && result.received_ms == 0x00004020u &&
               result.completed_ms == 0x00004020u);
        remote_engine.release(result.session_index);

        RmiEngine<1, 1, 16> feed_error;
        assert(feed_error.start_get(1, actual_get, Representation::UINT16, 0, 44, 0x00005000u, send) ==
               RmiStartResult::STARTED);
        assert(feed_error.feed(response_id(send.frames[0].can_id) | (1u << 15), true, false, error_1f, 2, 0x00005010u) ==
               RmiFeedResult::REJECTED_MALFORMED);
        assert(feed_error.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL &&
               result.local_cause == RmiLocalCause::MALFORMED_ERROR_FRAME &&
               result.received_ms == 0x00005010u && result.completed_ms == 0x00005010u);
        feed_error.release(result.session_index);
        feed_error.expire(0xFFFFFFF0u);
        assert(feed_error.start_get(1, actual_get, Representation::UINT16, 0, 45, 0x00006000u, send) ==
               RmiStartResult::STARTED);
        const uint8_t short_value[] = {0x01};
        assert(feed_error.feed(response_id(send.frames[0].can_id), true, false, short_value, 1, 0x00006010u) ==
               RmiFeedResult::REJECTED_MALFORMED);
        assert(feed_error.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::MALFORMED_REPLY &&
               result.received_ms == 0x00006010u && result.completed_ms == 0x00006010u);
        feed_error.release(result.session_index);
        feed_error.expire(0xFFFFFFF0u);
        assert(feed_error.start_get(1, actual_get, Representation::UINT16, 0, 46, 0x00007000u, send) ==
               RmiStartResult::STARTED);
        const uint8_t bad_fragment[] = {1, 1, 0};
        assert(feed_error.feed(response_id(send.frames[0].can_id) | (1u << 14), true, false, bad_fragment, 3,
                               0x00007010u) == RmiFeedResult::REJECTED_FRAGMENT);
        assert(feed_error.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::FRAGMENT_INDEX &&
               result.received_ms == 0x00007010u && result.completed_ms == 0x00007010u);
        feed_error.release(result.session_index);
        feed_error.expire(0xFFFFFFF0u);
        assert(feed_error.start_get(1, text_get, Representation::TEXT, 16, 47, 0x00008000u, send) ==
               RmiStartResult::STARTED);
        const auto overflow_id = response_id(send.frames[0].can_id) | (1u << 14);
        const uint8_t frag_ok[] = {0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
        const uint8_t frag_second[] = {0x01, 'h', 'i', 'j', 'k', 'l', 'm', 'n'};
        const uint8_t frag_over[] = {0x82, 'o', 'p', 0};
        assert(feed_error.feed(overflow_id, true, false, frag_ok, 8, 0x00008001u) == RmiFeedResult::FRAGMENT_ACCEPTED);
        assert(feed_error.feed(overflow_id, true, false, frag_second, 8, 0x00008002u) ==
               RmiFeedResult::FRAGMENT_ACCEPTED);
        assert(feed_error.feed(overflow_id, true, false, frag_over, 4, 0x00008003u) ==
               RmiFeedResult::REJECTED_OVERFLOW);
        assert(feed_error.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::REPLY_OVERFLOW &&
               result.received_ms == 0x00008003u && result.completed_ms == 0x00008003u);
        feed_error.release(result.session_index);

        RmiEngine<1, 1, 16> timeout_engine;
        assert(timeout_engine.start_get(1, actual_get, Representation::UINT16, 0, 50, 0x00002000u, send) ==
               RmiStartResult::STARTED);
        timeout_engine.expire(0x00002400u);  // observed expiry after nominal deadline 0x23E8
        assert(timeout_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::TIMEOUT &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::TIMEOUT &&
               result.received_ms == 0u && result.completed_ms == 0x00002400u &&
               result.completed_ms != 0x000023E8u);
        const RmiOutcome timeout_retained = result;
        timeout_engine.expire(0x00003000u);
        assert(!timeout_engine.pop_outcome(result) && result.completed_ms == timeout_retained.completed_ms);
        timeout_engine.release(result.session_index);

        RmiEngine<1, 1, 16> fragment_timeout;
        assert(fragment_timeout.start_get(1, text_get, Representation::TEXT, 16, 51, 0x00003000u, send) ==
               RmiStartResult::STARTED);
        const auto fragment_id = response_id(send.frames[0].can_id) | (1u << 14);
        assert(fragment_timeout.feed(fragment_id, true, false, frag_ok, 8, 0x00003001u) ==
               RmiFeedResult::FRAGMENT_ACCEPTED);
        fragment_timeout.expire(0x000033E8u);
        assert(fragment_timeout.pop_outcome(result) && result.status == RmiOutcomeStatus::TIMEOUT &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::TIMEOUT &&
               result.received_ms == 0x00003001u && result.completed_ms == 0x000033E8u &&
               result.received_ms != result.completed_ms);
        fragment_timeout.release(result.session_index);

        RmiEngine<1, 1, 16> wrap_timeout;
        assert(wrap_timeout.start_get(1, text_get, Representation::TEXT, 16, 52, 0xFFFFFF00u, send) ==
               RmiStartResult::STARTED);
        const auto wrap_id = response_id(send.frames[0].can_id) | (1u << 14);
        assert(wrap_timeout.feed(wrap_id, true, false, frag_ok, 8, 0xFFFFFFF0u) == RmiFeedResult::FRAGMENT_ACCEPTED);
        wrap_timeout.expire(0x000002E8u);
        assert(wrap_timeout.pop_outcome(result) && result.status == RmiOutcomeStatus::TIMEOUT &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::TIMEOUT &&
               result.received_ms == 0xFFFFFFF0u && result.completed_ms == 0x000002E8u &&
               uint32_t(result.completed_ms - 0xFFFFFF00u) == 1000u);
        wrap_timeout.release(result.session_index);

        RmiEngine<1, 1, 16> zero_completion;
        assert(zero_completion.start_get(1, actual_get, Representation::UINT16, 0, 53, 0xFFFFFC18u, send) ==
               RmiStartResult::STARTED);
        zero_completion.expire(0x00000000u);
        assert(zero_completion.pop_outcome(result) && result.status == RmiOutcomeStatus::TIMEOUT &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::TIMEOUT &&
               result.received_ms == 0u && result.completed_ms == 0u);
        zero_completion.release(result.session_index);
        RmiEngine<1, 1, 16> zero_ok;
        assert(zero_ok.start_get(1, actual_get, Representation::UINT16, 0, 54, 0u, send) == RmiStartResult::STARTED);
        assert(zero_ok.feed(response_id(send.frames[0].can_id), true, false, actual_body, 2, 0u) ==
               RmiFeedResult::COMPLETED);
        assert(zero_ok.pop_outcome(result) && result.status == RmiOutcomeStatus::OK &&
               result.received_ms == 0u && result.completed_ms == 0u);
        zero_ok.release(result.session_index);

        RmiEngine<1, 1, 16> cancel_engine;
        assert(cancel_engine.start_get(1, actual_get, Representation::UINT16, 0, 55, 0x00004000u, send) ==
               RmiStartResult::STARTED);
        assert(cancel_engine.cancel(55, 0x00004567u));
        assert(cancel_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::CANCELLED &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::CANCELLED &&
               result.received_ms == 0u && result.completed_ms == 0x00004567u);
        cancel_engine.release(result.session_index);
        cancel_engine.expire(0xFFFFFFF0u);
        assert(cancel_engine.start_get(1, text_get, Representation::TEXT, 16, 56, 0x00005000u, send) ==
               RmiStartResult::STARTED);
        const auto cancel_fragment_id = response_id(send.frames[0].can_id) | (1u << 14);
        assert(cancel_engine.feed(cancel_fragment_id, true, false, frag_ok, 8, 0x00005001u) ==
               RmiFeedResult::FRAGMENT_ACCEPTED);
        assert(cancel_engine.cancel(56, 0x00005678u));
        assert(cancel_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::CANCELLED &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::CANCELLED &&
               result.received_ms == 0x00005001u && result.completed_ms == 0x00005678u &&
               result.received_ms != result.completed_ms);
        cancel_engine.release(result.session_index);

        RmiEngine<1, 1, 16> local_engine;
        assert(local_engine.start_get(1, actual_get, Representation::UINT16, 0, 57, 0x00006000u, send) ==
               RmiStartResult::STARTED);
        assert(local_engine.local_failure(57, RmiLocalCause::TRANSPORT_SEND_FAILED, 0x00006234u));
        assert(local_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL &&
               result.local_cause == RmiLocalCause::TRANSPORT_SEND_FAILED && result.received_ms == 0u &&
               result.completed_ms == 0x00006234u);
        local_engine.release(result.session_index);
        local_engine.expire(0xFFFFFFF0u);
        assert(local_engine.start_get(1, text_get, Representation::TEXT, 16, 58, 0x00007000u, send) ==
               RmiStartResult::STARTED);
        const auto local_fragment_id = response_id(send.frames[0].can_id) | (1u << 14);
        assert(local_engine.feed(local_fragment_id, true, false, frag_ok, 8, 0x00007001u) ==
               RmiFeedResult::FRAGMENT_ACCEPTED);
        assert(local_engine.local_failure(58, RmiLocalCause::STORE_REJECTED, 0x00007234u));
        assert(local_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL && result.local_cause == RmiLocalCause::STORE_REJECTED &&
               result.received_ms == 0x00007001u && result.completed_ms == 0x00007234u);
        local_engine.release(result.session_index);
        local_engine.expire(0xFFFFFFF0u);
        assert(local_engine.start_get(1, actual_get, Representation::UINT16, 0, 59, 0x00008000u, send) ==
               RmiStartResult::STARTED);
        assert(local_engine.local_failure(59, RmiLocalCause::IDENTITY_EXHAUSTED, 0x00008234u));
        assert(local_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::ERROR &&
               result.origin == RmiOutcomeOrigin::LOCAL &&
               result.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED && result.received_ms == 0u &&
               result.completed_ms == 0x00008234u);
        local_engine.release(result.session_index);

        RmiEngine<1, 1, 16> reuse_engine;
        assert(reuse_engine.start_get(1, actual_get, Representation::UINT16, 0, 60, 0x00009000u, send) ==
               RmiStartResult::STARTED);
        assert(reuse_engine.feed(response_id(send.frames[0].can_id), true, false, actual_body, 2, 0x00009001u) ==
               RmiFeedResult::COMPLETED);
        assert(reuse_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::OK &&
               result.completed_ms == 0x00009001u);
        const RmiOutcome previous = result;
        reuse_engine.release(result.session_index);
        reuse_engine.expire(0xFFFFFFF0u);
        assert(reuse_engine.start_get(1, actual_get, Representation::UINT16, 0, 61, 0x0000A000u, send) ==
               RmiStartResult::STARTED);
        reuse_engine.expire(0x0000A400u);
        assert(reuse_engine.pop_outcome(result) && result.status == RmiOutcomeStatus::TIMEOUT &&
               result.received_ms == 0u && result.completed_ms == 0x0000A400u &&
               result.completed_ms != previous.completed_ms && previous.completed_ms == 0x00009001u);
        reuse_engine.release(result.session_index);
    }

    // Public runtime admission: the component/engine boundary validates every
    // direct selected single GET or multi-GET against the generated projection
    // of the shared declarations before allocating a session/sequence or
    // producing outbound frames. All negative cases must fail closed with zero
    // active/completed sessions and zero outbound frames.
    {
        RmiEngine<2, 1, 64> denied_engine;
        auto expect_get_denied = [&](const RmiGetRequest &request, Representation representation,
                                     std::size_t text_capacity, uint32_t transaction) {
            RmiOutbound denied_out;
            const auto result = denied_engine.start_get(1, request, representation, text_capacity, transaction,
                                                        5000, denied_out);
            assert(result == RmiStartResult::NOT_ADMITTED);
            assert(denied_out.count == 0 && denied_engine.active_count() == 0 &&
                   denied_engine.completed_count() == 0);
        };
        expect_get_denied({0x1B, 1, 2, 0x10}, Representation::BOOL, 0, 1000);       // RF lazy side effect
        expect_get_denied({0x19, 1, 2, 0x10}, Representation::BOOL, 0, 1001);       // preheater reset
        expect_get_denied({0x19, 1, 2, 0x10}, Representation::UINT16, 0, 1002);     // wrong representation
        expect_get_denied({0x15, 1, 1, 0x10}, Representation::UINT8, 0, 1003);      // SCHEDULE policy
        expect_get_denied({1, 1, 8, 0x10}, Representation::TEXT, 16, 1004);         // NODE text policy
        expect_get_denied({1, 1, 11, 0x10}, Representation::TEXT, 16, 1005);
        expect_get_denied({1, 1, 12, 0x10}, Representation::TEXT, 16, 1006);
        expect_get_denied({1, 1, 13, 0x10}, Representation::TEXT, 3, 1007);
        expect_get_denied({0x17, 2, 2, 0x20}, Representation::BOOL, 0, 1008);       // selector-0 RANGE
        expect_get_denied({0x17, 2, 2, 0x40}, Representation::BOOL, 0, 1009);       // selector-0 STEP
        expect_get_denied({1, 1, 6, 0x20}, Representation::VERSION, 0, 1010);       // selector-0x0B RANGE
        expect_get_denied({0x1D, 1, 8, 0x10}, Representation::UINT16, 0, 1011);     // representation mismatch
        expect_get_denied({0x1C, 1, 3, 0x10}, Representation::UINT8, 0, 1012);
        expect_get_denied({0x1C, 1, 3, 0x30}, Representation::UINT16, 0, 1013);     // combined part
        expect_get_denied({1, 1, 20, 0x10}, Representation::TEXT, 33, 1014);        // over local bound
        expect_get_denied({26, 1, 4, 0x10}, Representation::TEXT, 33, 1015);
        expect_get_denied({0x1C, 1, 3, 0x10}, Representation::UINT16, 1, 1017);     // text cap on numeric
        expect_get_denied({60, 1, 99, 0x10}, Representation::BOOL, 0, 1018);        // unknown identity
        expect_get_denied({1, 1, 99, 0x10}, Representation::BOOL, 0, 1019);
        RmiOutbound denied_out;
        RmiMultiGetBindingItem numeric_batch[2] = {
            {0x1C, 1, 3, Representation::UINT16, 0x10, 0},
            {0x1D, 1, 4, Representation::UINT8, 0x10, 0},
        };
        assert(denied_engine.start_multi_get(1, {numeric_batch, 2}, 1020, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        assert(denied_out.count == 0 && denied_engine.active_count() == 0 &&
               denied_engine.completed_count() == 0);
        RmiMultiGetBindingItem node_alone[1] = {{1, 1, 20, Representation::TEXT, 0x10, 16}};
        assert(denied_engine.start_multi_get(1, {node_alone, 1}, 1021, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        assert(denied_out.count == 0 && denied_engine.active_count() == 0);
        RmiMultiGetBindingItem duplicate_hmi[2] = {
            {26, 1, 4, Representation::TEXT, 0x10, 16},
            {26, 1, 4, Representation::TEXT, 0x10, 16},
        };
        assert(denied_engine.start_multi_get(1, {duplicate_hmi, 2}, 1022, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        RmiMultiGetBindingItem extra_member[3] = {
            {1, 1, 20, Representation::TEXT, 0x10, 16},
            {26, 1, 4, Representation::TEXT, 0x10, 16},
            {1, 1, 8, Representation::TEXT, 0x10, 16},
        };
        assert(denied_engine.start_multi_get(1, {extra_member, 3}, 1023, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        RmiMultiGetBindingItem wrong_rep_pair[2] = {
            {1, 1, 20, Representation::UINT8, 0x10, 0},
            {26, 1, 4, Representation::TEXT, 0x10, 16},
        };
        assert(denied_engine.start_multi_get(1, {wrong_rep_pair, 2}, 1024, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        RmiMultiGetBindingItem hmi_over_bound[1] = {{26, 1, 4, Representation::TEXT, 0x10, 33}};
        assert(denied_engine.start_multi_get(1, {hmi_over_bound, 1}, 1025, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        RmiMultiGetBindingItem pair_over_bound[2] = {
            {1, 1, 20, Representation::TEXT, 0x10, 16},
            {26, 1, 4, Representation::TEXT, 0x10, 33},
        };
        assert(denied_engine.start_multi_get(1, {pair_over_bound, 2}, 1026, 5000, denied_out) ==
               RmiStartResult::NOT_ADMITTED);
        assert(denied_out.count == 0 && denied_engine.active_count() == 0 &&
               denied_engine.completed_count() == 0);
        RmiEngine<2, 1, 128> wide_denied;
        RmiOutbound wide_out;
        assert(wide_denied.start_get(1, {1, 1, 4, 0x10}, Representation::TEXT, 65, 1027, 5000, wide_out) ==
               RmiStartResult::NOT_ADMITTED);
        assert(wide_out.count == 0 && wide_denied.active_count() == 0 && wide_denied.completed_count() == 0);
    }
    {
        struct AdmittedGetCase {
            RmiGetRequest request;
            Representation representation;
            std::size_t text_capacity;
            uint8_t request_type;
        };
        const AdmittedGetCase admitted_cases[] = {
            {{0x1C, 1, 3, 0x10}, Representation::UINT16, 0, 0x10},
            {{0x1D, 1, 4, 0x10}, Representation::UINT8, 0, 0x10},
            {{0x1D, 1, 8, 0x10}, Representation::UINT8, 0, 0x10},
            {{1, 1, 6, 0x10}, Representation::VERSION, 0, 0x10},
            {{0x1E, 1, 10, 0x10}, Representation::INT16, 0, 0x10},
            {{0x1E, 1, 10, 0x20}, Representation::INT16, 0, 0x20},
            {{0x1E, 1, 10, 0x40}, Representation::INT16, 0, 0x40},
            {{0x1E, 1, 17, 0x10}, Representation::UINT16, 0, 0x10},
            {{0x1E, 1, 17, 0x20}, Representation::UINT16, 0, 0x20},
            {{0x1E, 1, 17, 0x40}, Representation::UINT16, 0, 0x40},
            {{1, 1, 4, 0x10}, Representation::TEXT, 64, 0x10},
            {{1, 1, 20, 0x10}, Representation::TEXT, 32, 0x10},
            {{26, 1, 4, 0x10}, Representation::TEXT, 32, 0x10},
        };
        for (const AdmittedGetCase &item : admitted_cases) {
            RmiEngine<2, 1, 64> admitted;
            RmiOutbound send;
            assert(admitted.start_get(1, item.request, item.representation, item.text_capacity, 1, 0, send) ==
                   RmiStartResult::STARTED);
            assert(admitted.active_count() == 1 && send.count == 1 && send.frames[0].length == 5);
            assert(send.frames[0].data[0] == 1 && send.frames[0].data[1] == item.request.unit &&
                   send.frames[0].data[2] == item.request.subunit &&
                   send.frames[0].data[3] == item.request_type && send.frames[0].data[4] == item.request.property);
        }
        RmiEngine<2, 1, 64> multi_admitted;
        RmiOutbound send;
        RmiMultiGetBindingItem hmi_first[2] = {
            {26, 1, 4, Representation::TEXT, 0x10, 16},
            {1, 1, 20, Representation::TEXT, 0x10, 16},
        };
        assert(multi_admitted.start_multi_get(1, {hmi_first, 2}, 2, 0, send) == RmiStartResult::STARTED);
        assert(multi_admitted.active_count() == 1 && send.count == 2);
        assert(send.frames[0].can_id == send.frames[1].can_id && send.frames[0].length == 8 &&
               send.frames[1].length == 4 && send.frames[0].data[0] == 0x00 && send.frames[1].data[0] == 0x81);
        RmiEngine<2, 1, 64> hmi_multi;
        RmiOutbound hmi_out;
        RmiMultiGetBindingItem hmi_only[1] = {{26, 1, 4, Representation::TEXT, 0x10, 16}};
        assert(hmi_multi.start_multi_get(1, {hmi_only, 1}, 3, 0, hmi_out) == RmiStartResult::STARTED);
        assert(hmi_multi.active_count() == 1 && hmi_out.count == 1 && hmi_out.frames[0].length == 6);
    }
    {
        // Caller-local TEXT budget boundary vectors: exact accepted bytes at
        // the local NUL-inclusive capacity and explicit non-truncating rejection
        // above it (the firmware writer's forced NUL/truncation is remote
        // behaviour, not emulated by this host codec).
        const RmiGetRequest node_text_request{1, 1, 20, 0x10};
        uint8_t boundary_text[32] = {};
        for (std::size_t i = 0; i < 31; ++i) boundary_text[i] = 'a';
        boundary_text[31] = 0;
        RmiGetReply text_reply;
        assert(decode_rmi_get_reply(node_text_request, Representation::TEXT, 32, boundary_text, 32, text_reply) ==
               RmiCodecStatus::OK);
        assert(text_reply.read_part == 0x10 && text_reply.has_actual && text_reply.actual.text_length == 31 &&
               text_reply.actual.encoded_length == 32 && text_reply.actual.encoded[31] == 0);
        uint8_t over_bound_text[33] = {};
        for (std::size_t i = 0; i < 32; ++i) over_bound_text[i] = 'a';
        over_bound_text[32] = 0;
        RmiGetReply rejected_text;
        assert(decode_rmi_get_reply(node_text_request, Representation::TEXT, 32, over_bound_text, 33,
                                    rejected_text) == RmiCodecStatus::INVALID);
        uint8_t unterminated_text[32] = {};
        for (std::size_t i = 0; i < 32; ++i) unterminated_text[i] = 'a';
        assert(decode_rmi_get_reply(node_text_request, Representation::TEXT, 32, unterminated_text, 32,
                                    rejected_text) == RmiCodecStatus::INVALID);
        assert(decode_rmi_get_reply(node_text_request, Representation::TEXT, 32, boundary_text, 32, text_reply) ==
               RmiCodecStatus::OK);
    }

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

    // ---------------------------------------------------------------------
    // Terminal-clock propagation regressions.
    //
    // Every successful terminal decision (cancel, local_failure, feed success,
    // remote error, observed timeout) supplies or records a terminal instant.
    // Releasing that completed session must anchor the 1000 ms sequence
    // cooldown at the terminal instant itself, not at the last cached
    // expire/clock refresh (start, fragment receipt or a later expire). Each
    // case below uses a fresh RmiEngine fixture and independent literal expected
    // times/lanes/counters; no expected value is derived from the engine under
    // test. Terminal rejection paths emit no outbound frames.
    // ---------------------------------------------------------------------
    {
        const RmiGetRequest uint16_get{0x1c, 1, 3, static_cast<uint8_t>(RmiGetType::ACTUAL)};
        const RmiGetRequest text_get{1, 1, 4, static_cast<uint8_t>(RmiGetType::ACTUAL)};
        RmiOutcome result;

        // 1. Direct public cancel with no prior expire/clock refresh: start at
        // 1000, cancel at 2300 -> lane 0 is held until terminal+1000 = 3300.
        {
            RmiEngine<1, 1, 16> cancel_direct;
            RmiOutbound send;
            assert(cancel_direct.start_get(1, uint16_get, Representation::UINT16, 0, 1, 1000u, send) ==
                   RmiStartResult::STARTED);
            assert(send.count == 1);
            assert(cancel_direct.cancel(1, 2300u));
            assert(send.count == 1);  // no TX from terminal rejection
            assert(cancel_direct.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::CANCELLED);
            assert(result.kind == RmiRequestKind::GET);
            assert(result.transaction == 1u);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 2300u);
            cancel_direct.release(result.session_index);
            uint8_t seq = 9;
            assert(cancel_direct.sequence_allocator().reserve_legacy(1, 0, 3299u, seq) && seq == 1);
            assert(cancel_direct.sequence_allocator().reserve_legacy(1, 0, 3300u, seq) && seq == 0);
        }

        // 2. Direct public local_failure with no prior expire: start at 5000,
        // terminal at 7350 -> lane 0 held until 8350.
        {
            RmiEngine<1, 1, 16> local_direct;
            RmiOutbound send;
            assert(local_direct.start_get(1, uint16_get, Representation::UINT16, 0, 1, 5000u, send) ==
                   RmiStartResult::STARTED);
            assert(send.count == 1);
            assert(local_direct.local_failure(1, RmiLocalCause::TRANSPORT_SEND_FAILED, 7350u));
            assert(send.count == 1);  // no TX from terminal rejection
            assert(local_direct.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::ERROR);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::TRANSPORT_SEND_FAILED);
            assert(result.kind == RmiRequestKind::GET);
            assert(result.transaction == 1u);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 7350u);
            local_direct.release(result.session_index);
            uint8_t seq = 9;
            assert(local_direct.sequence_allocator().reserve_legacy(1, 0, 8349u, seq) && seq == 1);
            assert(local_direct.sequence_allocator().reserve_legacy(1, 0, 8350u, seq) && seq == 0);
        }

        // 3. Separated start/receipt/terminal cancel after a partial fragment:
        // start 1000, fragment receipt 1500, cancel 2300. Anchoring at start
        // would expire at 2000 and at receipt at 2500; terminal 2300 expires at
        // 3300.
        {
            RmiEngine<1, 1, 16> cancel_fragment;
            RmiOutbound send;
            assert(cancel_fragment.start_get(1, text_get, Representation::TEXT, 16, 1, 1000u, send) ==
                   RmiStartResult::STARTED);
            assert(send.count == 1);
            const uint32_t fragment_id = response_id(send.frames[0].can_id) | (1u << 14);
            const uint8_t fragment_bytes[] = {0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
            assert(cancel_fragment.feed(fragment_id, true, false, fragment_bytes, sizeof(fragment_bytes),
                                        1500u) == RmiFeedResult::FRAGMENT_ACCEPTED);
            assert(cancel_fragment.cancel(1, 2300u));
            assert(send.count == 1);
            assert(cancel_fragment.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::CANCELLED);
            assert(result.kind == RmiRequestKind::GET);
            assert(result.transaction == 1u);
            assert(result.received_ms == 1500u);
            assert(result.completed_ms == 2300u);
            cancel_fragment.release(result.session_index);
            uint8_t seq = 9;
            assert(cancel_fragment.sequence_allocator().reserve_legacy(1, 0, 3299u, seq) && seq == 1);
            assert(cancel_fragment.sequence_allocator().reserve_legacy(1, 0, 3300u, seq) && seq == 0);
        }

        // 4. Separated start/receipt/terminal local_failure after a partial
        // fragment: start 4000, fragment receipt 4500, local failure 5300 ->
        // lane 0 held until 6300.
        {
            RmiEngine<1, 1, 16> local_fragment;
            RmiOutbound send;
            assert(local_fragment.start_get(1, text_get, Representation::TEXT, 16, 1, 4000u, send) ==
                   RmiStartResult::STARTED);
            assert(send.count == 1);
            const uint32_t fragment_id = response_id(send.frames[0].can_id) | (1u << 14);
            const uint8_t fragment_bytes[] = {0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
            assert(local_fragment.feed(fragment_id, true, false, fragment_bytes, sizeof(fragment_bytes),
                                       4500u) == RmiFeedResult::FRAGMENT_ACCEPTED);
            assert(local_fragment.local_failure(1, RmiLocalCause::STORE_REJECTED, 5300u));
            assert(send.count == 1);
            assert(local_fragment.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::ERROR);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::STORE_REJECTED);
            assert(result.kind == RmiRequestKind::GET);
            assert(result.transaction == 1u);
            assert(result.received_ms == 4500u);
            assert(result.completed_ms == 5300u);
            local_fragment.release(result.session_index);
            uint8_t seq = 9;
            assert(local_fragment.sequence_allocator().reserve_legacy(1, 0, 6299u, seq) && seq == 1);
            assert(local_fragment.sequence_allocator().reserve_legacy(1, 0, 6300u, seq) && seq == 0);
        }

        // 5. Grouped multi-GET terminal path (common mechanism): scoped TEXT
        // pair NODE 01/01/20 + HMI 0x1a/1/4, transaction 7 started at 10000 and
        // directly cancelled at 11200 -> lane 0 held until 12200.
        {
            RmiMultiGetBindingItem pair_items[2] = {
                {1, 1, 20, Representation::TEXT, 0x10, 16},
                {26, 1, 4, Representation::TEXT, 0x10, 16},
            };
            const RmiMultiGetBinding pair_binding{pair_items, 2};
            RmiEngine<1, 1, 64> multi_cancel;
            RmiOutbound send;
            assert(multi_cancel.start_multi_get(1, pair_binding, 7, 10000u, send) == RmiStartResult::STARTED);
            assert(send.count == 2);
            assert(multi_cancel.cancel(7, 11200u));
            assert(send.count == 2);  // no TX from terminal rejection
            assert(multi_cancel.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::CANCELLED);
            assert(result.kind == RmiRequestKind::MULTI_GET);
            assert(result.transaction == 7u);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 11200u);
            multi_cancel.release(result.session_index);
            uint8_t seq = 9;
            assert(multi_cancel.sequence_allocator().reserve_legacy(1, 0, 12199u, seq) && seq == 1);
            assert(multi_cancel.sequence_allocator().reserve_legacy(1, 0, 12200u, seq) && seq == 0);
        }
        // 5b. Fresh multi-GET local_failure: started at 20000, transport send
        // failure at 21350 -> lane 0 held until 22350.
        {
            RmiMultiGetBindingItem pair_items[2] = {
                {1, 1, 20, Representation::TEXT, 0x10, 16},
                {26, 1, 4, Representation::TEXT, 0x10, 16},
            };
            const RmiMultiGetBinding pair_binding{pair_items, 2};
            RmiEngine<1, 1, 64> multi_fail;
            RmiOutbound send;
            assert(multi_fail.start_multi_get(1, pair_binding, 8, 20000u, send) == RmiStartResult::STARTED);
            assert(send.count == 2);
            assert(multi_fail.local_failure(8, RmiLocalCause::TRANSPORT_SEND_FAILED, 21350u));
            assert(send.count == 2);  // no TX from terminal rejection
            assert(multi_fail.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::ERROR);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::TRANSPORT_SEND_FAILED);
            assert(result.kind == RmiRequestKind::MULTI_GET);
            assert(result.transaction == 8u);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 21350u);
            multi_fail.release(result.session_index);
            uint8_t seq = 9;
            assert(multi_fail.sequence_allocator().reserve_legacy(1, 0, 22349u, seq) && seq == 1);
            assert(multi_fail.sequence_allocator().reserve_legacy(1, 0, 22350u, seq) && seq == 0);
        }

        // 6. Zero boundary: 0 is a legitimate terminal timestamp, not a
        // sentinel. Start at 0xFFFFF000, cancel directly at 0 -> lane 0 held
        // until 1000 regardless of the deliberately different start time.
        {
            RmiEngine<1, 1, 16> zero_boundary;
            RmiOutbound send;
            assert(zero_boundary.start_get(1, uint16_get, Representation::UINT16, 0, 1, 0xFFFFF000u, send) ==
                   RmiStartResult::STARTED);
            assert(zero_boundary.cancel(1, 0u));
            assert(zero_boundary.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::CANCELLED);
            assert(result.transaction == 1u);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 0u);
            zero_boundary.release(result.session_index);
            uint8_t seq = 9;
            assert(zero_boundary.sequence_allocator().reserve_legacy(1, 0, 999u, seq) && seq == 1);
            assert(zero_boundary.sequence_allocator().reserve_legacy(1, 0, 1000u, seq) && seq == 0);
        }

        // 7. Wrap boundary: start at 0xFFFFF000, direct cancel at 0xFFFFFF00.
        // Lane 0 stays held through 0x000002E7 (terminal+999 mod 2^32) and is
        // reusable at 0x000002E8 (terminal+1000 mod 2^32).
        {
            RmiEngine<1, 1, 16> wrap_boundary;
            RmiOutbound send;
            assert(wrap_boundary.start_get(1, uint16_get, Representation::UINT16, 0, 1, 0xFFFFF000u, send) ==
                   RmiStartResult::STARTED);
            assert(wrap_boundary.cancel(1, 0xFFFFFF00u));
            assert(wrap_boundary.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::CANCELLED);
            assert(result.transaction == 1u);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 0xFFFFFF00u);
            wrap_boundary.release(result.session_index);
            uint8_t seq = 9;
            assert(wrap_boundary.sequence_allocator().reserve_legacy(1, 0, 0x000002E7u, seq) && seq == 1);
            assert(wrap_boundary.sequence_allocator().reserve_legacy(1, 0, 0x000002E8u, seq) && seq == 0);
        }

        // 8. Public GET reuse/counter boundary positive control: transaction 1
        // starts at 1000 on lane 0/counter 0 and cancels at 2300 (lane 0 held
        // until 3300). Transaction 2 starts at 3299 on lane 1/counter 1 and
        // cancels at 3300 (lane 1 held until 4300). At 3301 lane 0 is reusable
        // and transaction 3 uses lane 0/counter 2.
        {
            RmiEngine<1, 1, 16> reuse_boundary;
            RmiOutbound send1;
            assert(reuse_boundary.start_get(1, uint16_get, Representation::UINT16, 0, 1, 1000u, send1) ==
                   RmiStartResult::STARTED);
            assert(send1.count == 1);
            RmiIdentifier first_id;
            assert(parse_rmi_identifier(send1.frames[0].can_id, true, false, first_id));
            assert(first_id.source == 0x2A && first_id.destination == 1 && first_id.request &&
                   !first_id.error && !first_id.multi);
            assert(first_id.sequence == 0 && first_id.counter == 0);
            assert(reuse_boundary.cancel(1, 2300u));
            assert(send1.count == 1);
            assert(reuse_boundary.pop_outcome(result));
            assert(result.completed_ms == 2300u);
            reuse_boundary.release(result.session_index);
            RmiOutbound send2;
            assert(reuse_boundary.start_get(1, uint16_get, Representation::UINT16, 0, 2, 3299u, send2) ==
                   RmiStartResult::STARTED);
            assert(send2.count == 1);
            RmiIdentifier second_id;
            assert(parse_rmi_identifier(send2.frames[0].can_id, true, false, second_id));
            assert(second_id.sequence == 1 && second_id.counter == 1);
            assert(reuse_boundary.cancel(2, 3300u));
            assert(send2.count == 1);
            assert(reuse_boundary.pop_outcome(result));
            assert(result.completed_ms == 3300u);
            assert(result.session_index == 0u);
            reuse_boundary.release(result.session_index);
            RmiOutbound send3;
            assert(reuse_boundary.start_get(1, uint16_get, Representation::UINT16, 0, 3, 3301u, send3) ==
                   RmiStartResult::STARTED);
            assert(send3.count == 1);
            RmiIdentifier third_id;
            assert(parse_rmi_identifier(send3.frames[0].can_id, true, false, third_id));
            assert(third_id.sequence == 0 && third_id.counter == 2);
        }

        // 9a. Ordinary feed-success positive control: start 1000, valid
        // canonical ACTUAL UINT16 reply {0x34,0x12} at 1600 -> OK terminal
        // 1600, lane 0 held until 2600 (not freed at start+1000 = 2000).
        {
            RmiEngine<1, 1, 16> feed_ok;
            RmiOutbound send;
            assert(feed_ok.start_get(1, uint16_get, Representation::UINT16, 0, 1, 1000u, send) ==
                   RmiStartResult::STARTED);
            const uint8_t actual_body[] = {0x34, 0x12};
            assert(feed_ok.feed(response_id(send.frames[0].can_id), true, false, actual_body, 2, 1600u) ==
                   RmiFeedResult::COMPLETED);
            assert(feed_ok.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::OK);
            assert(result.origin == RmiOutcomeOrigin::NONE);
            assert(result.local_cause == RmiLocalCause::NONE);
            assert(result.kind == RmiRequestKind::GET);
            assert(result.transaction == 1u);
            assert(result.received_ms == 1600u);
            assert(result.completed_ms == 1600u);
            feed_ok.release(result.session_index);
            uint8_t seq = 9;
            assert(feed_ok.sequence_allocator().reserve_legacy(1, 0, 2599u, seq) && seq == 1);
            assert(feed_ok.sequence_allocator().reserve_legacy(1, 0, 2600u, seq) && seq == 0);
        }
        // 9b. Feed success with a LATER expire before pop/release: start 1000,
        // reply at 1600 (OK), then expire(2600) while the completed session is
        // still unreleased. Release must keep the terminal anchor 1600 (lane 0
        // reusable at 2600), not the later expire instant 2600.
        {
            RmiEngine<1, 1, 16> feed_later_expire;
            RmiOutbound send;
            assert(feed_later_expire.start_get(1, uint16_get, Representation::UINT16, 0, 1, 1000u, send) ==
                   RmiStartResult::STARTED);
            const uint8_t actual_body[] = {0x34, 0x12};
            assert(feed_later_expire.feed(response_id(send.frames[0].can_id), true, false, actual_body, 2, 1600u) ==
                   RmiFeedResult::COMPLETED);
            feed_later_expire.expire(2600u);
            assert(feed_later_expire.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::OK);
            assert(result.origin == RmiOutcomeOrigin::NONE);
            assert(result.local_cause == RmiLocalCause::NONE);
            assert(result.received_ms == 1600u);
            assert(result.completed_ms == 1600u);
            feed_later_expire.release(result.session_index);
            uint8_t seq = 9;
            assert(feed_later_expire.sequence_allocator().reserve_legacy(1, 0, 2600u, seq) && seq == 0);
        }
        // 9c. Remote error positive control: start 3000, error-bit frame with
        // body {0x1f} at 3600 -> remote PERMISSION_DENIED, terminal 3600, lane
        // 0 held until 4600.
        {
            RmiEngine<1, 1, 16> remote_error;
            RmiOutbound send;
            assert(remote_error.start_get(1, uint16_get, Representation::UINT16, 0, 1, 3000u, send) ==
                   RmiStartResult::STARTED);
            const uint32_t error_frame_id = response_id(send.frames[0].can_id) | (1u << 15);
            const uint8_t error_body[] = {0x1f};
            assert(remote_error.feed(error_frame_id, true, false, error_body, 1, 3600u) ==
                   RmiFeedResult::COMPLETED);
            assert(remote_error.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::ERROR);
            assert(result.origin == RmiOutcomeOrigin::REMOTE);
            assert(result.local_cause == RmiLocalCause::NONE);
            assert(result.remote_error_known);
            assert(result.remote_error == RmiWireError::PERMISSION_DENIED);
            assert(result.remote_error_code == 0x1f);
            assert(result.received_ms == 3600u);
            assert(result.completed_ms == 3600u);
            remote_error.release(result.session_index);
            uint8_t seq = 9;
            assert(remote_error.sequence_allocator().reserve_legacy(1, 0, 4599u, seq) && seq == 1);
            assert(remote_error.sequence_allocator().reserve_legacy(1, 0, 4600u, seq) && seq == 0);
        }
        // 9d. Observed timeout with a later expire before pop/release: start
        // 0x2000, expire(0x2400) records terminal 0x2400, then expire(0x3000)
        // while unreleased. Release anchors at 0x2400: lane 0 held at 0x27E7
        // (terminal+999), reusable at 0x27E8 (terminal+1000 modulo 2^32).
        {
            RmiEngine<1, 1, 16> timeout_later_expire;
            RmiOutbound send;
            assert(timeout_later_expire.start_get(1, uint16_get, Representation::UINT16, 0, 1, 0x2000u, send) ==
                   RmiStartResult::STARTED);
            timeout_later_expire.expire(0x2400u);
            timeout_later_expire.expire(0x3000u);  // later expire while outcome unreleased
            assert(timeout_later_expire.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::TIMEOUT);
            assert(result.origin == RmiOutcomeOrigin::LOCAL);
            assert(result.local_cause == RmiLocalCause::TIMEOUT);
            assert(result.received_ms == 0u);
            assert(result.completed_ms == 0x2400u);
            timeout_later_expire.release(result.session_index);
            uint8_t seq = 9;
            assert(timeout_later_expire.sequence_allocator().reserve_legacy(1, 0, 0x27E7u, seq) && seq == 1);
            assert(timeout_later_expire.sequence_allocator().reserve_legacy(1, 0, 0x27E8u, seq) && seq == 0);
        }

        // 10a. Failed/nonexistent transaction guards must not fabricate an
        // outcome, refresh the clock or advance the terminal anchor. Start
        // tx 9 at 1000; failed calls at 5000 leave the active session intact;
        // real cancel at 2300 anchors lane 0 cooldown at 2300 (until 3300).
        {
            RmiEngine<1, 1, 16> guards_active;
            RmiOutbound send;
            assert(guards_active.start_get(1, uint16_get, Representation::UINT16, 0, 9, 1000u, send) ==
                   RmiStartResult::STARTED);
            assert(send.count == 1);
            assert(!guards_active.cancel(999, 5000u));
            assert(!guards_active.local_failure(9, RmiLocalCause::NONE, 5000u));
            assert(!guards_active.local_failure(999, RmiLocalCause::STORE_REJECTED, 5000u));
            assert(guards_active.active_count() == 1);
            assert(guards_active.completed_count() == 0);
            assert(!guards_active.pop_outcome(result));
            assert(guards_active.cancel(9, 2300u));
            assert(guards_active.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.transaction == 9u);
            assert(result.completed_ms == 2300u);
            assert(!guards_active.cancel(9, 6000u));
            assert(!guards_active.local_failure(9, RmiLocalCause::TRANSPORT_SEND_FAILED, 6000u));
            assert(!guards_active.pop_outcome(result));
            guards_active.release(result.session_index);
            uint8_t seq = 9;
            assert(guards_active.sequence_allocator().reserve_legacy(1, 0, 3299u, seq) && seq == 1);
            assert(guards_active.sequence_allocator().reserve_legacy(1, 0, 3300u, seq) && seq == 0);
        }
        // 10b. Completed-session guards: start 1000, valid reply at 1500 (OK),
        // pop; cancel/local_failure at 5000 are refused and cannot overwrite.
        // Release anchors at terminal 1500 (lane 0 held at 2499, reusable at
        // 2500). Duplicate and out-of-range releases are no-ops and preserve
        // the active/completed counts and held lanes.
        {
            RmiEngine<1, 1, 16> guards_completed;
            RmiOutbound send;
            assert(guards_completed.start_get(1, uint16_get, Representation::UINT16, 0, 1, 1000u, send) ==
                   RmiStartResult::STARTED);
            const uint8_t actual_body[] = {0x34, 0x12};
            assert(guards_completed.feed(response_id(send.frames[0].can_id), true, false, actual_body, 2,
                                         1500u) == RmiFeedResult::COMPLETED);
            assert(guards_completed.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::OK);
            assert(result.completed_ms == 1500u);
            const uint8_t completed_session = result.session_index;
            assert(!guards_completed.cancel(1, 5000u));
            assert(!guards_completed.local_failure(1, RmiLocalCause::STORE_REJECTED, 5000u));
            assert(!guards_completed.pop_outcome(result));
            guards_completed.release(completed_session);
            uint8_t seq = 9;
            assert(guards_completed.sequence_allocator().reserve_legacy(1, 0, 2499u, seq) && seq == 1);
            assert(guards_completed.sequence_allocator().reserve_legacy(1, 0, 2500u, seq) && seq == 0);
            guards_completed.release(completed_session);  // duplicate release: no-op
            guards_completed.release(9);                  // out-of-range release: no-op
            assert(guards_completed.active_count() == 0);
            assert(guards_completed.completed_count() == 0);
            // The no-op releases must not free or alter the held lanes: at 2500
            // lane 0 (held since 2500) and lane 1 (held since 2499) are still
            // held, so the next free preferred-0 lane is lane 2.
            assert(guards_completed.sequence_allocator().reserve_legacy(1, 0, 2500u, seq) && seq == 2);
        }
        // 10c. Session bounds preserved: RmiEngine<1,1,16> holds one active
        // session. A second start with a different transaction returns
        // NO_SESSION with no outbound frame; the first cancels/releases with
        // the same terminal cooldown as case 1.
        {
            RmiEngine<1, 1, 16> bounds_engine;
            RmiOutbound first_send;
            assert(bounds_engine.start_get(1, uint16_get, Representation::UINT16, 0, 1, 1000u, first_send) ==
                   RmiStartResult::STARTED);
            assert(first_send.count == 1);
            RmiOutbound second_send;
            assert(bounds_engine.start_get(1, uint16_get, Representation::UINT16, 0, 2, 1000u, second_send) ==
                   RmiStartResult::NO_SESSION);
            assert(second_send.count == 0);
            assert(bounds_engine.active_count() == 1);
            assert(bounds_engine.completed_count() == 0);
            assert(bounds_engine.cancel(1, 2300u));
            assert(bounds_engine.pop_outcome(result));
            assert(result.status == RmiOutcomeStatus::CANCELLED);
            assert(result.transaction == 1u);
            assert(result.completed_ms == 2300u);
            bounds_engine.release(result.session_index);
            uint8_t seq = 9;
            assert(bounds_engine.sequence_allocator().reserve_legacy(1, 0, 3299u, seq) && seq == 1);
            assert(bounds_engine.sequence_allocator().reserve_legacy(1, 0, 3300u, seq) && seq == 0);
        }
    }

    std::puts("PASS: pure GET/multi-GET/state/fragment/timeout/cancel/origin/sequence checks (assertions not counted)");
}
