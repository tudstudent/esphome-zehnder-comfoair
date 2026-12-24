#pragma once
#include "esphome/components/zehnder_comfoair_command/command_select.h"
#include "esphome/components/test_canbus/test_canbus.h"
#include <fstream>
#include <iterator>
namespace t_test {
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
struct Event { std::vector<uint8_t> bytes; uint32_t time=0; };
inline std::vector<Event> events;
inline std::size_t processed=0;
inline std::vector<uint8_t> assembled;
inline uint32_t first_ms=0;
inline bool good=true;
inline ProgramSnapshot result;
inline bool result_seen=false;
inline unsigned result_count=0;
inline uint32_t begun=0;
inline bool second=false,stopped=false;
inline unsigned saved_step=0;
inline void pump(esphome::test_canbus::TestCanbus &bus) {
    while (processed<bus.sent.size()) {
        const auto i=processed++; const auto frame=bus.sent[i];
        const bool multi=(frame.can_id&(1u<<14))!=0;
        if (!multi || (frame.data[0]&0x7f)==0) { assembled.clear();first_ms=bus.sent_ms[i];good=true; }
        good=good && bus.sent_ok[i];
        const auto begin=multi?1u:0u;
        assembled.insert(assembled.end(),frame.data+begin,frame.data+frame.can_data_length_code);
        if (multi && !(frame.data[0]&0x80)) continue;
        if (!good) continue;
        events.push_back({assembled,first_ms});
        bus.receive_frame(make_rmi_response_expectation(frame.can_id),{});
    }
}
inline std::vector<uint8_t> enable(uint8_t sub,uint8_t index,uint8_t value,uint32_t duration=1) {
    return {132,21,sub,index,0,0,0,0,uint8_t(duration),uint8_t(duration>>8),uint8_t(duration>>16),uint8_t(duration>>24),value};
}
inline std::vector<uint8_t> disable(uint8_t sub,uint8_t index) { return {133,21,sub,index}; }
inline void finish(bool condition,const char *label) {
    check(condition,label);std::exit(esphome::test_canbus::failures?1:0);
}
inline std::string preferences() {
    const std::string path=std::string(std::getenv("ESPHOME_PREFDIR"))+"/t-full-normal.prefs";
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
}
}
