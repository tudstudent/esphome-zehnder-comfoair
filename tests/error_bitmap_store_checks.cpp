// Pure typed ERROR-bitmap identity/shape/store boundaries. No request, frame,
// feed, replay or engine exercise.
#include "components/zehnder_comfoair_read/reported_store.h"

#include <cassert>
#include <cstdint>
#include <cstdio>

using namespace zehnder_comfoair_q;

static ValidatedReadValue word(uint64_t raw, uint16_t offset, Representation representation = Representation::UINT64) {
    return ValidatedReadValue{representation, WireValue{raw, false}, offset, 8, 0};
}

int main() {
    // Genuine tagged identity: a property can never equal a bitmap, including a
    // same-peer/unit/subunit/property0 or opcode-shaped property.
    const ReadTarget bitmap = ReadTarget::for_error_bitmap(1);
    const ReadTarget property0 = ReadTarget::for_property({1, 3, 1, 0}, RmiGetType::ACTUAL);
    const ReadTarget property80 = ReadTarget::for_property({1, 3, 1, 0x80}, RmiGetType::ACTUAL);
    assert(!(bitmap == property0) && !(bitmap == property80));
    assert(ReadTarget::for_error_bitmap(1) == ReadTarget::for_error_bitmap(1));
    assert(!(ReadTarget::for_error_bitmap(1) == ReadTarget::for_error_bitmap(2)));
    const ReadSelection bitmap_selection = ReadSelection::for_error_bitmap(1, true, false);
    const ReadSelection property_selection =
        ReadSelection::for_property({1, 28, 1, 3}, Representation::UINT16, 0, true, false,
                                    RmiGetType::ACTUAL);
    assert(bitmap_selection.target.property.source.peer == 0 &&
           bitmap_selection.target.property.part == RmiGetType::ACTUAL &&
           bitmap_selection.property_options.representation == Representation::UNKNOWN &&
           bitmap_selection.property_options.text_capacity == 0);
    assert(property_selection.target.error_bitmap.peer == 0);

    // One canonical result store with private typed partitions.
    ReportedResultStore<1, 2, 0, 0, 1, 32> store;
    const ReadSelection selections[2] = {property_selection, bitmap_selection};
    assert(store.configure(selections, 2));
    const uint8_t property_bytes[] = {42, 0};
    const ValidatedReadValue property_value{Representation::UINT16, {42, false}, 0, 2, 0};
    assert(store.commit_property({{1, 28, 1, 3}, RmiGetType::ACTUAL}, property_value, property_bytes, 2,
                                 10, 0x11, 1));

    const ValidatedReadValue bitmap_values[4] = {
        word(0x0102030405060708ULL, 0), word(0x1112131415161718ULL, 8),
        word(0x2122232425262728ULL, 16), word(0x3132333435363738ULL, 24)};
    uint8_t bitmap_bytes[32];
    for (std::size_t i = 0; i < sizeof(bitmap_bytes); ++i) bitmap_bytes[i] = uint8_t(0xA0 + i);
    assert(bitmap_values_valid(bitmap_values, 4, bitmap_bytes, 32));
    assert(store.commit_bitmap({1}, bitmap_values, 4, bitmap_bytes, 32, 20, 0x22, 2));

    BitmapSample<32> copied;
    assert(store.copy_bitmap({1}, copied));
    assert(copied.target == ErrorBitmapTarget{1});
    assert(copied.words[0].raw == 0x0102030405060708ULL && !copied.words[0].is_signed);
    assert(copied.words[3].raw == 0x3132333435363738ULL);
    assert(copied.length == 32 && copied.received_ms == 20 && copied.can_id == 0x22 &&
           copied.commit_id == 2 && copied.present);
    for (std::size_t i = 0; i < sizeof(bitmap_bytes); ++i) assert(copied.encoded[i] == bitmap_bytes[i]);
    BitmapSample<32> absent;
    assert(!store.copy_bitmap({2}, absent));

    ReportedSample<2> property_copy;
    assert(store.copy_property({{1, 28, 1, 3}, RmiGetType::ACTUAL}, property_copy) &&
           property_copy.value.raw == 42);
    assert(!store.copy_property({{1, 3, 1, 0x80}, RmiGetType::ACTUAL}, property_copy));
    assert(!store.copy_property({{1, 28, 1, 3}, RmiGetType::RANGE}, property_copy));

    // Exact 4xUINT64/32-byte shape only; malformed results never overwrite.
    ValidatedReadValue wrong_representation[4];
    for (std::size_t i = 0; i < 4; ++i) wrong_representation[i] = bitmap_values[i];
    wrong_representation[2].representation = Representation::UINT32;
    assert(!bitmap_values_valid(wrong_representation, 4, bitmap_bytes, 32));
    ValidatedReadValue wrong_offset[4];
    for (std::size_t i = 0; i < 4; ++i) wrong_offset[i] = bitmap_values[i];
    wrong_offset[1].encoded_offset = 7;
    assert(!bitmap_values_valid(wrong_offset, 4, bitmap_bytes, 32));
    ValidatedReadValue wrong_width[4];
    for (std::size_t i = 0; i < 4; ++i) wrong_width[i] = bitmap_values[i];
    wrong_width[3].encoded_length = 4;
    assert(!bitmap_values_valid(wrong_width, 4, bitmap_bytes, 32));
    ValidatedReadValue text_tagged[4];
    for (std::size_t i = 0; i < 4; ++i) text_tagged[i] = bitmap_values[i];
    text_tagged[0].text_length = 1;
    assert(!bitmap_values_valid(text_tagged, 4, bitmap_bytes, 32));
    ValidatedReadValue signed_word[4];
    for (std::size_t i = 0; i < 4; ++i) signed_word[i] = bitmap_values[i];
    signed_word[0].numeric.is_signed = true;
    assert(!bitmap_values_valid(signed_word, 4, bitmap_bytes, 32));
    assert(!bitmap_values_valid(bitmap_values, 4, bitmap_bytes, 31));
    assert(!bitmap_values_valid(bitmap_values, 4, bitmap_bytes, 33));
    assert(!bitmap_values_valid(bitmap_values, 3, bitmap_bytes, 32));
    assert(!bitmap_values_valid(bitmap_values, 4, nullptr, 32));
    assert(!bitmap_values_valid(nullptr, 4, bitmap_bytes, 32));

    assert(!store.commit_bitmap({1}, bitmap_values, 4, bitmap_bytes, 31, 30, 0x33, 3));
    assert(!store.commit_bitmap({1}, wrong_representation, 4, bitmap_bytes, 32, 30, 0x33, 3));
    assert(!store.commit_bitmap({1}, bitmap_values, 3, bitmap_bytes, 32, 30, 0x33, 3));
    assert(!store.commit_bitmap({1}, bitmap_values, 4, bitmap_bytes, 32, 30, 0x33, 0));
    assert(store.copy_bitmap({1}, copied) && copied.commit_id == 2 &&
           copied.words[0].raw == 0x0102030405060708ULL && copied.encoded[0] == 0xA0);

    // Inactive branch and cached-count ownership are enforced by the canonical store.
    ReadSelection contaminated = ReadSelection::for_error_bitmap(2, true, false);
    contaminated.property_options.representation = Representation::UINT64;
    ReportedResultStore<0, 0, 0, 0, 1, 32> bitmap_only;
    assert(!bitmap_only.configure(&contaminated, 1));
    ReadSelection cached_peer = ReadSelection::for_error_bitmap(3, true, false);
    assert(bitmap_only.configure(&cached_peer, 1));
    BitmapSample<32> unconfigured;
    assert(!bitmap_only.copy_bitmap({4}, unconfigured));
    ReadSelection uncached = ReadSelection::for_error_bitmap(5, false, false);
    ReportedResultStore<0, 0, 0, 0, 0, 0> no_bitmap_slots;
    assert(no_bitmap_slots.configure(&uncached, 1));
    BitmapSample<0> none;
    assert(!no_bitmap_slots.copy_bitmap({5}, none));
    ReadSelection cached_without_slot = ReadSelection::for_error_bitmap(6, true, false);
    ReportedResultStore<0, 0, 0, 0, 0, 0> rejected_cached;
    assert(!rejected_cached.configure(&cached_without_slot, 1));

    BitmapPartition<2, 32> duplicate_partition;
    const ErrorBitmapTarget duplicates[2] = {{1}, {1}};
    assert(!duplicate_partition.configure(duplicates, 2));
    BitmapPartition<1, 32> unconfigured_partition;
    assert(!unconfigured_partition.commit({1}, bitmap_values, 4, bitmap_bytes, 32, 1, 1, 1));

    // Canonical configuration validates every partition before publishing any of
    // them. A failed first configuration is fully unusable and a later valid
    // configuration succeeds; rejected reconfiguration preserves the prior sample.
    ReportedResultStore<1, 1, 1, 8, 0, 0> config_probe;
    ReadSelection probe_selections[2] = {
        ReadSelection::for_property({1, 1, 1, 2}, Representation::UINT8, 0, true, false,
                                    RmiGetType::ACTUAL),
        ReadSelection::for_property({1, 28, 1, 3}, Representation::TEXT, 8, true, false,
                                    RmiGetType::RANGE),
    };
    assert(!config_probe.configure(probe_selections, 2));
    const uint8_t probe_byte = 42;
    const ValidatedReadValue probe_value{Representation::UINT8, {42, false}, 0, 1, 0};
    const PropertyTarget probe_target{{1, 1, 1, 2}, RmiGetType::ACTUAL};
    ReportedSample<1> probe_sample;
    assert(!config_probe.commit_property(probe_target, probe_value, &probe_byte, 1, 1, 1, 1));
    assert(!config_probe.copy_property(probe_target, probe_sample));
    probe_selections[1] = ReadSelection::for_property({1, 28, 1, 3}, Representation::UINT16, 0,
                                                      true, false, RmiGetType::RANGE);
    assert(config_probe.configure(probe_selections, 2));
    assert(config_probe.commit_property(probe_target, probe_value, &probe_byte, 1, 2, 2, 2));
    assert(config_probe.copy_property(probe_target, probe_sample) &&
           probe_sample.value.raw == 42 && probe_sample.commit_id == 2);
    ReadSelection rejected[2] = {
        ReadSelection::for_property({1, 1, 1, 9}, Representation::UINT8, 0, true, false,
                                    RmiGetType::ACTUAL),
        ReadSelection::for_property({1, 28, 1, 3}, Representation::TEXT, 8, true, false,
                                    RmiGetType::RANGE),
    };
    assert(!config_probe.configure(rejected, 2));
    assert(config_probe.copy_property(probe_target, probe_sample) &&
           probe_sample.value.raw == 42 && probe_sample.commit_id == 2);

    // Reader group validation is a pure pre-publication rule: valid selections
    // followed by an invalid group are rejected without touching any state.
    const ReadSelection group_selections[2] = {property_selection, bitmap_selection};
    assert(!read_group_valid(group_selections, 2, ReadGroup{2, 0, 1, false}));
    assert(read_group_valid(group_selections, 2, ReadGroup{1, 0, 1, false}));
    assert(read_group_valid(group_selections, 2, ReadGroup{1, 1, 1, false}));
    assert(!read_group_valid(group_selections, 2, ReadGroup{1, 0, 2, true}));
    assert(!read_group_valid(group_selections, 2, ReadGroup{1, 1, 2, false}));
    assert(!read_group_valid(group_selections, 2, ReadGroup{1, 2, 1, false}));

    // Present high-bit/UINT64_MAX and present all-zero samples are exact and
    // distinct from absence; no zero-as-absence shortcut exists.
    uint8_t high_bytes[32] = {};
    for (std::size_t i = 24; i < 32; ++i) high_bytes[i] = 0xFF;
    const ValidatedReadValue high_values[4] = {
        word(0, 0), word(0, 8), word(0, 16), word(UINT64_MAX, 24)};
    assert(bitmap_values_valid(high_values, 4, high_bytes, 32));
    ReadSelection high_peer = ReadSelection::for_error_bitmap(7, true, false);
    ReportedResultStore<0, 0, 0, 0, 1, 32> boundary_store;
    assert(boundary_store.configure(&high_peer, 1));
    assert(boundary_store.commit_bitmap({7}, high_values, 4, high_bytes, 32, 5, 6, 7));
    BitmapSample<32> high_sample;
    assert(boundary_store.copy_bitmap({7}, high_sample) && high_sample.present &&
           high_sample.words[3].raw == UINT64_MAX && high_sample.encoded[31] == 0xFF);
    uint8_t zero_bytes[32] = {};
    const ValidatedReadValue zero_values[4] = {
        word(0, 0), word(0, 8), word(0, 16), word(0, 24)};
    assert(bitmap_values_valid(zero_values, 4, zero_bytes, 32));
    assert(boundary_store.commit_bitmap({7}, zero_values, 4, zero_bytes, 32, 6, 7, 8));
    BitmapSample<32> zero_sample;
    assert(boundary_store.copy_bitmap({7}, zero_sample) && zero_sample.present &&
           zero_sample.words[3].raw == 0 && zero_sample.encoded[0] == 0 &&
           zero_sample.commit_id == 8);
    BitmapSample<32> absent_peer;
    assert(!boundary_store.copy_bitmap({8}, absent_peer));

    // A cached slot must retain all 32 encoded bytes. Reject an undersized layout
    // during preflight, before even an otherwise valid property partition is usable.
    const ErrorBitmapTarget layout_target{9};
    BitmapPartition<1, 16> undersized_partition;
    assert(!undersized_partition.validate(&layout_target, 1));
    assert(!undersized_partition.configure(&layout_target, 1));
    assert(!undersized_partition.commit(layout_target, zero_values, 4, zero_bytes, 32, 7, 8, 9));
    BitmapSample<16> undersized_sample;
    assert(!undersized_partition.copy(layout_target, undersized_sample));
    const ReadSelection layout_selections[2] = {
        ReadSelection::for_property({1, 1, 1, 2}, Representation::UINT8, 0, true, false,
                                    RmiGetType::ACTUAL),
        ReadSelection::for_error_bitmap(9, true, false),
    };
    ReportedResultStore<1, 1, 0, 0, 1, 16> undersized_store;
    assert(!undersized_store.configure(layout_selections, 2));
    assert(!undersized_store.commit_property(probe_target, probe_value, &probe_byte, 1, 7, 8, 9));
    assert(!undersized_store.copy_property(probe_target, probe_sample));
    assert(!undersized_store.commit_bitmap(layout_target, zero_values, 4, zero_bytes, 32, 7, 8, 9));
    assert(!undersized_store.copy_bitmap(layout_target, undersized_sample));
    // A fixed undersized template cannot become valid by retrying the same layout.
    assert(!undersized_store.configure(layout_selections, 2));

    BitmapPartition<1, 32> valid_partition;
    const ErrorBitmapTarget invalid_target{0};
    assert(valid_partition.validate(&layout_target, 1));
    assert(!valid_partition.configure(&invalid_target, 1));
    assert(valid_partition.configure(&layout_target, 1));
    assert(valid_partition.commit(layout_target, zero_values, 4, zero_bytes, 32, 7, 8, 9));
    BitmapSample<32> layout_sample;
    assert(valid_partition.copy(layout_target, layout_sample) && layout_sample.present &&
           layout_sample.length == 32 && layout_sample.commit_id == 9);
    assert(!valid_partition.configure(&invalid_target, 1));
    assert(valid_partition.copy(layout_target, layout_sample) && layout_sample.commit_id == 9);
    ReportedResultStore<1, 1, 0, 0, 1, 32> valid_layout_store;
    assert(valid_layout_store.configure(layout_selections, 2));
    assert(valid_layout_store.commit_property(probe_target, probe_value, &probe_byte, 1, 7, 8, 9));
    assert(valid_layout_store.commit_bitmap(layout_target, zero_values, 4, zero_bytes, 32, 7, 8, 9));
    assert(!valid_layout_store.configure(layout_selections, 2));
    assert(valid_layout_store.copy_property(probe_target, probe_sample) && probe_sample.value.raw == 42);
    assert(valid_layout_store.copy_bitmap(layout_target, layout_sample) && layout_sample.commit_id == 9);

    BitmapPartition<0, 0> zero_partition;
    assert(zero_partition.validate(nullptr, 0));
    assert(zero_partition.configure(nullptr, 0));
    BitmapSample<0> zero_slot_sample;
    assert(!zero_partition.copy(layout_target, zero_slot_sample));
    ReportedResultStore<0, 0, 0, 0, 0, 0> zero_layout_store;
    assert(zero_layout_store.configure(nullptr, 0));
    assert(!zero_layout_store.copy_bitmap(layout_target, zero_slot_sample));
    assert(!zero_layout_store.commit_bitmap(layout_target, zero_values, 4, zero_bytes, 32, 7, 8, 9));

    std::puts("PASS: tagged bitmap identity, atomic configuration, slot layouts, exact shape/high-bit/all-zero boundaries");
    return 0;
}
