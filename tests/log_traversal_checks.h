#pragma once
#include "esphome/components/test_canbus/test_canbus.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"
namespace log_traversal_test {
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
inline constexpr LogTarget count{1,LogOperation::COUNT,0},record{1,LogOperation::RECORD,0},uncached{2,LogOperation::RECORD,0x1234},other{3,LogOperation::COUNT,0};
inline constexpr auto consent=LogTraversalIntent::ACKNOWLEDGE_POSSIBLE_MARKER_WRITE;
inline uint32_t request(ZehnderComfoAirRead &reader,esphome::test_canbus::TestCanbus &bus,LogTarget target) {
    const auto before=bus.sent.size();
    check(reader.request_log(target,consent) && bus.sent.size()==before+1,"explicit LOG traversal uses one shared request, without presence probe");
    const auto &f=bus.sent.back();
    check(f.data[0]==uint8_t(target.operation) && f.data[1]==0x29 && f.data[2]==1 && f.data[3]==0 &&
          f.can_data_length_code==(target.operation==LogOperation::COUNT?4:6),"mandatory selector0 and exact operation-specific request width");
    if (target.operation==LogOperation::RECORD) check(f.data[4]==uint8_t(target.index) && f.data[5]==uint8_t(target.index>>8),"literal uint16 LE record index, not a property id");
    return make_rmi_response_expectation(f.can_id);
}
inline void reply(esphome::test_canbus::TestCanbus &bus,uint32_t response,const std::vector<uint8_t> &bytes) {
    if (bytes.size()<=8) { bus.receive_frame(response,bytes);return; }
    std::size_t offset=0;uint8_t part=0;
    while (offset<bytes.size()) {
        const auto n=std::min(std::size_t(7),bytes.size()-offset);
        std::vector<uint8_t> frame{uint8_t(part++ | (offset+n==bytes.size()?0x80:0))};
        frame.insert(frame.end(),bytes.begin()+offset,bytes.begin()+offset+n);
        bus.receive_frame(response|(1u<<14),frame);offset+=n;
    }
}
inline ReadOperationOutcome outcome(ZehnderComfoAirRead &reader,LogTarget target,RmiOutcomeStatus status) {
    ReadOperationOutcome out;
    check(reader.copy_operation_outcome(ReadTarget::for_log(target),out) && out.target==ReadTarget::for_log(target) &&
          out.result.status==status && out.attempted && out.obligation==ReadObligation::SERVER_LOOKUP_REQUIRED &&
          out.result.kind==(target.operation==LogOperation::COUNT?RmiRequestKind::LOG_COUNT:RmiRequestKind::LOG_RECORD),
          "target/operation/outcome/attempt and per-attempt server lookup remain explicit");
    return out;
}
inline void run(ZehnderComfoAirRead &reader,esphome::test_canbus::TestCanbus &bus) {
    ZehnderComfoAirRead::Log sample,retained;ReadOperationOutcome out;
    check(bus.sent.empty() && bus.requests.empty() && !reader.copy_log(count,sample),"no boot/poll/probe traffic or fabricated LOG zero");
    check(!reader.request_log(count,LogTraversalIntent::NOT_AUTHORIZED) && !reader.request(ReadTarget::for_log(count)) &&
          !reader.request_selection(0) && !reader.request(0) && bus.sent.empty(),"generic entry points and missing mutation intent cannot transmit LOG");
    const auto count_reply=request(reader,bus,count),record_reply=request(reader,bus,record);
    const auto sent=bus.sent.size();
    check(!reader.request_log(uncached,consent) && bus.sent.size()==sent,"shared selected session credits exert backpressure without traffic");
    const std::vector<uint8_t> count_bytes{0xfe,0xdc,0xba,0x98};
    std::vector<uint8_t> record_bytes{0x78,0x56,0x34,0x12,0xcd,0xab,0xef};
    record_bytes.insert(record_bytes.end(),15,0x80);record_bytes.push_back(0);
    reply(bus,record_reply,record_bytes);reply(bus,count_reply,count_bytes);
    check(reader.copy_log(count,sample) && sample.field0==0x98badcfe && sample.target==count && sample.length==4 &&
          sample.commit_id && sample.can_id==count_reply && sample.fresh(esphome::millis(),1000),"count exact UINT32, source/time/validity is not entity float");
    outcome(reader,count,RmiOutcomeStatus::OK);
    check(reader.copy_log(record,retained) && retained.field0==0x12345678 && retained.field4==0xabcd && retained.field6==0xef && retained.text_length==15 &&
          retained.length==23 && retained.target==record && retained.can_id==(record_reply|(1u<<14)),"fragmented record preserves exact raw typed fields and capacity-ending NUL, no physical labels");
    for (std::size_t i=0;i<record_bytes.size();++i) check(retained.encoded[i]==record_bytes[i],"every returned record byte retained without text conversion/truncation");
    check(reader.copy_log_for_serve(1,retained.commit_id,sample) && !reader.copy_log_for_serve(1,retained.commit_id+1,sample) &&
          !reader.copy_log_for_serve(0,sample.commit_id,sample),"exposure and exact commit serving stay independent from raw notifications");
    auto response=request(reader,bus,uncached);reply(bus,response,{1,0,0,0,2,0,3,0});
    outcome(reader,uncached,RmiOutcomeStatus::OK);
    check(!reader.copy_log(uncached,sample),"uncached record retains outcome only, not a hidden side store");
    response=request(reader,bus,other);bus.receive_frame(response|(1u<<15),{0x0c});
    auto absent=outcome(reader,other,RmiOutcomeStatus::ERROR);
    check(absent.result.origin==RmiOutcomeOrigin::REMOTE && absent.result.error_code==0x0c && !reader.copy_log(other,sample),"ordinary absent server endpoint never becomes zero or a readiness latch");
    response=request(reader,bus,record);bus.receive_frame(response|(1u<<15),{1});
    outcome(reader,record,RmiOutcomeStatus::ERROR);
    check(reader.copy_log(record,sample) && sample.commit_id==retained.commit_id && sample.received_ms==retained.received_ms,"record helper status1 preserves prior successful bytes/time, not no-mutation proof");
    esphome::delay(1100);reader.loop();
    response=request(reader,bus,record);reply(bus,response,{0,0,0,0,0,0,0,0});
    check(reader.copy_log(record,sample) && sample.field0==0 && sample.text_length==0 && sample.length==8 && sample.commit_id>retained.commit_id,"minimal empty-text record is a real present success");
    retained=sample;
    request(reader,bus,record);check(reader.cancel_log(record),"ordinary local LOG cancel sends no remote undo");
    outcome(reader,record,RmiOutcomeStatus::CANCELLED);
    check(reader.copy_log(record,sample) && sample.commit_id==retained.commit_id,"attempted cancel retains prior sample, no mutation-free guarantee");
    request(reader,bus,other);esphome::delay(1100);reader.loop();
    outcome(reader,other,RmiOutcomeStatus::TIMEOUT);
    check(!reader.copy_log(other,sample),"normal no-reply deadline never fabricates absent count");
    const auto terminal=bus.sent.size();reader.loop();
    check(bus.sent.size()==terminal && bus.requests.empty(),"no retry, confirmation read, or feedback command");
}
}
