#include "components/zehnder_comfoair_read/read_engine.h"
#include "components/zehnder_comfoair_read/reported_store.h"
#include <cassert>
#include <cstdio>

using namespace zehnder_comfoair_q;
int main() {
    RmiEngine<3, 1, 16> engine;
    RmiOutbound outbound;
    RmiGetRequest get{0x1c, 1, 3, RmiGetType::ACTUAL};
    assert(engine.start_get(1, get, Representation::UINT16, 0, 1, 0xfffffff0, outbound) == RmiStartResult::STARTED);
    assert(outbound.count == 1 && outbound.frames[0].length == 5);
    const uint8_t expected[] = {1, 28, 1, 0x10, 3};
    for (unsigned i = 0; i < 5; ++i) assert(outbound.frames[0].data[i] == expected[i]);
    const uint32_t reply_id = make_rmi_response_expectation(outbound.frames[0].can_id);
    const uint8_t value[] = {0xfe, 0xff};
    assert(engine.feed(reply_id ^ 1, true, false, value, 2, 1) == RmiFeedResult::UNMATCHED);
    assert(engine.feed(reply_id, false, false, value, 2, 1) == RmiFeedResult::NOT_RMI);
    assert(engine.feed(reply_id, true, true, value, 2, 1) == RmiFeedResult::NOT_RMI);
    assert(engine.feed(reply_id, true, false, value, 2, 1) == RmiFeedResult::COMPLETED);
    RmiOutcome outcome;
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    RmiGetReply decoded;
    assert(engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK);
    assert(decoded.actual.numeric.raw == 65534);
    engine.release(outcome.session_index);
    assert(engine.feed(reply_id, true, false, value, 2, 2) == RmiFeedResult::UNMATCHED);

    RmiMultiGetBinding binding;
    // Codec-only fixture, NOT installation permission. These numeric property
    // rows are explicitly rejected by the production selection compiler.
    binding.count = 2;
    binding.items[0] = {29, 1, 4, Representation::UINT8, 0x10, 0};
    binding.items[1] = {29, 1, 8, Representation::UINT8, 0x10, 0};
    assert(engine.start_multi_get(1, binding, 2, 2, outbound) == RmiStartResult::STARTED);
    const uint8_t expected_batch[] = {2, 1, 29, 1, 0x12, 4, 8};
    assert(outbound.frames[0].length == 7);
    for (unsigned i = 0; i < 7; ++i) assert(outbound.frames[0].data[i] == expected_batch[i]);
    const auto batch_id = make_rmi_response_expectation(outbound.frames[0].can_id);
    const uint8_t modes[] = {2, 1};
    assert(engine.feed(batch_id, true, false, modes, 2, 3) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    RmiMultiGetResult batch;
    assert(engine.decode_completed_multi_get(outcome.session_index, batch) == RmiCodecStatus::OK);
    assert(batch.count == 2 && batch.items[0].value.numeric.raw == 2 && batch.items[1].value.numeric.raw == 1);
    engine.release(outcome.session_index);
    // No partial result may appear as success on a truncated batch.
    assert(engine.start_multi_get(1, binding, 3, 4, outbound) == RmiStartResult::STARTED);
    assert(engine.feed(make_rmi_response_expectation(outbound.frames[0].can_id), true, false, modes, 1, 5) == RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR);
    engine.release(outcome.session_index);

    auto cross_unit = binding;
    cross_unit.items[1].unit = 28;
    uint8_t grouped[16] = {};
    std::size_t grouped_length = 0;
    assert(encode_rmi_multi_get(cross_unit, grouped, sizeof(grouped), grouped_length) == RmiCodecStatus::OK);
    const uint8_t cross_expected[] = {2,2,29,1,0x11,4,28,1,0x11,8};
    assert(grouped_length == sizeof(cross_expected));
    for (unsigned i = 0; i < sizeof(cross_expected); ++i) assert(grouped[i] == cross_expected[i]);

    ReportedStore<1, 2> store;
    ReadSelection selection{{1, 28, 1, 3}, Representation::UINT16, 0, true, true};
    assert(store.configure(&selection, 1));
    ReportedSample<2> sample;
    assert(!store.copy(selection.source, sample));
    const ValidatedReadValue typed{Representation::UINT16, {65534, false}, 0, 2, 0};
    assert(store.commit(selection.source, typed, value, 2, 0xfffffff0, reply_id, 1));
    assert(store.copy(selection.source, sample));
    assert(sample.encoded[0] == 0xfe && sample.encoded[1] == 0xff && sample.fresh(0x10, 32));
    assert(!store.commit(selection.source, typed, value, 1, 2, 3, 2));
    ReportedSample<2> same;
    assert(store.copy(selection.source, same) && same.commit_id == 1 && same.received_ms == 0xfffffff0);

    engine.expire(2000);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 4, 2000, outbound) == RmiStartResult::STARTED);
    engine.expire(3000);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::TIMEOUT);
    engine.release(outcome.session_index);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 5, 4000, outbound) == RmiStartResult::STARTED);
    assert(engine.cancel(5));
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::CANCELLED);
    engine.release(outcome.session_index);

    // Fragmented text uses a caller-selected NUL-inclusive budget, never length typing.
    assert(engine.start_get(1, {1, 1, 4, RmiGetType::ACTUAL}, Representation::TEXT, 16, 6, 6000, outbound) == RmiStartResult::STARTED);
    auto text_id = make_rmi_response_expectation(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t first[] = {0, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    const uint8_t last[] = {0x81, 'h', 0};
    assert(engine.feed(text_id, true, false, first, sizeof(first), 6001) == RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(text_id, true, false, last, sizeof(last), 6002) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::OK);
    assert(engine.decode_completed_get(outcome.session_index, decoded) == RmiCodecStatus::OK);
    assert(decoded.actual.text_length == 8 && decoded.actual.text[7] == 'h');
    engine.release(outcome.session_index);

    // Error frames, malformed widths and fragment order never become OK/zero.
    assert(engine.start_get(1, {28,1,3,static_cast<RmiGetType>(0x90)}, Representation::UINT16, 0, 7, 8000, outbound) == RmiStartResult::INVALID_REQUEST);
    assert(engine.start_get(1, get, Representation::UNKNOWN, 0, 7, 8000, outbound) == RmiStartResult::INVALID_BINDING);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 7, 8000, outbound) == RmiStartResult::STARTED);
    auto error_id = make_rmi_response_expectation(outbound.frames[0].can_id) | (1u << 15);
    const uint8_t error[] = {0x1f};
    assert(engine.feed(error_id, true, false, error, 1, 8001) == RmiFeedResult::COMPLETED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR && outcome.error == RmiError::PERMISSION_DENIED);
    engine.release(outcome.session_index);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 8, 10000, outbound) == RmiStartResult::STARTED);
    auto malformed_id = make_rmi_response_expectation(outbound.frames[0].can_id);
    assert(engine.feed(malformed_id, true, false, value, 1, 10001) == RmiFeedResult::REJECTED_MALFORMED);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR);
    engine.release(outcome.session_index);
    assert(engine.start_get(1, get, Representation::UINT16, 0, 9, 12000, outbound) == RmiStartResult::STARTED);
    auto fragment_id = make_rmi_response_expectation(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t wrong_index[] = {1, 1, 0};
    assert(engine.feed(fragment_id, true, false, wrong_index, 3, 12001) == RmiFeedResult::REJECTED_FRAGMENT);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR);
    engine.release(outcome.session_index);
    assert(engine.start_get(1, {1,1,4,RmiGetType::ACTUAL}, Representation::TEXT, 16, 10, 14000, outbound) == RmiStartResult::STARTED);
    fragment_id = make_rmi_response_expectation(outbound.frames[0].can_id) | (1u << 14);
    const uint8_t middle[] = {1, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    const uint8_t overflow[] = {0x82, 'h', 'i', 0};
    assert(engine.feed(fragment_id, true, false, first, sizeof(first), 14001) == RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(fragment_id, true, false, middle, sizeof(middle), 14002) == RmiFeedResult::FRAGMENT_ACCEPTED);
    assert(engine.feed(fragment_id, true, false, overflow, sizeof(overflow), 14003) == RmiFeedResult::REJECTED_OVERFLOW);
    assert(engine.pop_outcome(outcome) && outcome.status == RmiOutcomeStatus::ERROR);
    engine.release(outcome.session_index);

    ReadSequences<1> sequences;
    uint8_t s[4] = {};
    for (unsigned i = 0; i < 3; ++i) assert(sequences.reserve_engine(1, 0xfffffff0, s[i]));
    assert(!sequences.reserve_engine(1, 0xfffffff0, s[3]));
    assert(sequences.reserve_legacy(1, 3, 0xfffffff0, s[3]) && s[3] == 3);
    assert(sequences.reserve_legacy(1, 0, 0x10, s[3]) && s[3] == 3);
    sequences.release_engine(1, s[0], 0xfffffff0);
    assert(!sequences.reserve_engine(1, 0x10, s[0]));
    assert(sequences.reserve_engine(1, 0x400, s[0]));
    std::puts("PASS: pure GET/multi-GET/state/fragment/timeout/cancel/sequence checks (assertions not counted)");
}
