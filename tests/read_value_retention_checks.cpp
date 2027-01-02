// Structured P5 result retention/adoption checks only: no protocol request,
// frame feed, replay or sequence exercise. Uses the accepted shared P2 values and
// the accepted shared P3 persistent-source core.
#include "components/zehnder_comfoair_read/reported_store.h"
#include "components/zehnder_comfoair_read/read_engine.h"
#include <cassert>
#include <cstdio>

using namespace zehnder_comfoair_q;

static RepresentationValue value_of(Representation representation, WireValue numeric, const uint8_t *encoded,
                                    std::size_t encoded_length, std::size_t text_length = 0) {
    RepresentationValue value;
    value.representation = representation;
    value.numeric = numeric;
    value.encoded = encoded;
    value.encoded_length = encoded_length;
    value.text_length = text_length;
    return value;
}

int main() {
    ReadSelection actual{{1, 28, 1, 3}, Representation::UINT16, 0, true, true};
    ReportedStore<1, 2> store;
    assert(store.configure(&actual, 1));
    ReportedSample<2> sample;
    assert(!store.copy(actual.source, sample));
    assert(store.status(actual.source, 0, 10) == RawStateStatus::ABSENT);
    uint32_t age = 0;
    assert(!store.get_age_ms(actual.source, 17, age));

    uint8_t buffer[] = {0, 0, 42, 0};
    const ValidatedReadValue retained{Representation::UINT16, {42, false}, 2, 2, 0};
    const auto borrowed = copy_read_value(retained, buffer);
    assert(borrowed.encoded == buffer + 2 && borrowed.encoded_length == 2 && borrowed.text_length == 0);
    const RawStateOrigin origin{0x12345u, true, false};

    // Rejected commits leave absence intact and consume no accepted identity.
    uint8_t wrong_byte[] = {42};
    auto wrong_type = value_of(Representation::UINT8, {42, false}, wrong_byte, 1);
    assert(store.commit(actual.source, wrong_type, 17, origin).status == RawStateCommit::TYPE_MISMATCH);
    uint8_t wrong_width[] = {42};
    auto width_bad = value_of(Representation::UINT16, {42, false}, wrong_width, 1);
    assert(store.commit(actual.source, width_bad, 17, origin).status == RawStateCommit::WIDTH_MISMATCH);
    auto no_bytes = value_of(Representation::UINT16, {42, false}, nullptr, 2);
    assert(store.commit(actual.source, no_bytes, 17, origin).status == RawStateCommit::INVALID_INPUT);
    uint8_t noncanonical[] = {0x2a, 0x80};
    auto invalid_canonical = value_of(Representation::UINT16, {0x10000u, false}, noncanonical, 2);
    assert(store.commit(actual.source, invalid_canonical, 17, origin).status == RawStateCommit::INVALID_VALUE);
    ReadSource missing{1, 28, 1, 4};
    assert(store.commit(missing, borrowed, 17, origin).status == RawStateCommit::UNSELECTED);
    assert(!store.copy(actual.source, sample));

    const auto first = store.commit(actual.source, borrowed, 17, origin);
    assert(first.stored() && first.commit_id == 1);
    assert(store.copy(actual.source, sample));
    buffer[2] = 0;
    buffer[3] = 0;
    assert(sample.value.raw == 42 && !sample.value.is_signed && sample.encoded[0] == 42 &&
           sample.encoded[1] == 0 && sample.length == 2 && sample.representation == Representation::UINT16 &&
           sample.received_ms == 17 && sample.commit_id == 1 && sample.can_id == 0x12345u &&
           sample.extended && !sample.remote_transmission_request && sample.present);
    assert(store.status(actual.source, 17, 0) == RawStateStatus::PRESENT);
    assert(store.status(actual.source, 18, 0) == RawStateStatus::STALE);
    const RawStateOrigin wrapped_origin{0x1, true, false};
    uint8_t wrapped_bytes[] = {42, 0};
    const auto wrapped_value = value_of(Representation::UINT16, {42, false}, wrapped_bytes, 2);
    const auto wrapped = store.commit(actual.source, wrapped_value, 0xfffffff0u, wrapped_origin);
    assert(wrapped.stored() && wrapped.commit_id == 2);
    assert(store.copy(actual.source, sample) && sample.commit_id == 2);
    assert(store.get_age_ms(actual.source, 0x00000010u, age) && age == 32);
    assert(store.status(actual.source, 0x00000010u, 32) == RawStateStatus::PRESENT);
    assert(store.status(actual.source, 0x00000010u, 31) == RawStateStatus::STALE);

    // Repeating the same source/value/time allocates a distinct accepted id; an
    // earlier copy keeps its original identity and bytes.
    uint8_t repeat_bytes[] = {42, 0};
    auto repeat_value = value_of(Representation::UINT16, {42, false}, repeat_bytes, 2);
    const auto repeat = store.commit(actual.source, repeat_value, 0xfffffff0u, wrapped_origin);
    assert(repeat.stored() && repeat.commit_id == 3);
    assert(store.commit(actual.source, wrong_type, 19, origin).status == RawStateCommit::TYPE_MISMATCH);
    ReportedSample<2> retained_first;
    assert(store.copy(actual.source, retained_first));
    assert(retained_first.commit_id == 3 && retained_first.value.raw == 42);
    assert(sample.commit_id == 2);

    // Accepted reconfigure clears samples but preserves the accepted-ID high-water;
    // a rejected reconfigure preserves both the sample and high-water.
    ReadSelection replacement{{1, 28, 1, 3}, Representation::UINT8, 0, true, false};
    assert(store.configure(&replacement, 1));
    assert(!store.copy(actual.source, sample));
    ReadSelection invalid_text{{1, 28, 1, 3}, Representation::TEXT, 0, true, false};
    assert(!store.configure(&invalid_text, 1));
    uint8_t byte42[] = {42};
    auto byte_value = value_of(Representation::UINT8, {42, false}, byte42, 1);
    const auto after_reconfigure = store.commit(actual.source, byte_value, 20, origin);
    assert(after_reconfigure.stored() && after_reconfigure.commit_id == 4);
    assert(!store.configure(&invalid_text, 1));
    assert(store.copy(actual.source, sample) && sample.commit_id == 4 && sample.value.raw == 42);
    const auto after_rejected_configure = store.commit(actual.source, byte_value, 21, origin);
    assert(after_rejected_configure.stored() && after_rejected_configure.commit_id == 5);

    // TEXT retains exact NUL-inclusive bytes in the shared core; no inline text
    // array exists in the canonical P2 value or P5 retained DTO.
    ReadSelection text{{1, 26, 1, 4}, Representation::TEXT, 4, true, false};
    ReportedStore<1, 4> text_store;
    assert(text_store.configure(&text, 1));
    const uint8_t text_bytes[] = {'a', 'b', 'c', 0};
    const auto text_value = value_of(Representation::TEXT, {}, text_bytes, 4, 3);
    const auto text_commit = text_store.commit(text.source, text_value, 22, origin);
    assert(text_commit.stored() && text_commit.commit_id == 1);
    ReportedSample<4> text_sample;
    assert(text_store.copy(text.source, text_sample) && text_sample.text_length == 3 &&
           text_sample.length == 4 && text_sample.encoded[2] == 'c' && text_sample.encoded[3] == 0);
    float formatted = 0;
    assert(!reported_numeric(text_sample, formatted));
    const uint8_t bad_text[] = {'a', 'b', 'c', 'd'};
    const auto unterminated = value_of(Representation::TEXT, {}, bad_text, 4, 3);
    assert(text_store.commit(text.source, unterminated, 23, origin).status == RawStateCommit::INVALID_VALUE);
    const uint8_t long_text[] = {'a', 'b', 'c', 'd', 0};
    const auto over_budget = value_of(Representation::TEXT, {}, long_text, 5, 4);
    assert(text_store.commit(text.source, over_budget, 23, origin).status == RawStateCommit::WIDTH_MISMATCH);
    const auto text_zero_capacity = value_of(Representation::TEXT, {}, text_bytes, 4, 3);
    ReadSelection bad_text_selection{{1, 26, 1, 4}, Representation::TEXT, 0, true, false};
    ReportedStore<1, 4> bad_text_store;
    assert(!bad_text_store.configure(&bad_text_selection, 1));
    assert(text_store.copy(text.source, text_sample) && text_sample.commit_id == 1 &&
           text_store.commit(text.source, text_zero_capacity, 24, origin).commit_id == 2);

    // Numeric presentation policy is explicit P5 serving, not store authority.
    ReadSelection numeric{{1, 28, 1, 3}, Representation::UINT16, 0, true, false};
    ReportedStore<1, 2> numeric_store;
    assert(numeric_store.configure(&numeric, 1));
    uint8_t small_bytes[] = {42, 0};
    const auto small = numeric_store.commit(numeric.source, value_of(Representation::UINT16, {42, false}, small_bytes, 2), 25, origin);
    assert(small.stored() && numeric_store.copy(numeric.source, sample) && reported_numeric(sample, formatted) && formatted == 42);
    ReadSelection wide_selection{{1, 28, 1, 3}, Representation::UINT32, 0, true, false};
    ReportedStore<1, 4> wide_store;
    assert(wide_store.configure(&wide_selection, 1));
    uint8_t wide_bytes[] = {1, 0, 0, 1};
    assert(wide_store.commit(wide_selection.source, value_of(Representation::UINT32, {16777217u, false}, wide_bytes, 4), 26, origin).stored());
    ReportedSample<4> wide_sample;
    assert(wide_store.copy(wide_selection.source, wide_sample) && !reported_numeric(wide_sample, formatted));
    ReportedSample<2> absent_sample;
    assert(!reported_numeric(absent_sample, formatted));

    // Descriptor partition: selected-field shared-core stores with P5 descriptor
    // identity/presence, exact selected-field bytes, prevalidated atomicity,
    // copy-only access and ACTUAL isolation.
    assert(store.copy(actual.source, sample));
    const auto actual_before_descriptor = sample;
    ReadSelection descriptor_selection = actual;
    descriptor_selection.read_part = RmiGetType::RANGE;
    descriptor_selection.expose = false;
    DescriptorStore<1, 4> descriptor_store;
    assert(descriptor_store.configure(&descriptor_selection, 1));
    DescriptorSample<4> descriptor;
    assert(!descriptor_store.copy(actual.source, RmiGetType::RANGE, descriptor));
    assert(descriptor_store.status(actual.source, RmiGetType::RANGE, 30, 1) == RawStateStatus::ABSENT);
    const uint8_t descriptor_bytes[] = {99, 0, 100, 0};
    RmiGetReply range_reply;
    range_reply.read_part = 0x20;
    range_reply.has_range = true;
    range_reply.minimum = value_of(Representation::UINT16, {99, false}, descriptor_bytes + 0, 2);
    range_reply.maximum = value_of(Representation::UINT16, {100, false}, descriptor_bytes + 2, 2);
    // Presence/read-part mismatches and a malformed later field are rejected
    // before any field store mutates; no ACTUAL placeholder is manufactured.
    auto wrong_presence = range_reply;
    wrong_presence.has_actual = true;
    assert(descriptor_store.commit({actual.source, RmiGetType::RANGE}, wrong_presence, 27, origin).status ==
           RawStateCommit::INVALID_VALUE);
    auto wrong_part = range_reply;
    wrong_part.read_part = 0x40;
    assert(descriptor_store.commit({actual.source, RmiGetType::RANGE}, wrong_part, 27, origin).status ==
           RawStateCommit::INVALID_VALUE);
    auto bad_descriptor_values = range_reply;
    bad_descriptor_values.maximum.representation = Representation::UINT8;
    const auto bad_descriptor =
        descriptor_store.commit({actual.source, RmiGetType::RANGE}, bad_descriptor_values, 27, origin);
    assert(bad_descriptor.status == RawStateCommit::TYPE_MISMATCH && bad_descriptor.commit_id == 0);
    auto old_four_field = range_reply;
    old_four_field.actual = value_of(Representation::UINT16, {7, false}, descriptor_bytes, 2);
    old_four_field.has_actual = true;
    old_four_field.has_step = true;
    old_four_field.step = value_of(Representation::UINT16, {1, false}, descriptor_bytes, 2);
    assert(descriptor_store.commit({actual.source, RmiGetType::RANGE}, old_four_field, 27, origin).status ==
           RawStateCommit::INVALID_VALUE);
    assert(!descriptor_store.copy(actual.source, RmiGetType::RANGE, descriptor));
    const auto descriptor_commit = descriptor_store.commit({actual.source, RmiGetType::RANGE}, range_reply, 27, origin);
    assert(descriptor_commit.stored() && descriptor_commit.commit_id == 1);
    assert(descriptor_store.copy(actual.source, RmiGetType::RANGE, descriptor));
    assert(descriptor.read_part == RmiGetType::RANGE && descriptor.has_range &&
           !descriptor.has_actual && !descriptor.has_step && descriptor.minimum.raw == 99 &&
           descriptor.maximum.raw == 100 && descriptor.length == 4 &&
           descriptor.encoded[0] == 99 && descriptor.encoded[1] == 0 &&
           descriptor.encoded[2] == 100 && descriptor.encoded[3] == 0 &&
           descriptor.received_ms == 27 && descriptor.commit_id == 1 &&
           descriptor.can_id == 0x12345u && descriptor.fresh(28, 1));
    assert(!descriptor_store.copy(actual.source, RmiGetType::STEP, descriptor));
    assert(descriptor_store.status(actual.source, RmiGetType::RANGE, 27, 0) == RawStateStatus::PRESENT);
    assert(descriptor_store.status(actual.source, RmiGetType::RANGE, 28, 0) == RawStateStatus::STALE);
    uint32_t descriptor_age = 0;
    assert(descriptor_store.get_age_ms(actual.source, RmiGetType::RANGE, 40, descriptor_age) && descriptor_age == 13);
    // Descriptor commit never touches the separate ACTUAL store or identity.
    assert(store.copy(actual.source, sample) && sample.commit_id == actual_before_descriptor.commit_id &&
           sample.value.raw == actual_before_descriptor.value.raw);
    assert(numeric_store.copy(numeric.source, sample) && sample.commit_id == 1);

    // Descriptor configure rejection cases and accepted reconfigure high-water.
    ReadSelection descriptor_range = descriptor_selection;
    ReadSelection descriptor_step = descriptor_selection;
    descriptor_step.read_part = RmiGetType::STEP;
    DescriptorStore<2, 4> two_partitions;
    ReadSelection two_parts[2] = {descriptor_range, descriptor_step};
    assert(two_partitions.configure(two_parts, 2));
    assert(two_partitions.commit({actual.source, RmiGetType::RANGE}, range_reply, 31, origin).stored());
    const uint8_t step_bytes[] = {2, 0};
    RmiGetReply step_reply;
    step_reply.read_part = 0x40;
    step_reply.has_step = true;
    step_reply.step = value_of(Representation::UINT16, {2, false}, step_bytes, 2);
    auto wrong_step_presence = step_reply;
    wrong_step_presence.has_range = true;
    assert(two_partitions.commit({actual.source, RmiGetType::STEP}, wrong_step_presence, 32, origin).status ==
           RawStateCommit::INVALID_VALUE);
    const auto step_commit = two_partitions.commit({actual.source, RmiGetType::STEP}, step_reply, 32, origin);
    assert(step_commit.stored() && step_commit.commit_id == 2);
    assert(two_partitions.copy(actual.source, RmiGetType::STEP, descriptor));
    assert(descriptor.read_part == RmiGetType::STEP && descriptor.has_step &&
           !descriptor.has_actual && !descriptor.has_range && descriptor.step.raw == 2 &&
           descriptor.length == 2 && descriptor.encoded[0] == 2 && descriptor.encoded[1] == 0 &&
           descriptor.commit_id == 2);
    assert(two_partitions.configure(two_parts, 2));
    assert(!two_partitions.copy(actual.source, RmiGetType::RANGE, descriptor));
    assert(!two_partitions.copy(actual.source, RmiGetType::STEP, descriptor));
    const auto after_descriptor_reconfigure =
        two_partitions.commit({actual.source, RmiGetType::RANGE}, range_reply, 33, origin);
    assert(after_descriptor_reconfigure.stored() && after_descriptor_reconfigure.commit_id == 3);
    auto combined_selection = descriptor_selection;
    combined_selection.read_part = static_cast<RmiGetType>(uint8_t(RmiGetType::RANGE) | uint8_t(RmiGetType::STEP));
    DescriptorStore<1, 4> combined_store;
    assert(!combined_store.configure(&combined_selection, 1));
    auto exposed_descriptor = descriptor_selection;
    exposed_descriptor.expose = true;
    DescriptorStore<1, 4> exposed_store;
    assert(!exposed_store.configure(&exposed_descriptor, 1));
    auto text_descriptor = descriptor_selection;
    text_descriptor.representation = Representation::TEXT;
    text_descriptor.text_capacity = 4;
    DescriptorStore<1, 4> text_descriptor_store;
    assert(!text_descriptor_store.configure(&text_descriptor, 1));
    auto wide_descriptor = descriptor_selection;
    wide_descriptor.representation = Representation::UINT32;
    DescriptorStore<1, 4> narrow_descriptor_store;
    assert(!narrow_descriptor_store.configure(&wide_descriptor, 1));

    // All-or-none cached multi-member group commit over the one shared store:
    // success commits every member with distinct ids in binding order; any
    // rejection discards the staged copy so last-good/absent state, metadata
    // and the identity high-water are unchanged and no partial id is consumed.
    ReadSelection group_a{{1, 28, 1, 3}, Representation::UINT16, 0, true, true};
    ReadSelection group_b{{1, 28, 1, 4}, Representation::UINT16, 0, true, false};
    ReadSelection group_selections[2] = {group_a, group_b};
    const ReadSource group_sources[2] = {group_a.source, group_b.source};
    uint8_t group_a_bytes[] = {0x0a, 0x00};
    uint8_t group_b_bytes[] = {0x0b, 0x00};
    const RepresentationValue group_a_value = value_of(Representation::UINT16, {10, false}, group_a_bytes, 2);
    const RepresentationValue group_b_value = value_of(Representation::UINT16, {11, false}, group_b_bytes, 2);
    const RepresentationValue group_values[2] = {group_a_value, group_b_value};
    ReportedStore<2, 2> group_store;
    assert(group_store.configure(group_selections, 2));
    uint64_t group_ids[2] = {77, 88};
    const auto group_commit = group_store.commit_group(group_sources, group_values, 2, 40, origin, group_ids);
    assert(group_commit.stored() && group_commit.commit_id == group_ids[0] && group_ids[0] == 1 && group_ids[1] == 2);
    ReportedSample<2> group_a_sample;
    ReportedSample<2> group_b_sample;
    assert(group_store.copy(group_sources[0], group_a_sample) && group_a_sample.value.raw == 10 &&
           group_a_sample.commit_id == 1 && group_a_sample.received_ms == 40 &&
           group_a_sample.can_id == origin.can_id && group_a_sample.extended == origin.extended);
    assert(group_store.copy(group_sources[1], group_b_sample) && group_b_sample.value.raw == 11 &&
           group_b_sample.commit_id == 2 && group_b_sample.received_ms == 40);
    uint8_t group_refresh_bytes[] = {12, 0};
    const auto group_refresh = group_store.commit(
        group_sources[0], value_of(Representation::UINT16, {12, false}, group_refresh_bytes, 2), 41, origin);
    assert(group_refresh.stored() && group_refresh.commit_id == 3);
    assert(group_store.copy(group_sources[0], group_a_sample) && group_a_sample.value.raw == 12 &&
           group_a_sample.commit_id == 3);
    assert(group_store.copy(group_sources[1], group_b_sample) && group_b_sample.value.raw == 11 &&
           group_b_sample.commit_id == 2);

    // Reverse binding order keeps per-member identity assignment in binding order.
    ReportedStore<2, 2> reverse_group_store;
    assert(reverse_group_store.configure(group_selections, 2));
    const ReadSource reverse_sources[2] = {group_b.source, group_a.source};
    const RepresentationValue reverse_values[2] = {group_b_value, group_a_value};
    uint64_t reverse_ids[2] = {77, 88};
    const auto reverse_group =
        reverse_group_store.commit_group(reverse_sources, reverse_values, 2, 42, origin, reverse_ids);
    assert(reverse_group.stored() && reverse_ids[0] == 1 && reverse_ids[1] == 2);
    assert(reverse_group_store.copy(group_b.source, group_b_sample) && group_b_sample.value.raw == 11 &&
           group_b_sample.commit_id == 1);
    assert(reverse_group_store.copy(group_a.source, group_a_sample) && group_a_sample.value.raw == 10 &&
           group_a_sample.commit_id == 2);

    // Rejection (later member width-rejected after a valid trial first member)
    // leaves absent/last-good state, metadata and high-water exactly unchanged.
    ReportedStore<2, 2> reject_group_store;
    assert(reject_group_store.configure(group_selections, 2));
    uint8_t prior_bytes[] = {1, 0};
    const auto prior_commit = reject_group_store.commit(
        group_sources[0], value_of(Representation::UINT16, {1, false}, prior_bytes, 2), 50, origin);
    assert(prior_commit.stored() && prior_commit.commit_id == 1);
    ReportedSample<2> prior_snapshot;
    assert(reject_group_store.copy(group_sources[0], prior_snapshot) && prior_snapshot.value.raw == 1 &&
           prior_snapshot.commit_id == 1 && prior_snapshot.received_ms == 50);
    uint8_t new_a_bytes[] = {2, 0};
    uint8_t short_b_bytes[] = {9};
    const RepresentationValue rejected_values[2] = {
        value_of(Representation::UINT16, {2, false}, new_a_bytes, 2),
        value_of(Representation::UINT16, {9, false}, short_b_bytes, 1),
    };
    uint64_t rejected_ids[2] = {77, 88};
    const RawStateOrigin rejected_origin{0x999u, true, true};
    const auto rejected_group =
        reject_group_store.commit_group(group_sources, rejected_values, 2, 60, rejected_origin, rejected_ids);
    assert(rejected_group.status == RawStateCommit::WIDTH_MISMATCH && rejected_group.commit_id == 0);
    assert(rejected_ids[0] == 77 && rejected_ids[1] == 88);
    assert(reject_group_store.copy(group_sources[0], group_a_sample) && group_a_sample.value.raw == 1 &&
           group_a_sample.commit_id == 1 && group_a_sample.received_ms == 50 &&
           group_a_sample.can_id == origin.can_id && group_a_sample.extended == origin.extended &&
           group_a_sample.remote_transmission_request == origin.remote_transmission_request);
    assert(!reject_group_store.copy(group_sources[1], group_b_sample));
    const auto after_rejected_group = reject_group_store.commit(group_sources[1], group_b_value, 61, origin);
    assert(after_rejected_group.stored() && after_rejected_group.commit_id == 2);

    // Initial absence remains absent after a rejected group; the rejected trial
    // consumed no identity from the live store.
    ReportedStore<2, 2> absent_group_store;
    assert(absent_group_store.configure(group_selections, 2));
    uint64_t absent_ids[2] = {77, 88};
    const auto absent_group =
        absent_group_store.commit_group(group_sources, rejected_values, 2, 62, origin, absent_ids);
    assert(absent_group.status == RawStateCommit::WIDTH_MISMATCH && absent_ids[0] == 77 && absent_ids[1] == 88);
    assert(!absent_group_store.copy(group_sources[0], group_a_sample));
    assert(!absent_group_store.copy(group_sources[1], group_b_sample));
    const auto first_after_absent_reject = absent_group_store.commit(group_sources[0], group_a_value, 63, origin);
    assert(first_after_absent_reject.stored() && first_after_absent_reject.commit_id == 1);

    // One-member group/single commit path and API boundary validation.
    ReportedStore<2, 2> single_group_store;
    assert(single_group_store.configure(group_selections, 2));
    uint64_t single_ids[1] = {77};
    const auto single_group =
        single_group_store.commit_group(group_sources, group_values, 1, 64, origin, single_ids);
    assert(single_group.stored() && single_group.commit_id == single_ids[0] && single_ids[0] == 1);
    uint64_t bad_ids[2] = {77, 88};
    const ReadSource duplicate_sources[2] = {group_a.source, group_a.source};
    assert(single_group_store.commit_group(duplicate_sources, group_values, 2, 65, origin, bad_ids).status ==
           RawStateCommit::INVALID_INPUT);
    assert(single_group_store.commit_group(group_sources, group_values, 0, 65, origin, bad_ids).status ==
           RawStateCommit::INVALID_INPUT);
    assert(single_group_store.commit_group(nullptr, group_values, 2, 65, origin, bad_ids).status ==
           RawStateCommit::INVALID_INPUT);
    assert(single_group_store.commit_group(group_sources, group_values, 2, 65, origin, nullptr).status ==
           RawStateCommit::INVALID_INPUT);
    assert(bad_ids[0] == 77 && bad_ids[1] == 88);
    assert(single_group_store.copy(group_sources[0], group_a_sample) && group_a_sample.value.raw == 10 &&
           group_a_sample.commit_id == 1);

    // Shared core identity exhaustion contract carried with P5: the P5 stores use
    // the shared allocator and map its terminal result truthfully.
    uint64_t last = UINT64_MAX - 1;
    uint64_t next = 123;
    assert(advance_commit_identity(last, next) && next == UINT64_MAX && last == UINT64_MAX);
    assert(!advance_commit_identity(last, next) && next == UINT64_MAX && last == UINT64_MAX);
    assert(store_commit_is_exhausted(RawStateCommit::IDENTITY_EXHAUSTED));
    assert(!store_commit_is_exhausted(RawStateCommit::STORED));

    // Selected admission: only the individually established parts. The wire type
    // byte remains OR-able for formability and valid multi-field reply knowledge,
    // but a combined RANGE+STEP request has no selected-operation contract.
    assert(read_part_supported(RmiGetType::ACTUAL));
    assert(read_part_supported(RmiGetType::RANGE));
    assert(read_part_supported(RmiGetType::STEP));
    const auto combined_part =
        static_cast<RmiGetType>(uint8_t(RmiGetType::RANGE) | uint8_t(RmiGetType::STEP));
    assert(!read_part_supported(combined_part));
    assert(rmi_get_type_valid(uint8_t(combined_part)));

    static_assert(read_timeout_supported(1000));
    static_assert(!read_timeout_supported(0) && !read_timeout_supported(999) && !read_timeout_supported(1001));
    RmiEngine<0, 0, 0> timing_default;
    RmiEngine<0, 0, 0> timing_unsupported(42, 2000);
    ReadSequences<0> retention;
    assert(timing_default.timing_valid() && timing_default.timeout_ms() == retention.retention_ms());
    assert(!timing_unsupported.timing_valid());
    std::puts("PASS: shared-store adoption, structured typed retention/copy/format/descriptor identity, selected-part admission and timeout configuration only");
}
