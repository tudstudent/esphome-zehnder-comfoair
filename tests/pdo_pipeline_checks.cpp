#include "pdo_pipeline.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <new>
using namespace zehnder_comfoair_q;
static unsigned allocations = 0;
void *operator new(std::size_t n) { ++allocations; if (void *p=std::malloc(n)) return p; throw std::bad_alloc(); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
static PdoSelection selected(uint16_t id, Representation type, bool cache=true, bool expose=true,
                             ReceiveScope scope=ReceiveScope::WILDCARD_NODE, uint8_t node=0) {
    return {{id, type, uint8_t(representation_width(type)), true, false}, scope, node, cache, expose};
}
static RawStateOrigin origin(uint16_t id, uint8_t group=1, uint8_t node=1) {
    return {make_pdo_can_id(id, group, node), true, false};
}
static PdoSelection bool_selected(uint16_t id) {
    return {{id, Representation::BOOL, 1, true, false}, ReceiveScope::WILDCARD_NODE, 0, true, true};
}
static bool same_sample(const PdoStateSample &left, const PdoStateSample &right) {
    if (left.identity.endpoint != right.identity.endpoint ||
        left.identity.any_node != right.identity.any_node ||
        left.identity.node != right.identity.node ||
        left.identity.group != right.identity.group ||
        left.representation != right.representation || left.value.raw != right.value.raw ||
        left.value.is_signed != right.value.is_signed ||
        left.encoded_length != right.encoded_length ||
        left.received_ms != right.received_ms || left.commit_id != right.commit_id ||
        left.origin.can_id != right.origin.can_id ||
        left.origin.extended != right.origin.extended ||
        left.origin.remote_transmission_request != right.origin.remote_transmission_request)
        return false;
    for (size_t i = 0; i < left.encoded_length; ++i)
        if (left.encoded[i] != right.encoded[i])
            return false;
    return true;
}
struct PdoReceiveRowCase { uint16_t endpoint; Representation type; uint8_t width; };
// All 150 declared receive rows from pdo_definitions.json. Group admission is
// independent of the declared endpoint/type/width contract.
static const PdoReceiveRowCase kPdoReceiveRows[] = {
    {16, Representation::UINT8, 1},
    {17, Representation::BOOL, 1},
    {18, Representation::UINT8, 1},
    {33, Representation::UINT8, 1},
    {34, Representation::UINT8, 1},
    {35, Representation::UINT8, 1},
    {36, Representation::UINT8, 1},
    {37, Representation::UINT8, 1},
    {38, Representation::UINT8, 1},
    {39, Representation::UINT8, 1},
    {40, Representation::UINT8, 1},
    {41, Representation::UINT8, 1},
    {42, Representation::UINT8, 1},
    {49, Representation::UINT8, 1},
    {50, Representation::UINT8, 1},
    {51, Representation::UINT8, 1},
    {52, Representation::UINT8, 1},
    {53, Representation::UINT8, 1},
    {54, Representation::UINT8, 1},
    {55, Representation::UINT8, 1},
    {56, Representation::UINT8, 1},
    {57, Representation::UINT8, 1},
    {58, Representation::UINT8, 1},
    {65, Representation::UINT8, 1},
    {66, Representation::UINT8, 1},
    {67, Representation::UINT8, 1},
    {68, Representation::UINT8, 1},
    {69, Representation::UINT8, 1},
    {70, Representation::UINT8, 1},
    {71, Representation::UINT8, 1},
    {72, Representation::UINT8, 1},
    {73, Representation::UINT8, 1},
    {74, Representation::UINT8, 1},
    {81, Representation::UINT32, 4},
    {82, Representation::UINT32, 4},
    {83, Representation::UINT32, 4},
    {84, Representation::UINT32, 4},
    {85, Representation::UINT32, 4},
    {86, Representation::UINT32, 4},
    {87, Representation::UINT32, 4},
    {88, Representation::UINT32, 4},
    {89, Representation::UINT32, 4},
    {90, Representation::UINT32, 4},
    {96, Representation::BOOL, 1},
    {97, Representation::UINT16, 2},
    {98, Representation::UINT16, 2},
    {115, Representation::BOOL, 1},
    {116, Representation::BOOL, 1},
    {117, Representation::UINT8, 1},
    {118, Representation::UINT8, 1},
    {119, Representation::UINT16, 2},
    {120, Representation::UINT16, 2},
    {121, Representation::UINT16, 2},
    {122, Representation::UINT16, 2},
    {128, Representation::UINT16, 2},
    {129, Representation::UINT16, 2},
    {130, Representation::UINT16, 2},
    {144, Representation::UINT16, 2},
    {145, Representation::UINT16, 2},
    {146, Representation::UINT16, 2},
    {176, Representation::UINT8, 1},
    {192, Representation::UINT16, 2},
    {208, Representation::UINT8, 1},
    {209, Representation::INT16, 2},
    {210, Representation::BOOL, 1},
    {211, Representation::BOOL, 1},
    {212, Representation::INT16, 2},
    {213, Representation::UINT16, 2},
    {214, Representation::UINT16, 2},
    {215, Representation::UINT16, 2},
    {216, Representation::UINT16, 2},
    {217, Representation::UINT16, 2},
    {218, Representation::UINT16, 2},
    {219, Representation::UINT16, 2},
    {220, Representation::INT16, 2},
    {221, Representation::INT16, 2},
    {222, Representation::BOOL, 1},
    {224, Representation::UINT8, 1},
    {225, Representation::UINT8, 1},
    {226, Representation::UINT16, 2},
    {227, Representation::UINT8, 1},
    {228, Representation::UINT8, 1},
    {229, Representation::BOOL, 1},
    {230, Representation::UINT64, 8},
    {256, Representation::UINT8, 1},
    {257, Representation::UINT8, 1},
    {273, Representation::INT16, 2},
    {274, Representation::INT16, 2},
    {275, Representation::INT16, 2},
    {276, Representation::INT16, 2},
    {277, Representation::INT16, 2},
    {278, Representation::INT16, 2},
    {289, Representation::UINT8, 1},
    {290, Representation::UINT8, 1},
    {291, Representation::UINT8, 1},
    {292, Representation::UINT8, 1},
    {293, Representation::UINT8, 1},
    {294, Representation::UINT8, 1},
    {305, Representation::UINT16, 2},
    {306, Representation::UINT16, 2},
    {321, Representation::UINT16, 2},
    {322, Representation::UINT16, 2},
    {323, Representation::UINT16, 2},
    {324, Representation::UINT16, 2},
    {325, Representation::UINT16, 2},
    {326, Representation::UINT16, 2},
    {327, Representation::UINT16, 2},
    {328, Representation::UINT16, 2},
    {329, Representation::UINT16, 2},
    {330, Representation::UINT16, 2},
    {337, Representation::UINT32, 4},
    {338, Representation::UINT32, 4},
    {339, Representation::UINT32, 4},
    {340, Representation::UINT32, 4},
    {341, Representation::UINT32, 4},
    {342, Representation::UINT32, 4},
    {343, Representation::UINT32, 4},
    {344, Representation::UINT32, 4},
    {345, Representation::UINT32, 4},
    {346, Representation::UINT32, 4},
    {369, Representation::UINT8, 1},
    {370, Representation::UINT8, 1},
    {371, Representation::UINT8, 1},
    {372, Representation::UINT8, 1},
    {384, Representation::INT16, 2},
    {385, Representation::UINT16, 2},
    {386, Representation::BOOL, 1},
    {400, Representation::INT16, 2},
    {401, Representation::UINT8, 1},
    {402, Representation::BOOL, 1},
    {416, Representation::INT16, 2},
    {417, Representation::INT16, 2},
    {418, Representation::UINT8, 1},
    {419, Representation::BOOL, 1},
    {1281, Representation::UINT16, 2},
    {1282, Representation::UINT16, 2},
    {1283, Representation::UINT16, 2},
    {1284, Representation::UINT16, 2},
    {1285, Representation::UINT16, 2},
    {1286, Representation::UINT16, 2},
    {1287, Representation::UINT16, 2},
    {1288, Representation::UINT16, 2},
    {1297, Representation::BOOL, 1},
    {1298, Representation::BOOL, 1},
    {1299, Representation::BOOL, 1},
    {1300, Representation::BOOL, 1},
    {1301, Representation::BOOL, 1},
    {1302, Representation::BOOL, 1},
    {1303, Representation::BOOL, 1},
    {1304, Representation::BOOL, 1},
};
static constexpr std::size_t kPdoReceiveRowCount = sizeof(kPdoReceiveRows) / sizeof(kPdoReceiveRows[0]);

int main() {
    PdoPipeline<0,0> empty;
    assert(empty.configure(nullptr, 0));
    const std::vector<uint8_t> one{1};
    assert(empty.receive(1, one, 0, origin(1)) == PdoReceiveResult::IGNORED_UNSELECTED);
    PdoPipeline<5,4> pipeline;
    PdoSelection entries[] = {selected(230, Representation::UINT64), selected(210, Representation::BOOL),
        selected(81, Representation::UINT32, true, false, ReceiveScope::EXACT_NODE, 1),
        selected(81, Representation::UINT32, true, true, ReceiveScope::EXACT_NODE, 2),
        selected(16, Representation::UINT8, false, false)};
    assert(pipeline.configure(entries, 5));
    const StateIdentity wildcard{230,true,0,0};
    assert(!pipeline.get_raw_state(wildcard));
    assert(pipeline.receive(16, one, 1, origin(16)) == PdoReceiveResult::ADMITTED_NOT_CACHED);
    assert(!pipeline.get_raw_state({16,true,0,0}));
    assert(pipeline.receive(17, one, 1, origin(17)) == PdoReceiveResult::IGNORED_UNSELECTED);
    const std::vector<uint8_t> wide{1,0,0,0,0,0,0,128};
    const auto before_alloc = allocations;
    assert(pipeline.receive(230, wide, 0xfffffff0u, origin(230)) == PdoReceiveResult::STORED);
    assert(allocations == before_alloc);
    const auto sample = *pipeline.get_raw_state(wildcard);
    assert(sample.representation == Representation::UINT64 && sample.value.raw == 0x8000000000000001ULL && !sample.value.is_signed);
    assert(sample.identity.node == 1 && sample.identity.group == 1 && !sample.identity.any_node);
    assert(sample.origin.can_id == make_pdo_can_id(230,1,1) && sample.origin.extended && !sample.origin.remote_transmission_request);
    assert(sample.encoded_length == 8 && sample.encoded[0] == 1 && sample.encoded[7] == 128);
    assert(!pipeline.get_raw_state({230,false,1,0})); // actual source is not selector identity
    uint32_t age=0;
    assert(pipeline.get_age_ms(wildcard, 0x10, age) && age == 32);
    assert(pipeline.status(wildcard, 0x10, 31) == RawStateStatus::STALE);
    for (unsigned n=0; n<=9; ++n) {
        if (n==8) continue;
        assert(pipeline.receive(230, std::vector<uint8_t>(n), 20, origin(230)) == PdoReceiveResult::REJECTED_FRAME);
        assert(pipeline.get_raw_state(wildcard)->received_ms == sample.received_ms);
        assert(pipeline.get_raw_state(wildcard)->value.raw == sample.value.raw);
        assert(same_sample(sample, *pipeline.get_raw_state(wildcard)));
    }
    assert(pipeline.receive(230, wide, 20, origin(231)) == PdoReceiveResult::REJECTED_FRAME);
    assert(same_sample(sample, *pipeline.get_raw_state(wildcard)));
    auto bad_origin = origin(230); bad_origin.extended=false;
    assert(pipeline.receive(230, wide, 20, bad_origin) == PdoReceiveResult::REJECTED_FRAME);
    assert(same_sample(sample, *pipeline.get_raw_state(wildcard)));
    bad_origin = origin(230); bad_origin.remote_transmission_request=true;
    assert(pipeline.receive(230, wide, 20, bad_origin) == PdoReceiveResult::REJECTED_FRAME);
    assert(same_sample(sample, *pipeline.get_raw_state(wildcard)));
    bad_origin = origin(230); bad_origin.can_id |= 0x10000000u;
    assert(pipeline.receive(230, wide, 20, bad_origin) == PdoReceiveResult::REJECTED_FRAME);
    assert(same_sample(sample, *pipeline.get_raw_state(wildcard)));
    // Group is actual frame provenance, not a filter: 4, 0 and 2 with node 2 all
    // store, and each accepted commit advances by exactly one after the rejects.
    assert(pipeline.receive(230, wide, 20, origin(230,4)) == PdoReceiveResult::STORED);
    const auto *group4 = pipeline.get_raw_state(wildcard);
    assert(group4->commit_id == sample.commit_id + 1 &&
           group4->identity.group == 4 && group4->identity.node == 1 &&
           group4->origin.can_id == make_pdo_can_id(230,4,1));
    assert(pipeline.receive(230, wide, 20, origin(230,0,1)) == PdoReceiveResult::STORED);
    const auto *group0 = pipeline.get_raw_state(wildcard);
    assert(group0->commit_id == sample.commit_id + 2 &&
           group0->identity.group == 0 && group0->identity.node == 1 &&
           group0->origin.can_id == make_pdo_can_id(230,0,1));
    assert(pipeline.receive(230, wide, 20, origin(230,2,2)) == PdoReceiveResult::STORED);
    const auto *group2 = pipeline.get_raw_state(wildcard);
    assert(group2->commit_id == sample.commit_id + 3 &&
           group2->identity.group == 2 && group2->identity.node == 2 &&
           group2->origin.can_id == make_pdo_can_id(230,2,2));
    assert(pipeline.get_raw_state({230,true,0,99}) == pipeline.get_raw_state(wildcard)); // group is not key
    assert(pipeline.receive(210, {0}, 21, origin(210)) == PdoReceiveResult::STORED);
    assert(pipeline.get_raw_state({210,true,0,0})->value.raw == 0);
    // Firmware-valid non-zero BOOL wire octets normalize to canonical true, the
    // original input byte is retained, and the accepted receipt refreshes.
    assert(pipeline.receive(210, {2}, 22, origin(210)) == PdoReceiveResult::STORED);
    const auto *bool_two = pipeline.get_raw_state({210,true,0,0});
    assert(bool_two->value.raw == 1 && !bool_two->value.is_signed &&
           bool_two->encoded_length == 1 && bool_two->encoded[0] == 2 && bool_two->received_ms == 22);
    assert(pipeline.receive(210, {0xff}, 23, origin(210)) == PdoReceiveResult::STORED);
    const auto *bool_ff = pipeline.get_raw_state({210,true,0,0});
    assert(bool_ff->value.raw == 1 && bool_ff->encoded[0] == 0xff && bool_ff->received_ms == 23);
    const PdoStateSample bool_good = *bool_ff;
    assert(pipeline.receive(210, {}, 24, origin(210)) == PdoReceiveResult::REJECTED_FRAME);
    assert(pipeline.receive(210, {0,0}, 24, origin(210)) == PdoReceiveResult::REJECTED_FRAME);
    const auto *bool_retained = pipeline.get_raw_state({210,true,0,0});
    assert(bool_retained->value.raw == bool_good.value.raw &&
           bool_retained->encoded[0] == bool_good.encoded[0] &&
           bool_retained->received_ms == bool_good.received_ms &&
           bool_retained->commit_id == bool_good.commit_id);
    const std::vector<uint8_t> node1_value{0xff,0xff,0xff,0xff};
    const std::vector<uint8_t> node2_value{0xfe,0xff,0xff,0xff};
    assert(pipeline.receive(81, node1_value, 23, origin(81,2,1)) == PdoReceiveResult::STORED);
    const auto *node1_initial = pipeline.get_raw_state({81,false,1,0});
    assert(node1_initial != nullptr && node1_initial->value.raw == 0xffffffffu &&
           node1_initial->identity.group == 2 && node1_initial->identity.node == 1 &&
           node1_initial->origin.can_id == make_pdo_can_id(81,2,1));
    assert(!pipeline.get_raw_state({81,false,2,0}));
    assert(pipeline.receive(81, node2_value, 24, origin(81,0x80,2)) == PdoReceiveResult::STORED);
    const auto *node2_initial = pipeline.get_raw_state({81,false,2,0});
    assert(node2_initial != nullptr && node2_initial->value.raw == 0xfffffffeu &&
           node2_initial->identity.group == 0x80 && node2_initial->identity.node == 2 &&
           node2_initial->origin.can_id == make_pdo_can_id(81,0x80,2));
    assert(pipeline.get_raw_state({81,false,1,0})->value.raw == 0xffffffffu &&
           pipeline.get_raw_state({81,false,1,0})->received_ms == 23);
    assert(pipeline.get_raw_state({81,false,2,0})->received_ms == 24);
    assert(!pipeline.is_exposed({81,false,1,0}) && pipeline.is_exposed({81,false,2,0}));
    const PdoStateSample node1_snapshot = *pipeline.get_raw_state({81,false,1,0});
    const PdoStateSample node2_snapshot = *pipeline.get_raw_state({81,false,2,0});
    // Wrong node for an exact-node selection is unselected: both slots stay exact
    // and no commit identity is consumed.
    assert(pipeline.receive(81, node1_value, 25, origin(81,4,3)) == PdoReceiveResult::IGNORED_UNSELECTED);
    assert(same_sample(node1_snapshot, *pipeline.get_raw_state({81,false,1,0})));
    assert(same_sample(node2_snapshot, *pipeline.get_raw_state({81,false,2,0})));
    assert(pipeline.receive(81, node1_value, 26, origin(81,4,1)) == PdoReceiveResult::STORED);
    const auto *node1_updated = pipeline.get_raw_state({81,false,1,0});
    assert(node1_updated->commit_id == node2_snapshot.commit_id + 1 &&
           node1_updated->identity.group == 4 && node1_updated->identity.node == 1 &&
           node1_updated->origin.can_id == make_pdo_can_id(81,4,1));
    assert(same_sample(node2_snapshot, *pipeline.get_raw_state({81,false,2,0})));
    PdoSelection overlap[] = {selected(81,Representation::UINT32), selected(81,Representation::UINT32,true,true,ReceiveScope::EXACT_NODE,1)};
    assert(!pipeline.configure(overlap,2));
    assert(pipeline.get_raw_state({81,false,1,0})->received_ms == 26);
    overlap[1] = overlap[0]; assert(!pipeline.configure(overlap,2));
    auto invalid=selected(82,Representation::UINT32); invalid.definition.registered_length=2;
    assert(!pipeline.configure(&invalid,1));
    invalid=selected(82,Representation::UINT32); invalid.receive=static_cast<ReceiveScope>(9);
    assert(!pipeline.configure(&invalid,1));
    invalid=selected(82,Representation::UINT32,false,true); assert(!pipeline.configure(&invalid,1));
    invalid=selected(82,Representation::UINT32); invalid.definition.passive_receive_allowed=false;
    assert(!pipeline.configure(&invalid,1));
    invalid=selected(784,Representation::UINT8); invalid.definition.requires_comfocool=true;
    assert(pipeline.configure(&invalid,1));
    assert(pipeline.receive(784,one,30,origin(784)) == PdoReceiveResult::REJECTED_AVAILABILITY_UNKNOWN);
    assert(!pipeline.get_raw_state({784,true,0,0}));

    // All 19 advertised BOOL receive items, the 17 named wire cases and
    // synthetic 02/ff/00 coverage. The accepted P2 codec normalizes every
    // nonzero octet to canonical 1 and preserves the exact wire byte.
    const uint16_t bool_endpoints[] = {17,96,115,116,210,211,222,229,386,402,419,
                                       1297,1298,1299,1300,1301,1302,1303,1304};
    PdoSelection bool_entries[19];
    for (std::size_t i = 0; i < 19; ++i)
        bool_entries[i] = bool_selected(bool_endpoints[i]);
    PdoPipeline<19,19> bool_pipeline;
    assert(bool_pipeline.configure(bool_entries, 19));

    struct NamedBoolVector { uint16_t endpoint; uint8_t byte; };
    // BOOL wire cases: PDO 17, 229, 210, 211, 386, 419, 402 (two cases), 222,
    // and 1297..1304.
    const NamedBoolVector named_bool[] = {
        {17,0xff},{229,0x02},{210,0xff},{211,0xff},{386,0xff},{419,0x02},
        {402,0xff},{402,0xff},{222,0xff},{1297,0xff},{1298,0xff},{1299,0xff},
        {1300,0xff},{1301,0xff},{1302,0xff},{1303,0xff},{1304,0xff},
    };
    assert(sizeof(named_bool)/sizeof(named_bool[0]) == 17);
    uint32_t bool_now = 100;
    uint64_t bool_commit = 0;
    for (const auto &vector : named_bool) {
        const std::vector<uint8_t> payload{vector.byte};
        assert(bool_pipeline.receive(vector.endpoint, payload, bool_now++, origin(vector.endpoint)) ==
               PdoReceiveResult::STORED);
        const auto *sample = bool_pipeline.get_raw_state({vector.endpoint,true,0,0});
        assert(sample != nullptr && sample->representation == Representation::BOOL && sample->value.raw == 1 &&
               !sample->value.is_signed && sample->encoded_length == 1 &&
               sample->encoded[0] == vector.byte && sample->commit_id == ++bool_commit);
    }
    for (uint16_t endpoint : bool_endpoints) {
        for (uint8_t byte : {uint8_t(0x02), uint8_t(0xff)}) {
            const std::vector<uint8_t> payload{byte};
            assert(bool_pipeline.receive(endpoint, payload, bool_now, origin(endpoint)) ==
                   PdoReceiveResult::STORED);
            const auto *sample = bool_pipeline.get_raw_state({endpoint,true,0,0});
            assert(sample != nullptr && sample->value.raw == 1 && sample->encoded[0] == byte &&
                   sample->received_ms == bool_now && sample->commit_id == ++bool_commit);
            ++bool_now;
        }
        const std::vector<uint8_t> zero{0};
        assert(bool_pipeline.receive(endpoint, zero, bool_now++, origin(endpoint)) ==
               PdoReceiveResult::STORED);
        const auto *sample = bool_pipeline.get_raw_state({endpoint,true,0,0});
        assert(sample != nullptr && sample->value.raw == 0 && sample->encoded[0] == 0 &&
               sample->commit_id == ++bool_commit);
    }

    // Wire 0x02 is canonical true, but a caller that bypasses the decoder and
    // supplies a noncanonical RepresentationValue is still rejected by the
    // exact memory-domain store (raw_state_checks.cpp keeps the full contract).
    using DirectStore = RawStateStore<StateIdentity, 1, 8, PdoStatePolicy>;
    std::array<DirectStore::Selection, 1> direct{{
        {StateIdentity{1304, true, 0, 0}, Representation::BOOL, 0},
    }};
    DirectStore direct_store;
    assert(direct_store.configure(direct));
    const uint8_t noncanonical[1] = {2};
    RepresentationValue noncanonical_value;
    noncanonical_value.representation = Representation::BOOL;
    noncanonical_value.numeric.raw = 2;
    noncanonical_value.numeric.is_signed = false;
    noncanonical_value.encoded = noncanonical;
    noncanonical_value.encoded_length = 1;
    assert(direct_store.commit({1304,false,1,1}, noncanonical_value, 1, origin(1304)) ==
           RawStateCommit::INVALID_VALUE);
    assert(direct_store.get_raw_state({1304,true,0,0}) == nullptr);

    // Group-independent passive receive: all 256 group octets for a valid
    // selected endpoint/node/DLC are admitted with exact provenance and bytes.
    PdoSelection group_entry = selected(230, Representation::UINT64);
    PdoPipeline<1,1> group_pipeline;
    assert(group_pipeline.configure(&group_entry, 1));
    for (unsigned group = 0; group < 256; ++group) {
        const uint8_t g = uint8_t(group);
        assert(group_pipeline.receive(230, wide, 1000u + group, origin(230, g, 1)) ==
               PdoReceiveResult::STORED);
        const auto *sample = group_pipeline.get_raw_state({230,true,0,0});
        assert(sample != nullptr && sample->value.raw == 0x8000000000000001ULL &&
               sample->identity.group == g && sample->identity.node == 1 &&
               sample->origin.can_id == make_pdo_can_id(230,g,1) &&
               sample->received_ms == 1000u + group && sample->commit_id == group + 1 &&
               sample->encoded_length == 8 && sample->encoded[0] == 1 && sample->encoded[7] == 128);
    }
    // Every declared receive row admits bit0-absent runtime groups and the
    // representative zero/high-bit groups with exact endpoint/type/width/provenance.
    PdoSelection row_entries[kPdoReceiveRowCount];
    for (std::size_t i = 0; i < kPdoReceiveRowCount; ++i)
        row_entries[i] = selected(kPdoReceiveRows[i].endpoint, kPdoReceiveRows[i].type);
    PdoPipeline<150,150> row_pipeline;
    assert(row_pipeline.configure(row_entries, kPdoReceiveRowCount));
    const uint8_t row_groups[] = {0, 2, 4, 0x2a, 0x80, 0xff};
    uint32_t row_time = 2000;
    uint64_t row_commit = 0;
    for (const auto &row : kPdoReceiveRows) {
        const std::vector<uint8_t> payload(row.width, 0);
        for (uint8_t group : row_groups) {
            assert(row_pipeline.receive(row.endpoint, payload, row_time, origin(row.endpoint, group, 1)) ==
                   PdoReceiveResult::STORED);
            const auto *sample = row_pipeline.get_raw_state({row.endpoint,true,0,0});
            assert(sample != nullptr && sample->representation == row.type && sample->value.raw == 0 &&
                   sample->encoded_length == row.width &&
                   sample->identity.group == group && sample->identity.node == 1 &&
                   sample->origin.can_id == make_pdo_can_id(row.endpoint, group, 1) &&
                   sample->origin.extended && !sample->origin.remote_transmission_request &&
                   sample->received_ms == row_time && sample->commit_id == ++row_commit);
            ++row_time;
        }
    }

    assert(pipeline.configure(nullptr,0));
    assert(!pipeline.get_raw_state(wildcard));
    std::cout << "Selected numeric pipeline identity/atomicity/empty/gate/no-allocation checks PASS\n";
}
