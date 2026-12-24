#include "components/zehnder_comfoair_read/reported_version.h"
#include <cassert>
#include <string>
#include <cstdio>

int main() {
    using namespace zehnder_comfoair_q;
    const ReadSource expected{1,1,1,6};
    ReportedSample<4> sample;
    std::array<char,9> output{};
    assert(!format_reported_version(sample,expected,1,output));
    sample.source=expected; sample.present=true; sample.representation=Representation::VERSION;
    sample.length=4; sample.commit_id=7; sample.received_ms=123;
    struct Pattern { uint32_t value; const char *text; };
    for (const auto &pattern : {Pattern{0,"00000000"}, Pattern{0xa5,"000000A5"}, Pattern{0x102,"00000102"},
        Pattern{0x01000001,"01000001"}, Pattern{0x89abcdef,"89ABCDEF"}, Pattern{0xffffffff,"FFFFFFFF"}, Pattern{0x1234abcd,"1234ABCD"}}) {
        sample.value={pattern.value,false};
        for(unsigned i=0;i<4;++i) sample.encoded[i]=uint8_t(pattern.value>>(8*i));
        assert(format_reported_version(sample,expected,7,output));
        assert(std::string(output.data())==pattern.text && output[8]==0);
        assert(sample.commit_id==7 && sample.received_ms==123 && sample.value.raw==pattern.value);
    }
    assert(!format_reported_version(sample,expected,0,output));
    assert(!format_reported_version(sample,expected,6,output));
    assert(!format_reported_version(sample,{1,2,1,5},7,output));
    sample.present=false; assert(!format_reported_version(sample,expected,7,output)); sample.present=true;
    sample.representation=Representation::UINT32;assert(!format_reported_version(sample,expected,7,output));
    sample.representation=Representation::TIME;assert(!format_reported_version(sample,expected,7,output));
    sample.representation=Representation::VERSION;sample.length=2;assert(!format_reported_version(sample,expected,7,output));sample.length=4;
    sample.value.is_signed=true;assert(!format_reported_version(sample,expected,7,output));sample.value.is_signed=false;
    sample.value.raw=uint64_t(UINT32_MAX)+1;assert(!format_reported_version(sample,expected,7,output));
    std::puts("PASS: exact uppercase eight-digit decoded VERSION, leading zeros/above-float/max, source/type/commit/absence guards; no frames or second decode");
}
