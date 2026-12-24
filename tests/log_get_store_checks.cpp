#include "components/zehnder_comfoair_read/reported_store.h"
#include <cassert>
#include <cstdio>
using namespace zehnder_comfoair_q;
int main() {
    auto selection = ReadSelection::for_property({1,0x29,1,1}, Representation::UINT8, 0, true, false,
        RmiGetType::ACTUAL, ReadObligation::SERVER_LOOKUP_REQUIRED);
    assert(read_obligation_valid(selection));
    ReadGroup group{1,0,1,false};
    assert(read_group_valid(&selection,1,group));
    group.multi_get = true;
    assert(!read_group_valid(&selection,1,group));
    selection.obligation = ReadObligation::NONE;
    assert(!read_obligation_valid(selection));
    selection.obligation = ReadObligation::SERVER_LOOKUP_REQUIRED;
    selection.target.property.part = RmiGetType::RANGE;
    assert(!read_obligation_valid(selection));
    selection.target.property.part = RmiGetType::STEP;
    assert(!read_obligation_valid(selection));
    selection.target.property.part = RmiGetType::ACTUAL;
    selection.property_options.representation = Representation::BOOL;
    assert(!read_obligation_valid(selection));
    selection.property_options.representation = Representation::UINT8;
    selection.target.property.source.unit = 29;
    assert(!read_obligation_valid(selection));
    selection.target.property.source.unit = 0x29;
    selection.target.property.source.property = 2;
    assert(!read_obligation_valid(selection));
    auto bitmap = ReadSelection::for_error_bitmap(1,true,false);
    assert(read_obligation_valid(bitmap));
    bitmap.obligation = ReadObligation::SERVER_LOOKUP_REQUIRED;
    assert(!read_obligation_valid(bitmap));
    std::puts("PASS: pure typed LOG obligation boundaries; no engine/request context");
}
