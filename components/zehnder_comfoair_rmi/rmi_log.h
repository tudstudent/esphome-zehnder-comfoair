#pragma once
#include "rmi_value.h"
#include "rmi_read.h"

namespace zehnder_comfoair_q {
enum class LogOperation : uint8_t { COUNT = 0x80, RECORD = 0x81 };
struct LogTarget {
    uint8_t peer = 0;
    LogOperation operation = LogOperation::COUNT;
    uint16_t index = 0;
    bool operator==(const LogTarget &other) const { return peer==other.peer && operation==other.operation && index==other.index; }
};
enum class LogTraversalIntent : uint8_t { NOT_AUTHORIZED, ACKNOWLEDGE_POSSIBLE_MARKER_WRITE };
inline bool log_target_valid(const LogTarget &target) {
    return target.peer>=1 && target.peer<=63 &&
        ((target.operation==LogOperation::COUNT && target.index==0) || target.operation==LogOperation::RECORD);
}
inline bool log_binding_valid(const LogTarget &target, uint8_t text_capacity) {
    return log_target_valid(target) && (target.operation==LogOperation::COUNT ? text_capacity==0 : text_capacity>=1 && text_capacity<=249);
}
inline RmiCodecStatus encode_rmi_log(const LogTarget &target, uint8_t *out, std::size_t capacity, std::size_t &written) {
    written=0;
    if (!log_target_valid(target) || !out) return RmiCodecStatus::INVALID;
    const std::size_t size=target.operation==LogOperation::COUNT?4:6;
    if (capacity<size) return RmiCodecStatus::TOO_LARGE;
    out[0]=uint8_t(target.operation);out[1]=0x29;out[2]=1;out[3]=0;
    if (size==6) { out[4]=uint8_t(target.index);out[5]=uint8_t(target.index>>8); }
    written=size;return RmiCodecStatus::OK;
}
// The sole LOG wire decode, at executor completion. Store/serving consume these
// retained typed fields and exact byte ranges rather than parsing the wire again.
inline RmiCodecStatus decode_rmi_log(LogOperation operation, uint8_t text_capacity,
                                    const uint8_t *bytes, std::size_t length,
                                    ValidatedReadValue *values, std::size_t capacity, std::size_t &count) {
    count=0;
    if (!bytes || !values) return RmiCodecStatus::INVALID;
    const bool record=operation==LogOperation::RECORD;
    if (operation!=LogOperation::COUNT && !record) return RmiCodecStatus::INVALID;
    if ((!record && (length!=4 || text_capacity)) || (record && (!text_capacity || text_capacity>249 || length<8 || length>7u+text_capacity)))
        return RmiCodecStatus::INVALID;
    if (capacity<(record?4u:1u)) return RmiCodecStatus::TOO_LARGE;
    const Representation types[]={Representation::UINT32,Representation::UINT16,Representation::UINT8,Representation::TEXT};
    const uint16_t offsets[]={0,4,6,7};
    for (std::size_t i=0;i<(record?4u:1u);++i) {
        RepresentationValue value;
        const auto width=i==3?length-7:representation_width(types[i]);
        if (decode_representation(types[i],DecodeContext::RMI,bytes+offsets[i],width,i==3?text_capacity:0,value)!=DecodeStatus::OK)
            return RmiCodecStatus::INVALID;
        values[i]=retain_read_value(value,offsets[i]);
    }
    count=record?4:1;return RmiCodecStatus::OK;
}
}
