#define ZEHNDER_RMI_TEXT_CAPACITY 16
#include "components/zehnder_comfoair_read/reported_store.h"
#include <cassert>
#include <cstdio>
using namespace zehnder_comfoair_q;
int main() {
    uint8_t request[6]{};std::size_t written=0;
    const LogTarget count{1,LogOperation::COUNT,0},record{1,LogOperation::RECORD,0x1234};
    assert(encode_rmi_log(count,request,6,written)==RmiCodecStatus::OK && written==4);
    const uint8_t expected_count[]={0x80,0x29,1,0};
    for (unsigned i=0;i<4;++i) assert(request[i]==expected_count[i]);
    assert(encode_rmi_log(record,request,6,written)==RmiCodecStatus::OK && written==6);
    const uint8_t expected_record[]={0x81,0x29,1,0,0x34,0x12};
    for (unsigned i=0;i<6;++i) assert(request[i]==expected_record[i]);
    assert(!log_target_valid({1,LogOperation::COUNT,1}) && !log_target_valid({0,LogOperation::COUNT,0}));
    assert(!log_binding_valid(record,0) && !log_binding_valid(count,16));
    const uint8_t count_bytes[]={0xfe,0xdc,0xba,0x98};
    const uint8_t record_bytes[]={0x78,0x56,0x34,0x12,0xcd,0xab,0xef,0x80,'B',0};
    std::array<ValidatedReadValue,4> values{};std::size_t fields=0;
    using Store=ReportedResultStore<0,0,0,0,0,0,0,0,2,23>;
    Store store;const ReadSelection selections[]={ReadSelection::for_log(count,0,true,false),ReadSelection::for_log(record,16,true,true)};
    assert(store.configure(selections,2));Store::Log out;
    assert(!store.copy_log(count,out));
    assert(decode_rmi_log(LogOperation::COUNT,0,count_bytes,4,values.data(),4,fields)==RmiCodecStatus::OK && fields==1);
    assert(values[0].numeric.raw==0x98badcfe && values[0].representation==Representation::UINT32);
    assert(store.commit_log(count,values.data(),fields,count_bytes,4,12,34,1) && store.copy_log(count,out));
    assert(out.field0==0x98badcfe && out.target==count && out.present && out.length==4 && out.commit_id==1);
    assert(decode_rmi_log(LogOperation::RECORD,16,record_bytes,sizeof(record_bytes),values.data(),4,fields)==RmiCodecStatus::OK && fields==4);
    assert(store.commit_log(record,values.data(),fields,record_bytes,sizeof(record_bytes),15,35,2));
    assert(store.copy_log(record,out) && out.field0==0x12345678 && out.field4==0xabcd && out.field6==0xef && out.text_length==2);
    for (unsigned i=0;i<sizeof(record_bytes);++i) assert(out.encoded[i]==record_bytes[i]);
    // Internal typed/schema rejection only, never malformed engine input.
    values[1].representation=Representation::UINT8;
    assert(!store.commit_log(record,values.data(),fields,record_bytes,sizeof(record_bytes),20,40,3));
    assert(store.copy_log(record,out) && out.commit_id==2);
    Store failed;auto bad=selections[1];bad.log_text_capacity=24;
    ReadSelection invalid[]={selections[0],bad};
    assert(!failed.configure(invalid,2) && failed.configure(selections,2));
    assert(!(ReadTarget::for_log(count)==ReadTarget::for_log({1,LogOperation::RECORD,0})));
    assert(!(ReadTarget::for_log(count)==ReadTarget::for_property({1,41,1,128},RmiGetType::ACTUAL)));
    std::puts("PASS: literal LOG vectors, exact typed structured values, atomic canonical partition and internal shape/selection rejection");
}
