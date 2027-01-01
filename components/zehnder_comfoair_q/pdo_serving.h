#pragma once
// Optional stored-only entity adapters. The raw component never includes this.
#include "zehnder_comfoair_q.h"
#include "airflow_constraints.h"
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
namespace zehnder_comfoair_q {
#ifdef USE_SENSOR
inline bool serve_pdo_sensor(ZehnderComfoAirQ *core, esphome::sensor::Sensor *entity,
                             const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !entity) return false;
    // Own the accepted event sample before either publication callback can run.
    const PdoStateSample snapshot = *sample;
    // Float is presentation only. This guard covers UINT64/INT64 values outside
    // the float-exact 2^24 range only; exact raw/text access remains available.
    // UINT32 raw duration publication (PDO 81/82) is lossy above 2^24 while the
    // exact store/bytes and formatted duration text remain authoritative.
    if ((snapshot.representation == Representation::UINT64 || snapshot.representation == Representation::INT64) &&
        (snapshot.value.is_signed ? (snapshot.value.signed_value() < -16777216LL || snapshot.value.signed_value() > 16777216LL)
                                  : snapshot.value.raw > 16777216ULL)) return false;
    entity->publish_state(snapshot.value.is_signed ? float(snapshot.value.signed_value()) : float(snapshot.value.raw));
    return true;
}
#endif
#ifdef USE_TEXT_SENSOR
inline bool serve_pdo_text(ZehnderComfoAirQ *core, esphome::text_sensor::TextSensor *entity,
                           const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !entity) return false;
    const PdoStateSample snapshot = *sample;
    entity->publish_state(snapshot.value.is_signed ? std::to_string(snapshot.value.signed_value()) : std::to_string(snapshot.value.raw));
    return true;
}
inline bool serve_pdo_bitmask_text(ZehnderComfoAirQ *core, esphome::text_sensor::TextSensor *entity,
                                   const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !entity) return false;
    const PdoStateSample snapshot = *sample;
    if (snapshot.representation != Representation::UINT64) return false;
    entity->publish_state(airflow_constraints_to_string(snapshot.value.raw));
    return true;
}
#endif
#if defined(USE_SENSOR) && defined(USE_TEXT_SENSOR)
inline bool serve_pdo_duration(ZehnderComfoAirQ *core, esphome::sensor::Sensor *raw,
                               esphome::text_sensor::TextSensor *formatted,
                               const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !raw || !formatted) return false;
    // Own the whole validated event sample before either entity callback can
    // publish: a nested receive may advance the store and serve its own event
    // without changing this duration event's raw or formatted output.
    const PdoStateSample snapshot = *sample;
    if (snapshot.representation != Representation::UINT32) return false;
    const uint32_t duration = uint32_t(snapshot.value.raw);
    raw->publish_state(duration);
    formatted->publish_state(ZehnderComfoAirQ::seconds_to_human_readable(duration));
    return true;
}
#endif
}
