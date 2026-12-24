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
#include <limits>
namespace zehnder_comfoair_q {
#ifdef USE_SENSOR
inline bool serve_pdo_sensor(ZehnderComfoAirQ *core, esphome::sensor::Sensor *entity,
                             const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !entity) return false;
    // Float is presentation only. Refuse values that float cannot exactly carry
    // for wide selectors; exact raw/text access remains available.
    if ((sample->type == PdoType::UINT64 || sample->type == PdoType::INT64) &&
        (sample->value.is_signed ? (sample->value.signed_value() < -16777216LL || sample->value.signed_value() > 16777216LL)
                                 : sample->value.raw > 16777216ULL)) return false;
    entity->publish_state(sample->value.is_signed ? float(sample->value.signed_value()) : float(sample->value.raw));
    return true;
}
#endif
#ifdef USE_TEXT_SENSOR
inline bool serve_pdo_text(ZehnderComfoAirQ *core, esphome::text_sensor::TextSensor *entity,
                           const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !entity) return false;
    entity->publish_state(sample->value.is_signed ? std::to_string(sample->value.signed_value()) : std::to_string(sample->value.raw));
    return true;
}
inline bool serve_pdo_bitmask_text(ZehnderComfoAirQ *core, esphome::text_sensor::TextSensor *entity,
                                         const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !entity || sample->type != PdoType::UINT64) return false;
    entity->publish_state(airflow_constraints_to_string(sample->value.raw));
    return true;
}
#endif
#if defined(USE_SENSOR) && defined(USE_TEXT_SENSOR)
inline bool serve_pdo_duration(ZehnderComfoAirQ *core, esphome::sensor::Sensor *raw,
                               esphome::text_sensor::TextSensor *formatted,
                               const StateIdentity &selector, uint32_t received_ms, uint64_t commit_id) {
    const auto *sample = core->sample_for_serve(selector, received_ms, commit_id);
    if (!sample || !raw || !formatted || sample->type != PdoType::UINT32) return false;
    // Copy the validated event value before either entity callback can publish:
    // an external callback may commit a new sample into the same borrowed slot.
    const uint32_t duration = uint32_t(sample->value.raw);
    raw->publish_state(duration);
    formatted->publish_state(ZehnderComfoAirQ::seconds_to_human_readable(duration));
    return true;
}
#endif
}
