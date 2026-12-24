// Structured values only: no protocol request, frame, feed, replay or sequence exercise.
#include "components/zehnder_comfoair_read/reported_store.h"
#include "components/zehnder_comfoair_rmi/rmi_engine.h"
#include <cassert>
#include <cstdio>

using namespace zehnder_comfoair_q;
int main() {
    RepresentationValue decoded;
    decoded.representation = Representation::UINT16;
    decoded.numeric = {42, false};
    decoded.encoded_length = 2;
    const auto retained = retain_read_value(decoded, 0);
    ReadSelection actual = ReadSelection::for_property({1, 28, 1, 3}, Representation::UINT16, 0, true, true, RmiGetType::ACTUAL);
    ReportedStore<1, 2> store;
    assert(store.configure(&actual, 1));
    ReportedSample<2> sample;
    assert(!store.copy(actual.target.property.source, sample));
    uint8_t bytes[] = {42, 0};
    assert(store.commit(actual.target.property.source, retained, bytes, 2, 17, 0, 1));
    bytes[0] = 0;
    assert(store.copy(actual.target.property.source, sample));
    assert(sample.value.raw == 42 && !sample.value.is_signed && sample.encoded[0] == 42);
    assert(sample.representation == Representation::UINT16 && sample.received_ms == 17 && sample.commit_id == 1);
    float formatted = 0;
    assert(reported_numeric(sample, formatted) && formatted == 42);
    auto wrong_type = retained;
    wrong_type.representation = Representation::UINT8;
    assert(!store.commit(actual.target.property.source, wrong_type, bytes, 1, 18, 0, 2));
    assert(store.copy(actual.target.property.source, sample) && sample.commit_id == 1 && sample.value.raw == 42);

    ReadSelection text = ReadSelection::for_property({1, 26, 1, 4}, Representation::TEXT, 4, true, false, RmiGetType::ACTUAL);
    ReportedStore<1, 4> text_store;
    assert(text_store.configure(&text, 1));
    const uint8_t text_bytes[] = {'a', 'b', 'c', 0};
    const ValidatedReadValue text_value{Representation::TEXT, {}, 2, 4, 3};
    assert(text_store.commit(text.target.property.source, text_value, text_bytes, 4, 19, 0, 3));
    ReportedSample<4> text_sample;
    assert(text_store.copy(text.target.property.source, text_sample) && text_sample.text_length == 3 && text_sample.encoded[2] == 'c');
    assert(!reported_numeric(text_sample, formatted));
    const uint8_t bounded_text_copy[] = {0, 0, 'a', 'b', 'c', 0};
    const auto copied = copy_read_value(text_value, bounded_text_copy);
    assert(copied.text_length == 3 && copied.text[2] == 'c' && copied.text[3] == 0);

    auto descriptor_selection = actual;
    descriptor_selection.target.property.part = RmiGetType::RANGE;
    descriptor_selection.expose = false;
    DescriptorStore<1, 8> descriptor_store;
    assert(descriptor_store.configure(&descriptor_selection, 1));
    const ValidatedReadValue descriptor_values[] = {
        {Representation::UINT16, {99, false}, 0, 2, 0},
        {Representation::UINT16, {0, false}, 2, 2, 0},
        {Representation::UINT16, {100, false}, 4, 2, 0},
        {Representation::UINT16, {1, false}, 6, 2, 0},
    };
    const uint8_t descriptor_bytes[] = {99, 0, 0, 0, 100, 0, 1, 0};
    assert(descriptor_store.commit(actual.target.property.source, RmiGetType::RANGE, descriptor_values, 4,
                                   descriptor_bytes, 8, 20, 0, 4));
    DescriptorSample<8> descriptor;
    assert(descriptor_store.copy(actual.target.property.source, RmiGetType::RANGE, descriptor));
    assert(descriptor.read_part == RmiGetType::RANGE && descriptor.actual.raw == 99 && descriptor.minimum.raw == 0 &&
           descriptor.maximum.raw == 100 && descriptor.step.raw == 1 && descriptor.encoded[4] == 100);
    assert(!descriptor_store.copy(actual.target.property.source, RmiGetType::STEP, descriptor));
    assert(store.copy(actual.target.property.source, sample) && sample.value.raw == 42 && sample.commit_id == 1);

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
    auto combined_selection = descriptor_selection;
    combined_selection.target.property.part = combined_part;
    DescriptorStore<1, 8> combined_store;
    assert(!combined_store.configure(&combined_selection, 1));
    auto step_selection = descriptor_selection;
    step_selection.target.property.part = RmiGetType::STEP;
    DescriptorStore<1, 8> step_store;
    assert(step_store.configure(&step_selection, 1));

    static_assert(read_timeout_supported(1000));
    static_assert(!read_timeout_supported(0) && !read_timeout_supported(999) && !read_timeout_supported(1001));
    RmiEngine<0, 0, 0> timing_default;
    RmiEngine<0, 0, 0> timing_unsupported(42, 2000);
    ReadSequences<0> retention;
    assert(timing_default.timing_valid() && timing_default.timeout_ms() == retention.retention_ms());
    assert(!timing_unsupported.timing_valid());
    std::puts("PASS: structured typed retention/copy/format/descriptor identity, selected-part admission and timeout configuration only");
}
