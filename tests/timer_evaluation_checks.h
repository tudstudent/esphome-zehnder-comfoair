#pragma once
#include "esphome/components/test_canbus/test_canbus.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"
#include <algorithm>
namespace timer_evaluation_test {
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
inline constexpr auto consent=TimerEvaluationIntent::ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY;
inline constexpr TimerTarget first{1,9,2}, second{2,1,11}, uncached{1,10,1};
inline const std::array<uint8_t,14> high={0xA5,1,0x23,0x45,0x67,0x89,0xAB,0xCD,0xEF,0xFF,0xFF,0xFF,0xFF,0x7E};
inline const std::array<uint8_t,14> zero{};
template<typename Bus>
uint32_t request(ZehnderComfoAirRead &reader, Bus &bus, const TimerTarget &target) {
    auto before=bus.sent.size();
    check(reader.request_timer_evaluation(target,consent),"dedicated per-call acknowledged timer evaluation starts");
    check(bus.sent.size()==before+1,"exactly one fixed4B request frame");
    const auto &f=bus.sent.back();
    check(f.can_data_length_code==4 && f.data[0]==0x83 && f.data[1]==0x15 &&
          f.data[2]==target.subunit && f.data[3]==target.index && f.use_extended_id &&
          !f.remote_transmission_request,"83 15 wire-subunit wire-index, no +1/FF/property sentinel");
    return make_rmi_response_expectation(f.can_id);
}
template<typename Bus>
void reply(Bus &bus,uint32_t response,const std::array<uint8_t,14> &bytes) {
    constexpr std::size_t chunk_capacity=sizeof(RmiFrame{}.data)-1;
    std::size_t offset=0,frames=0;
    while (offset<bytes.size()) {
        const auto n=std::min(chunk_capacity,bytes.size()-offset);
        std::vector<uint8_t> frame{uint8_t(frames | (offset+n==bytes.size()?0x80:0))};
        frame.insert(frame.end(),bytes.begin()+offset,bytes.begin()+offset+n);
        bus.receive_frame(response | (1u<<14),frame);
        offset+=n; ++frames;
    }
    check(frames==(bytes.size()+chunk_capacity-1)/chunk_capacity,"reply fragment count derived from shared frame payload capacity");
    std::printf("TIMER_REPLY bytes=%zu frame_capacity=%zu fragments=%zu\n",bytes.size(),chunk_capacity,frames);
}
inline ReadOperationOutcome outcome(ZehnderComfoAirRead &reader,TimerTarget target,RmiOutcomeStatus status) {
    ReadOperationOutcome out;
    check(reader.copy_operation_outcome(ReadTarget::for_timer_evaluation(target),out) &&
          out.target==ReadTarget::for_timer_evaluation(target) && out.result.kind==RmiRequestKind::TIMER_EVALUATION &&
          out.result.status==status && out.obligation==ReadObligation::SERVER_CHECK_REQUIRED,
          "target-bound timer outcome retains SERVER_CHECK_REQUIRED, not host-ready");
    return out;
}
inline ZehnderComfoAirRead::TimerEvaluation sample(ZehnderComfoAirRead &reader,TimerTarget target,
    uint32_t can_id,uint32_t before,const std::array<uint8_t,14> &bytes) {
    ZehnderComfoAirRead::TimerEvaluation out;
    check(reader.copy_timer_evaluation(target,out) && out.target==target && out.present &&
          out.length==14 && out.commit_id && out.can_id==can_id &&
          uint32_t(out.received_ms-before)<=uint32_t(esphome::millis()-before),"exact timer target/time/CAN/commit sample");
    for (std::size_t i=0;i<14;++i) check(out.encoded[i]==bytes[i],"exact retained14B raw payload");
    check(out.raw_byte==bytes[0] && out.value_byte==bytes[13],"raw byte fields are not normalized Boolean");
    if (bytes==high) check(out.raw_words==std::array<uint32_t,3>{0x67452301,0xEFCDAB89,UINT32_MAX},"independent high-bit LE-u32 bit-pattern oracle");
    else check(out.raw_words==std::array<uint32_t,3>{0,0,0},"successful zero result is present, not absence");
    return out;
}
template<typename Bus>
void run(ZehnderComfoAirRead &reader,Bus &bus) {
    ZehnderComfoAirRead::TimerEvaluation copied;
    ReadOperationOutcome out;
    check(bus.sent.empty() && bus.requests.empty(),"no timer boot/default/poll/probe traffic");
    check(!reader.copy_timer_evaluation(first,copied) &&
          !reader.copy_operation_outcome(ReadTarget::for_timer_evaluation(first),out),"no invented timer sample/outcome");
    check(!reader.request(0) && !reader.request_selection(0) &&
          !reader.request(ReadTarget::for_timer_evaluation(first)) &&
          !reader.request({1,21,9,2},RmiGetType::ACTUAL) &&
          !reader.request_timer_evaluation(first,TimerEvaluationIntent::NOT_AUTHORIZED) && bus.sent.empty(),
          "generic group/selection/tag/source APIs and missing consent add no TX");
    const auto r1=request(reader,bus,first),r2=request(reader,bus,second);
    const auto sent=bus.sent.size();
    check(!reader.request_timer_evaluation(uncached,consent) && bus.sent.size()==sent,"shared concurrency credit backpressure no TX");
    auto at=esphome::millis(); reply(bus,r2,zero);
    const auto s2=sample(reader,second,r2 | (1u<<14),at,zero);
    check(reader.copy_timer_evaluation_for_serve(1,s2.commit_id,copied),"exposed cached timer serves exact commit");
    check(!reader.copy_timer_evaluation_for_serve(1,s2.commit_id+1,copied),"wrong timer commit cannot serve");
    at=esphome::millis(); reply(bus,r1,high);
    const auto s1=sample(reader,first,r1 | (1u<<14),at,high);
    outcome(reader,first,RmiOutcomeStatus::OK);
    check(!reader.copy_timer_evaluation_for_serve(0,s1.commit_id,copied),"raw cached unexposed timer cannot serve");
    ZehnderComfoAirRead::Sample property;
    ZehnderComfoAirRead::Bitmap bitmap;
    check(!reader.copy_reported(0,property) && !reader.copy_error_bitmap({1},bitmap),"timer result never becomes property or bitmap source");
    auto r=request(reader,bus,uncached);reply(bus,r,high);
    outcome(reader,uncached,RmiOutcomeStatus::OK);
    check(!reader.copy_timer_evaluation(uncached,copied),"uncached timer has outcome but no persistent sample");
    r=request(reader,bus,first);bus.receive_frame(r | (1u<<15),{0x11});
    out=outcome(reader,first,RmiOutcomeStatus::ERROR);
    check(out.result.origin==RmiOutcomeOrigin::REMOTE && out.result.error_code==0x11 &&
          reader.copy_timer_evaluation(first,copied) && copied.commit_id==s1.commit_id &&
          copied.received_ms==s1.received_ms,"ordinary REMOTE11 preserves last-success bytes/time, no no-mutation claim");
    r=request(reader,bus,first);at=esphome::millis();reply(bus,r,zero);
    const auto next=sample(reader,first,r | (1u<<14),at,zero);
    check(next.commit_id>s1.commit_id,"subsequent successful zero gets new timer commit");
    esphome::delay(1100);reader.loop();
    request(reader,bus,first);
    check(reader.cancel_timer_evaluation(first),"ordinary dedicated timer cancel");
    outcome(reader,first,RmiOutcomeStatus::CANCELLED);
    check(reader.copy_timer_evaluation(first,copied) && copied.commit_id==next.commit_id,"cancel preserves timer success");
    request(reader,bus,second);esphome::delay(1100);reader.loop();
    outcome(reader,second,RmiOutcomeStatus::TIMEOUT);
    check(reader.copy_timer_evaluation(second,copied) && copied.commit_id==s2.commit_id,"timeout preserves independent peer success");
    for (uint16_t i=0;i<3;++i) {
        ReadSelection selection;
        check(reader.copy_selection(i,selection) && selection.obligation==ReadObligation::SERVER_CHECK_REQUIRED,"server readiness never latches satisfied");
    }
    const auto terminal=bus.sent.size();reader.loop();
    check(bus.sent.size()==terminal && bus.requests.empty(),"no retry/automatic confirmation/PDO traffic");
}
}
