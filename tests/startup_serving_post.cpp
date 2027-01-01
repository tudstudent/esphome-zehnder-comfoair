// Existing-46 per-row production serving proof, phase C: filtered final outputs, malformed no-republish, result gating.
// These boundary/application-convention vectors (for example 0xffffffff, -32768, 0x00/0xff and "n/a" presentation)
// are application presentation/boundary conventions, NOT proven device sentinels or physical units.
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto &core = *id(comfoair);
auto same_sample = [](const PdoStateSample &a, const PdoStateSample &b) {
  if (a.identity.endpoint != b.identity.endpoint || a.identity.any_node != b.identity.any_node ||
      a.identity.node != b.identity.node || a.identity.group != b.identity.group ||
      a.representation != b.representation || a.value.raw != b.value.raw || a.value.is_signed != b.value.is_signed ||
      a.encoded_length != b.encoded_length || a.received_ms != b.received_ms ||
      a.commit_id != b.commit_id || a.origin.can_id != b.origin.can_id ||
      a.origin.extended != b.origin.extended || a.origin.remote_transmission_request != b.origin.remote_transmission_request)
    return false;
  for (size_t k = 0; k < a.encoded_length; ++k) if (a.encoded[k] != b.encoded[k]) return false;
  return true;
};
auto malformed = [&](uint16_t endpoint, const std::vector<uint8_t> &payload, uint8_t group, uint8_t node) {
  const uint32_t can_id = (uint32_t(endpoint) << 14) | (uint32_t(group) << 6) | uint32_t(node);
  bus.receive_with_id(can_id, payload);
};
{ // PDO 16 final state, malformed retention and result gating
  const StateIdentity selector{16, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(16) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 16 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[0];
    check(before > 0, "PDO 16 primary serving publication observed");
    check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 255.0f), "PDO 16 final boundary/application-convention served state");
    check(!id(away_indicator).state, "PDO 16 final boundary/application-convention served state");
    malformed(16, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[0] == before, "PDO 16 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(away_indicator_raw), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[0] == before,
          "PDO 16 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 49 final state, malformed retention and result gating
  const StateIdentity selector{49, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(49) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 49 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[1];
    check(before > 0, "PDO 49 primary serving publication observed");
    check(id(operating_mode).state == "Auto", "PDO 49 final boundary/application-convention served state");
    malformed(49, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[1] == before, "PDO 49 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_text(&core, id(operating_mode), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[1] == before,
          "PDO 49 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 54 final state, malformed retention and result gating
  const StateIdentity selector{54, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(54) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 54 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[2];
    check(before > 0, "PDO 54 primary serving publication observed");
    check(id(supply_fan_mode).state == "Balanced", "PDO 54 final boundary/application-convention served state");
    malformed(54, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[2] == before, "PDO 54 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_text(&core, id(supply_fan_mode), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[2] == before,
          "PDO 54 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 55 final state, malformed retention and result gating
  const StateIdentity selector{55, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(55) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 55 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[3];
    check(before > 0, "PDO 55 primary serving publication observed");
    check(id(exhaust_fan_mode).state == "Balanced", "PDO 55 final boundary/application-convention served state");
    malformed(55, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[3] == before, "PDO 55 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_text(&core, id(exhaust_fan_mode), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[3] == before,
          "PDO 55 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 56 final state, malformed retention and result gating
  const StateIdentity selector{56, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(56) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 56 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[4];
    check(before > 0, "PDO 56 primary serving publication observed");
    check(p4_startup_serving::near(id(manual_mode_raw).get_raw_state(), 255.0f), "PDO 56 final boundary/application-convention served state");
    malformed(56, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[4] == before, "PDO 56 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(manual_mode_raw), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[4] == before,
          "PDO 56 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 65 final state, malformed retention and result gating
  const StateIdentity selector{65, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(3) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(65) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 65 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[5];
    check(before > 0, "PDO 65 primary serving publication observed");
    check(p4_startup_serving::near(id(fan_level_raw).get_raw_state(), 3.0f), "PDO 65 final boundary/application-convention served state");
    check(id(fan_level).state == "High", "PDO 65 final boundary/application-convention served state");
    malformed(65, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[5] == before, "PDO 65 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(fan_level_raw), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[5] == before,
          "PDO 65 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 66 final state, malformed retention and result gating
  const StateIdentity selector{66, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(66) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 66 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[6];
    check(before > 0, "PDO 66 primary serving publication observed");
    check(id(bypass_activation_mode).state == "255", "PDO 66 final boundary/application-convention served state");
    malformed(66, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[6] == before, "PDO 66 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_text(&core, id(bypass_activation_mode), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[6] == before,
          "PDO 66 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 67 final state, malformed retention and result gating
  const StateIdentity selector{67, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(67) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 67 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[7];
    check(before > 0, "PDO 67 primary serving publication observed");
    check(id(temperature_profile).state == "255", "PDO 67 final boundary/application-convention served state");
    malformed(67, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[7] == before, "PDO 67 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_text(&core, id(temperature_profile), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[7] == before,
          "PDO 67 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 81 final state, malformed retention and result gating
  const StateIdentity selector{81, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT32 && sample->value.raw == uint64_t(4294967295) &&
                    sample->encoded_length == 4 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(81) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 81 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[8];
    check(before > 0, "PDO 81 primary serving publication observed");
    check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 4294967296.0f, 0.5f), "PDO 81 final boundary/application-convention served state");
    check(id(next_fan_change_in).state == "n/a", "PDO 81 final boundary/application-convention served state");
    malformed(81, std::vector<uint8_t>{0x11, 0x22, 0x33}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[8] == before, "PDO 81 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_duration(&core, id(next_fan_change_in_raw), id(next_fan_change_in), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[8] == before,
          "PDO 81 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 82 final state, malformed retention and result gating
  const StateIdentity selector{82, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT32 && sample->value.raw == uint64_t(4294967295) &&
                    sample->encoded_length == 4 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(82) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 82 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[9];
    check(before > 0, "PDO 82 primary serving publication observed");
    check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 4294967296.0f, 0.5f), "PDO 82 final boundary/application-convention served state");
    check(id(next_bypass_change_in).state == "n/a", "PDO 82 final boundary/application-convention served state");
    malformed(82, std::vector<uint8_t>{0x11, 0x22, 0x33}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[9] == before, "PDO 82 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_duration(&core, id(next_bypass_change_in_raw), id(next_bypass_change_in), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[9] == before,
          "PDO 82 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 117 final state, malformed retention and result gating
  const StateIdentity selector{117, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(117) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 117 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[10];
    check(before > 0, "PDO 117 primary serving publication observed");
    check(p4_startup_serving::near(id(exhaust_fan_duty).get_raw_state(), 255.0f), "PDO 117 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(exhaust_fan_duty).state, 255.0f), "PDO 117 final boundary/application-convention served state");
    malformed(117, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[10] == before, "PDO 117 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(exhaust_fan_duty), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[10] == before,
          "PDO 117 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 118 final state, malformed retention and result gating
  const StateIdentity selector{118, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(118) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 118 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[11];
    check(before > 0, "PDO 118 primary serving publication observed");
    check(p4_startup_serving::near(id(supply_fan_duty).get_raw_state(), 255.0f), "PDO 118 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(supply_fan_duty).state, 255.0f), "PDO 118 final boundary/application-convention served state");
    malformed(118, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[11] == before, "PDO 118 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(supply_fan_duty), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[11] == before,
          "PDO 118 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 119 final state, malformed retention and result gating
  const StateIdentity selector{119, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(119) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 119 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[12];
    check(before > 0, "PDO 119 primary serving publication observed");
    check(p4_startup_serving::near(id(exhaust_fan_flow).get_raw_state(), 65535.0f), "PDO 119 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(exhaust_fan_flow).state, 65535.0f), "PDO 119 final boundary/application-convention served state");
    malformed(119, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[12] == before, "PDO 119 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(exhaust_fan_flow), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[12] == before,
          "PDO 119 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 120 final state, malformed retention and result gating
  const StateIdentity selector{120, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(120) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 120 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[13];
    check(before > 0, "PDO 120 primary serving publication observed");
    check(p4_startup_serving::near(id(supply_fan_flow).get_raw_state(), 65535.0f), "PDO 120 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(supply_fan_flow).state, 65535.0f), "PDO 120 final boundary/application-convention served state");
    malformed(120, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[13] == before, "PDO 120 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(supply_fan_flow), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[13] == before,
          "PDO 120 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 121 final state, malformed retention and result gating
  const StateIdentity selector{121, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(121) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 121 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[14];
    check(before > 0, "PDO 121 primary serving publication observed");
    check(p4_startup_serving::near(id(exhaust_fan_speed).get_raw_state(), 65535.0f), "PDO 121 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(exhaust_fan_speed).state, 65540.0f), "PDO 121 final boundary/application-convention served state");
    malformed(121, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[14] == before, "PDO 121 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(exhaust_fan_speed), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[14] == before,
          "PDO 121 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 122 final state, malformed retention and result gating
  const StateIdentity selector{122, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(122) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 122 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[15];
    check(before > 0, "PDO 122 primary serving publication observed");
    check(p4_startup_serving::near(id(supply_fan_speed).get_raw_state(), 65535.0f), "PDO 122 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(supply_fan_speed).state, 65540.0f), "PDO 122 final boundary/application-convention served state");
    malformed(122, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[15] == before, "PDO 122 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(supply_fan_speed), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[15] == before,
          "PDO 122 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 128 final state, malformed retention and result gating
  const StateIdentity selector{128, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(128) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 128 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[16];
    check(before > 0, "PDO 128 primary serving publication observed");
    check(p4_startup_serving::near(id(power).get_raw_state(), 65535.0f), "PDO 128 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(power).state, 65535.0f), "PDO 128 final boundary/application-convention served state");
    malformed(128, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[16] == before, "PDO 128 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(power), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[16] == before,
          "PDO 128 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 129 final state, malformed retention and result gating
  const StateIdentity selector{129, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(129) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 129 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[17];
    check(before > 0, "PDO 129 primary serving publication observed");
    check(p4_startup_serving::near(id(energy_ytd).get_raw_state(), 65535.0f), "PDO 129 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(energy_ytd).state, 65535.0f), "PDO 129 final boundary/application-convention served state");
    malformed(129, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[17] == before, "PDO 129 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(energy_ytd), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[17] == before,
          "PDO 129 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 130 final state, malformed retention and result gating
  const StateIdentity selector{130, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(130) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 130 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[18];
    check(before > 0, "PDO 130 primary serving publication observed");
    check(p4_startup_serving::near(id(energy_since_start).get_raw_state(), 65535.0f), "PDO 130 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(energy_since_start).state, 65535.0f), "PDO 130 final boundary/application-convention served state");
    malformed(130, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[18] == before, "PDO 130 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(energy_since_start), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[18] == before,
          "PDO 130 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 192 final state, malformed retention and result gating
  const StateIdentity selector{192, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(192) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 192 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[19];
    check(before > 0, "PDO 192 primary serving publication observed");
    check(p4_startup_serving::near(id(filter_replacement_remaining_days).get_raw_state(), 65535.0f), "PDO 192 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(filter_replacement_remaining_days).state, 65535.0f), "PDO 192 final boundary/application-convention served state");
    malformed(192, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[19] == before, "PDO 192 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(filter_replacement_remaining_days), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[19] == before,
          "PDO 192 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 209 final state, malformed retention and result gating
  const StateIdentity selector{209, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(209) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 209 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[20];
    check(before > 0, "PDO 209 primary serving publication observed");
    check(p4_startup_serving::near(id(running_mean_outdoor_temp).get_raw_state(), -32768.0f), "PDO 209 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(running_mean_outdoor_temp).state, -3276.8f, 0.05f), "PDO 209 final boundary/application-convention served state");
    malformed(209, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[20] == before, "PDO 209 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(running_mean_outdoor_temp), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[20] == before,
          "PDO 209 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 210 final state, malformed retention and result gating
  const StateIdentity selector{210, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::BOOL && sample->value.raw == uint64_t(0) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(210) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 210 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[21];
    check(before > 0, "PDO 210 primary serving publication observed");
    check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 0.0f), "PDO 210 final boundary/application-convention served state");
    check(!id(heating_season).state, "PDO 210 final boundary/application-convention served state");
    malformed(210, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[21] == before, "PDO 210 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(heating_season_raw), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[21] == before,
          "PDO 210 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 211 final state, malformed retention and result gating
  const StateIdentity selector{211, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::BOOL && sample->value.raw == uint64_t(0) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(211) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 211 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[22];
    check(before > 0, "PDO 211 primary serving publication observed");
    check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 0.0f), "PDO 211 final boundary/application-convention served state");
    check(!id(cooling_season).state, "PDO 211 final boundary/application-convention served state");
    malformed(211, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[22] == before, "PDO 211 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(cooling_season_raw), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[22] == before,
          "PDO 211 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 212 final state, malformed retention and result gating
  const StateIdentity selector{212, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(212) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 212 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[23];
    check(before > 0, "PDO 212 primary serving publication observed");
    check(p4_startup_serving::near(id(profile_target_temp).get_raw_state(), -32768.0f), "PDO 212 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(profile_target_temp).state, -3276.8f, 0.05f), "PDO 212 final boundary/application-convention served state");
    malformed(212, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[23] == before, "PDO 212 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(profile_target_temp), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[23] == before,
          "PDO 212 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 213 final state, malformed retention and result gating
  const StateIdentity selector{213, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(213) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 213 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[24];
    check(before > 0, "PDO 213 primary serving publication observed");
    check(p4_startup_serving::near(id(avoided_heating_actual).get_raw_state(), 65535.0f), "PDO 213 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(avoided_heating_actual).state, 65.535f, 0.02f), "PDO 213 final boundary/application-convention served state");
    malformed(213, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[24] == before, "PDO 213 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(avoided_heating_actual), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[24] == before,
          "PDO 213 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 214 final state, malformed retention and result gating
  const StateIdentity selector{214, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(214) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 214 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[25];
    check(before > 0, "PDO 214 primary serving publication observed");
    check(p4_startup_serving::near(id(avoided_heating_ytd).get_raw_state(), 65535.0f), "PDO 214 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(avoided_heating_ytd).state, 65535.0f), "PDO 214 final boundary/application-convention served state");
    malformed(214, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[25] == before, "PDO 214 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(avoided_heating_ytd), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[25] == before,
          "PDO 214 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 215 final state, malformed retention and result gating
  const StateIdentity selector{215, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(215) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 215 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[26];
    check(before > 0, "PDO 215 primary serving publication observed");
    check(p4_startup_serving::near(id(avoided_heating_total).get_raw_state(), 65535.0f), "PDO 215 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(avoided_heating_total).state, 65535.0f), "PDO 215 final boundary/application-convention served state");
    malformed(215, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[26] == before, "PDO 215 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(avoided_heating_total), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[26] == before,
          "PDO 215 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 216 final state, malformed retention and result gating
  const StateIdentity selector{216, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(216) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 216 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[27];
    check(before > 0, "PDO 216 primary serving publication observed");
    check(p4_startup_serving::near(id(avoided_cooling_actual).get_raw_state(), 65535.0f), "PDO 216 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(avoided_cooling_actual).state, 65.535f, 0.02f), "PDO 216 final boundary/application-convention served state");
    malformed(216, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[27] == before, "PDO 216 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(avoided_cooling_actual), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[27] == before,
          "PDO 216 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 217 final state, malformed retention and result gating
  const StateIdentity selector{217, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(217) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 217 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[28];
    check(before > 0, "PDO 217 primary serving publication observed");
    check(p4_startup_serving::near(id(avoided_cooling_ytd).get_raw_state(), 65535.0f), "PDO 217 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(avoided_cooling_ytd).state, 65535.0f), "PDO 217 final boundary/application-convention served state");
    malformed(217, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[28] == before, "PDO 217 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(avoided_cooling_ytd), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[28] == before,
          "PDO 217 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 218 final state, malformed retention and result gating
  const StateIdentity selector{218, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(218) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 218 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[29];
    check(before > 0, "PDO 218 primary serving publication observed");
    check(p4_startup_serving::near(id(avoided_cooling_total).get_raw_state(), 65535.0f), "PDO 218 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(avoided_cooling_total).state, 65535.0f), "PDO 218 final boundary/application-convention served state");
    malformed(218, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[29] == before, "PDO 218 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(avoided_cooling_total), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[29] == before,
          "PDO 218 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 220 final state, malformed retention and result gating
  const StateIdentity selector{220, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(220) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 220 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[30];
    check(before > 0, "PDO 220 primary serving publication observed");
    check(p4_startup_serving::near(id(pre_heater_temp_before).get_raw_state(), -32768.0f), "PDO 220 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(pre_heater_temp_before).state, -3276.8f, 0.05f), "PDO 220 final boundary/application-convention served state");
    malformed(220, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[30] == before, "PDO 220 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(pre_heater_temp_before), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[30] == before,
          "PDO 220 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 221 final state, malformed retention and result gating
  const StateIdentity selector{221, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(221) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 221 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[31];
    check(before > 0, "PDO 221 primary serving publication observed");
    check(p4_startup_serving::near(id(post_heater_temp_after).get_raw_state(), -32768.0f), "PDO 221 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(post_heater_temp_after).state, -3276.8f, 0.05f), "PDO 221 final boundary/application-convention served state");
    malformed(221, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[31] == before, "PDO 221 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(post_heater_temp_after), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[31] == before,
          "PDO 221 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 225 final state, malformed retention and result gating
  const StateIdentity selector{225, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(2) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(225) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 225 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[32];
    check(before > 0, "PDO 225 primary serving publication observed");
    check(id(ventilation_mode).state == "Overruling", "PDO 225 final boundary/application-convention served state");
    malformed(225, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[32] == before, "PDO 225 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_text(&core, id(ventilation_mode), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[32] == before,
          "PDO 225 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 226 final state, malformed retention and result gating
  const StateIdentity selector{226, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT16 && sample->value.raw == uint64_t(65535) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(226) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 226 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[33];
    check(before > 0, "PDO 226 primary serving publication observed");
    check(p4_startup_serving::near(id(modulated_fan_speed).get_raw_state(), 65535.0f), "PDO 226 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(modulated_fan_speed).state, 65535.0f), "PDO 226 final boundary/application-convention served state");
    malformed(226, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[33] == before, "PDO 226 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(modulated_fan_speed), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[33] == before,
          "PDO 226 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 227 final state, malformed retention and result gating
  const StateIdentity selector{227, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(227) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 227 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[34];
    check(before > 0, "PDO 227 primary serving publication observed");
    check(p4_startup_serving::near(id(bypass_state).get_raw_state(), 255.0f), "PDO 227 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(bypass_state).state, 255.0f), "PDO 227 final boundary/application-convention served state");
    malformed(227, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[34] == before, "PDO 227 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(bypass_state), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[34] == before,
          "PDO 227 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 230 final state, malformed retention and result gating
  const StateIdentity selector{230, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT64 && sample->value.raw == uint64_t(UINT64_MAX) &&
                    sample->encoded_length == 8 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(230) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 230 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[35];
    check(before > 0, "PDO 230 primary serving publication observed");
    check(id(airflow_constraints).state == "0xffffffffffffffff: Resistance, PreheaterNegative, NoiseGuard, ResistanceGuard, FrostProtection, Bypass, AnalogInput1, AnalogInput2, AnalogInput3, AnalogInput4, Hood, AnalogPreset, ComfoCool, PreheaterPositive, RFSensorFlowPreset, RFSensorFlowProportional, TemperatureComfort, HumidityComfort, HumidityProtection, CO2ZoneX1, CO2ZoneX2, CO2ZoneX3, CO2ZoneX4, CO2ZoneX5, CO2ZoneX6, CO2ZoneX7, CO2ZoneX8, Unknown(bit 0), Unknown(bit 1), Unknown(bit 11), Unknown(bit 17), Unknown(bit 20), Unknown(bit 21), Unknown(bit 28), Unknown(bit 29), Unknown(bit 30), Unknown(bit 31), Unknown(bit 32), Unknown(bit 33), Unknown(bit 34), Unknown(bit 35), Unknown(bit 36), Unknown(bit 37), Unknown(bit 38), Unknown(bit 39), Unknown(bit 40), Unknown(bit 41), Unknown(bit 42), Unknown(bit 43), Unknown(bit 44), Unknown(bit 46), Unknown(bit 55), Unknown(bit 56), Unknown(bit 57), Unknown(bit 58), Unknown(bit 59), Unknown(bit 60), Unknown(bit 61), Unknown(bit 62), Unknown(bit 63)", "PDO 230 final boundary/application-convention served state");
    malformed(230, std::vector<uint8_t>{0x11, 0x22, 0x33, 0x44}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[35] == before, "PDO 230 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_bitmask_text(&core, id(airflow_constraints), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[35] == before,
          "PDO 230 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 274 final state, malformed retention and result gating
  const StateIdentity selector{274, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(274) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 274 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[36];
    check(before > 0, "PDO 274 primary serving publication observed");
    check(p4_startup_serving::near(id(extract_air_temp).get_raw_state(), -32768.0f), "PDO 274 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(extract_air_temp).state, -3276.8f, 0.05f), "PDO 274 final boundary/application-convention served state");
    malformed(274, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[36] == before, "PDO 274 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(extract_air_temp), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[36] == before,
          "PDO 274 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 275 final state, malformed retention and result gating
  const StateIdentity selector{275, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(275) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 275 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[37];
    check(before > 0, "PDO 275 primary serving publication observed");
    check(p4_startup_serving::near(id(exhaust_air_temp).get_raw_state(), -32768.0f), "PDO 275 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(exhaust_air_temp).state, -3276.8f, 0.05f), "PDO 275 final boundary/application-convention served state");
    malformed(275, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[37] == before, "PDO 275 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(exhaust_air_temp), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[37] == before,
          "PDO 275 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 276 final state, malformed retention and result gating
  const StateIdentity selector{276, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(276) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 276 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[38];
    check(before > 0, "PDO 276 primary serving publication observed");
    check(p4_startup_serving::near(id(outdoor_air_temp).get_raw_state(), -32768.0f), "PDO 276 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(outdoor_air_temp).state, -3276.8f, 0.05f), "PDO 276 final boundary/application-convention served state");
    malformed(276, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[38] == before, "PDO 276 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(outdoor_air_temp), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[38] == before,
          "PDO 276 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 277 final state, malformed retention and result gating
  const StateIdentity selector{277, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(277) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 277 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[39];
    check(before > 0, "PDO 277 primary serving publication observed");
    check(p4_startup_serving::near(id(pre_heater_temp_after).get_raw_state(), -32768.0f), "PDO 277 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(pre_heater_temp_after).state, -3276.8f, 0.05f), "PDO 277 final boundary/application-convention served state");
    malformed(277, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[39] == before, "PDO 277 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(pre_heater_temp_after), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[39] == before,
          "PDO 277 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 278 final state, malformed retention and result gating
  const StateIdentity selector{278, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::INT16 && sample->value.raw == uint64_t(uint64_t(int64_t(-32768))) &&
                    sample->encoded_length == 2 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(278) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 278 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[40];
    check(before > 0, "PDO 278 primary serving publication observed");
    check(p4_startup_serving::near(id(supply_air_temp).get_raw_state(), -32768.0f), "PDO 278 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(supply_air_temp).state, -3276.8f, 0.05f), "PDO 278 final boundary/application-convention served state");
    malformed(278, std::vector<uint8_t>{0x11}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[40] == before, "PDO 278 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(supply_air_temp), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[40] == before,
          "PDO 278 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 290 final state, malformed retention and result gating
  const StateIdentity selector{290, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(290) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 290 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[41];
    check(before > 0, "PDO 290 primary serving publication observed");
    check(p4_startup_serving::near(id(extract_air_humidity).get_raw_state(), 255.0f), "PDO 290 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(extract_air_humidity).state, 255.0f), "PDO 290 final boundary/application-convention served state");
    malformed(290, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[41] == before, "PDO 290 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(extract_air_humidity), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[41] == before,
          "PDO 290 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 291 final state, malformed retention and result gating
  const StateIdentity selector{291, true, 0, 0};
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(291) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 291 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[42];
    check(before > 0, "PDO 291 primary serving publication observed");
    check(p4_startup_serving::near(id(exhaust_air_humidity).get_raw_state(), 255.0f), "PDO 291 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(exhaust_air_humidity).state, 255.0f), "PDO 291 final boundary/application-convention served state");
    malformed(291, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[42] == before, "PDO 291 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(exhaust_air_humidity), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[42] == before,
          "PDO 291 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 292 final state, malformed retention and result gating
  const StateIdentity selector{292, true, 0, 0};
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(292) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 292 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[43];
    check(before > 0, "PDO 292 primary serving publication observed");
    check(p4_startup_serving::near(id(outdoor_air_humidity).get_raw_state(), 255.0f), "PDO 292 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(outdoor_air_humidity).state, 255.0f), "PDO 292 final boundary/application-convention served state");
    malformed(292, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[43] == before, "PDO 292 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(outdoor_air_humidity), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[43] == before,
          "PDO 292 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 293 final state, malformed retention and result gating
  const StateIdentity selector{293, true, 0, 0};
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(293) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 293 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[44];
    check(before > 0, "PDO 293 primary serving publication observed");
    check(p4_startup_serving::near(id(pre_heater_humidity_after).get_raw_state(), 255.0f), "PDO 293 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(pre_heater_humidity_after).state, 255.0f), "PDO 293 final boundary/application-convention served state");
    malformed(293, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[44] == before, "PDO 293 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(pre_heater_humidity_after), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[44] == before,
          "PDO 293 exact result/expose gating rejects stale or wrong event without publication");
  }
}
{ // PDO 294 final state, malformed retention and result gating
  const StateIdentity selector{294, true, 0, 0};
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const auto *sample = core.get_raw_state(selector);
  const bool have = sample && sample->representation == Representation::UINT8 && sample->value.raw == uint64_t(255) &&
                    sample->encoded_length == 1 && sample->identity.group == g &&
                    sample->identity.node == n && sample->origin.can_id ==
                    ((uint32_t(294) << 14) | (uint32_t(g) << 6) | uint32_t(n)) &&
                    sample->origin.extended && !sample->origin.remote_transmission_request && sample->commit_id != 0;
  check(have, "PDO 294 final boundary/application-convention sample exists with exact provenance");
  if (have) {
    const PdoStateSample snapshot = *sample;
    const uint32_t before = p4_startup_serving::raw_publishes[45];
    check(before > 0, "PDO 294 primary serving publication observed");
    check(p4_startup_serving::near(id(supply_air_humidity).get_raw_state(), 255.0f), "PDO 294 final boundary/application-convention served state");
    check(p4_startup_serving::near(id(supply_air_humidity).state, 255.0f), "PDO 294 final boundary/application-convention served state");
    malformed(294, std::vector<uint8_t>{0x11, 0x22}, g, n);
    const auto *after = core.get_raw_state(selector);
    check(after && same_sample(snapshot, *after) &&
          p4_startup_serving::raw_publishes[45] == before, "PDO 294 malformed frame retains last-good state and no republish");
    check(sample && core.sample_for_serve(selector, sample->received_ms, sample->commit_id) == sample &&
          core.sample_for_serve(selector, sample->received_ms + 1u, sample->commit_id) == nullptr &&
          core.sample_for_serve(selector, sample->received_ms, sample->commit_id + 1u) == nullptr &&
          !zehnder_comfoair_q::serve_pdo_sensor(&core, id(supply_air_humidity), selector, sample->received_ms + 1u, sample->commit_id) && p4_startup_serving::raw_publishes[45] == before,
          "PDO 294 exact result/expose gating rejects stale or wrong event without publication");
  }
}
check(bus.sent.empty() && bus.requests.empty(), "46 per-row malformed/gating serving produces no telemetry TX");
// Existing-46 wire-value sweep: exact raw store/type/bytes/identity + primary entity presentation.
{
  using namespace zehnder_comfoair_q;
  using esphome::test_canbus::check;
  auto &bus = *id(test_bus);
  auto &core = *id(comfoair);
  auto feed = [&](uint16_t endpoint, const std::vector<uint8_t> &payload, uint8_t group, uint8_t node) {
    const uint32_t can_id = (uint32_t(endpoint) << 14) | (uint32_t(group) << 6) | uint32_t(node);
    bus.receive_with_id(can_id, payload);
    return can_id;
  };
  auto check_store = [&](uint16_t endpoint, Representation type, uint64_t raw, uint8_t width,
                         const std::vector<uint8_t> &bytes, uint8_t group, uint8_t node,
                         uint32_t can_id, const char *label) {
    const auto *s = core.get_raw_state({endpoint, true, 0, 0});
    bool ok = s && s->representation == type && s->value.raw == raw && s->encoded_length == width &&
              bytes.size() == width && s->identity.group == group && s->identity.node == node &&
              s->origin.can_id == can_id && s->origin.extended &&
              !s->origin.remote_transmission_request && s->commit_id != 0;
    if (ok) for (size_t k = 0; k < width; ++k) ok = ok && s->encoded[k] == bytes[k];
    check(ok, label);
  };
  { // PDO 16 receive vectors: 3 value(s)
    { // PDO 16 boundary receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[0];
      const uint32_t cid = feed(16, std::vector<uint8_t>{0xff}, g, n);
      check_store(16, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 16 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[0] == before + 1u, "PDO 16 receive vector boundary exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 255.0f, 0.0f), "PDO 16 receive vector boundary primary sensor presentation");
      check(id(away_indicator).state == false, "PDO 16 receive vector boundary application away presentation");
    }
    { // PDO 16 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[0];
      const uint32_t cid = feed(16, std::vector<uint8_t>{0x0a}, g, n);
      check_store(16, Representation::UINT8, uint64_t(0xaULL), 1, std::vector<uint8_t>{0x0a}, g, n, cid, "PDO 16 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[0] == before + 1u, "PDO 16 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 10.0f, 0.0f), "PDO 16 receive vector normal primary sensor presentation");
      check(id(away_indicator).state == false, "PDO 16 receive vector normal application away presentation");
    }
    { // PDO 16 zero receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[0];
      const uint32_t cid = feed(16, std::vector<uint8_t>{0x00}, g, n);
      check_store(16, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 16 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[0] == before + 1u, "PDO 16 receive vector zero exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 0.0f, 0.0f), "PDO 16 receive vector zero primary sensor presentation");
      check(id(away_indicator).state == false, "PDO 16 receive vector zero application away presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 16 receive vector sweep produces no telemetry TX");
  }
  { // PDO 49 receive vectors: 3 value(s)
    { // PDO 49 boundary receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[1];
      const uint32_t cid = feed(49, std::vector<uint8_t>{0xff}, g, n);
      check_store(49, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 49 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[1] == before + 1u, "PDO 49 receive vector boundary exactly one on_pdo serving publication");
      check(id(operating_mode).state == "Auto", "PDO 49 receive vector boundary application text-map presentation");
    }
    { // PDO 49 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[1];
      const uint32_t cid = feed(49, std::vector<uint8_t>{0x05}, g, n);
      check_store(49, Representation::UINT8, uint64_t(0x5ULL), 1, std::vector<uint8_t>{0x05}, g, n, cid, "PDO 49 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[1] == before + 1u, "PDO 49 receive vector normal exactly one on_pdo serving publication");
      check(id(operating_mode).state == "Manual (permanent)", "PDO 49 receive vector normal application text-map presentation");
    }
    { // PDO 49 zero receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[1];
      const uint32_t cid = feed(49, std::vector<uint8_t>{0x00}, g, n);
      check_store(49, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 49 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[1] == before + 1u, "PDO 49 receive vector zero exactly one on_pdo serving publication");
      check(id(operating_mode).state == "0", "PDO 49 receive vector zero application text-map presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 49 receive vector sweep produces no telemetry TX");
  }
  { // PDO 54 receive vectors: 3 value(s)
    { // PDO 54 boundary receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[2];
      const uint32_t cid = feed(54, std::vector<uint8_t>{0xff}, g, n);
      check_store(54, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 54 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[2] == before + 1u, "PDO 54 receive vector boundary exactly one on_pdo serving publication");
      check(id(supply_fan_mode).state == "Balanced", "PDO 54 receive vector boundary application text-map presentation");
    }
    { // PDO 54 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[2];
      const uint32_t cid = feed(54, std::vector<uint8_t>{0x05}, g, n);
      check_store(54, Representation::UINT8, uint64_t(0x5ULL), 1, std::vector<uint8_t>{0x05}, g, n, cid, "PDO 54 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[2] == before + 1u, "PDO 54 receive vector normal exactly one on_pdo serving publication");
      check(id(supply_fan_mode).state == "5", "PDO 54 receive vector normal application text-map presentation");
    }
    { // PDO 54 zero receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[2];
      const uint32_t cid = feed(54, std::vector<uint8_t>{0x00}, g, n);
      check_store(54, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 54 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[2] == before + 1u, "PDO 54 receive vector zero exactly one on_pdo serving publication");
      check(id(supply_fan_mode).state == "0", "PDO 54 receive vector zero application text-map presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 54 receive vector sweep produces no telemetry TX");
  }
  { // PDO 55 receive vectors: 3 value(s)
    { // PDO 55 boundary receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[3];
      const uint32_t cid = feed(55, std::vector<uint8_t>{0xff}, g, n);
      check_store(55, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 55 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[3] == before + 1u, "PDO 55 receive vector boundary exactly one on_pdo serving publication");
      check(id(exhaust_fan_mode).state == "Balanced", "PDO 55 receive vector boundary application text-map presentation");
    }
    { // PDO 55 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[3];
      const uint32_t cid = feed(55, std::vector<uint8_t>{0x05}, g, n);
      check_store(55, Representation::UINT8, uint64_t(0x5ULL), 1, std::vector<uint8_t>{0x05}, g, n, cid, "PDO 55 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[3] == before + 1u, "PDO 55 receive vector normal exactly one on_pdo serving publication");
      check(id(exhaust_fan_mode).state == "5", "PDO 55 receive vector normal application text-map presentation");
    }
    { // PDO 55 zero receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[3];
      const uint32_t cid = feed(55, std::vector<uint8_t>{0x00}, g, n);
      check_store(55, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 55 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[3] == before + 1u, "PDO 55 receive vector zero exactly one on_pdo serving publication");
      check(id(exhaust_fan_mode).state == "0", "PDO 55 receive vector zero application text-map presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 55 receive vector sweep produces no telemetry TX");
  }
  { // PDO 56 receive vectors: 3 value(s)
    { // PDO 56 boundary receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[4];
      const uint32_t cid = feed(56, std::vector<uint8_t>{0xff}, g, n);
      check_store(56, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 56 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[4] == before + 1u, "PDO 56 receive vector boundary exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(manual_mode_raw).get_raw_state(), 255.0f, 0.0f), "PDO 56 receive vector boundary primary sensor presentation");
    }
    { // PDO 56 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[4];
      const uint32_t cid = feed(56, std::vector<uint8_t>{0x05}, g, n);
      check_store(56, Representation::UINT8, uint64_t(0x5ULL), 1, std::vector<uint8_t>{0x05}, g, n, cid, "PDO 56 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[4] == before + 1u, "PDO 56 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(manual_mode_raw).get_raw_state(), 5.0f, 0.0f), "PDO 56 receive vector normal primary sensor presentation");
    }
    { // PDO 56 zero receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[4];
      const uint32_t cid = feed(56, std::vector<uint8_t>{0x00}, g, n);
      check_store(56, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 56 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[4] == before + 1u, "PDO 56 receive vector zero exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(manual_mode_raw).get_raw_state(), 0.0f, 0.0f), "PDO 56 receive vector zero primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 56 receive vector sweep produces no telemetry TX");
  }
  { // PDO 65 receive vectors: 3 value(s)
    { // PDO 65 boundary receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[5];
      const uint32_t cid = feed(65, std::vector<uint8_t>{0xff}, g, n);
      check_store(65, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 65 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[5] == before + 1u, "PDO 65 receive vector boundary exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(fan_level_raw).get_raw_state(), 255.0f, 0.0f), "PDO 65 receive vector boundary primary sensor presentation");
    }
    { // PDO 65 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[5];
      const uint32_t cid = feed(65, std::vector<uint8_t>{0x0a}, g, n);
      check_store(65, Representation::UINT8, uint64_t(0xaULL), 1, std::vector<uint8_t>{0x0a}, g, n, cid, "PDO 65 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[5] == before + 1u, "PDO 65 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(fan_level_raw).get_raw_state(), 10.0f, 0.0f), "PDO 65 receive vector normal primary sensor presentation");
    }
    { // PDO 65 zero receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[5];
      const uint32_t cid = feed(65, std::vector<uint8_t>{0x00}, g, n);
      check_store(65, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 65 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[5] == before + 1u, "PDO 65 receive vector zero exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(fan_level_raw).get_raw_state(), 0.0f, 0.0f), "PDO 65 receive vector zero primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 65 receive vector sweep produces no telemetry TX");
  }
  { // PDO 66 receive vectors: 3 value(s)
    { // PDO 66 boundary receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[6];
      const uint32_t cid = feed(66, std::vector<uint8_t>{0xff}, g, n);
      check_store(66, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 66 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[6] == before + 1u, "PDO 66 receive vector boundary exactly one on_pdo serving publication");
      check(id(bypass_activation_mode).state == "255", "PDO 66 receive vector boundary application text-map presentation");
    }
    { // PDO 66 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[6];
      const uint32_t cid = feed(66, std::vector<uint8_t>{0x05}, g, n);
      check_store(66, Representation::UINT8, uint64_t(0x5ULL), 1, std::vector<uint8_t>{0x05}, g, n, cid, "PDO 66 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[6] == before + 1u, "PDO 66 receive vector normal exactly one on_pdo serving publication");
      check(id(bypass_activation_mode).state == "5", "PDO 66 receive vector normal application text-map presentation");
    }
    { // PDO 66 convention receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[6];
      const uint32_t cid = feed(66, std::vector<uint8_t>{0x00}, g, n);
      check_store(66, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 66 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[6] == before + 1u, "PDO 66 receive vector convention exactly one on_pdo serving publication");
      check(id(bypass_activation_mode).state == "Auto", "PDO 66 receive vector convention application text-map presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 66 receive vector sweep produces no telemetry TX");
  }
  { // PDO 67 receive vectors: 3 value(s)
    { // PDO 67 boundary receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[7];
      const uint32_t cid = feed(67, std::vector<uint8_t>{0xff}, g, n);
      check_store(67, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 67 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[7] == before + 1u, "PDO 67 receive vector boundary exactly one on_pdo serving publication");
      check(id(temperature_profile).state == "255", "PDO 67 receive vector boundary application text-map presentation");
    }
    { // PDO 67 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[7];
      const uint32_t cid = feed(67, std::vector<uint8_t>{0x05}, g, n);
      check_store(67, Representation::UINT8, uint64_t(0x5ULL), 1, std::vector<uint8_t>{0x05}, g, n, cid, "PDO 67 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[7] == before + 1u, "PDO 67 receive vector normal exactly one on_pdo serving publication");
      check(id(temperature_profile).state == "5", "PDO 67 receive vector normal application text-map presentation");
    }
    { // PDO 67 convention receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[7];
      const uint32_t cid = feed(67, std::vector<uint8_t>{0x00}, g, n);
      check_store(67, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 67 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[7] == before + 1u, "PDO 67 receive vector convention exactly one on_pdo serving publication");
      check(id(temperature_profile).state == "Normal", "PDO 67 receive vector convention application text-map presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 67 receive vector sweep produces no telemetry TX");
  }
  { // PDO 81 receive vectors: 4 value(s)
    { // PDO 81 boundary receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[8];
      const uint32_t cid = feed(81, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00}, g, n);
      check_store(81, Representation::UINT32, uint64_t(0x0ULL), 4, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00}, g, n, cid, "PDO 81 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[8] == before + 1u, "PDO 81 receive vector boundary exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 0.0f, 0.0f), "PDO 81 receive vector boundary primary sensor presentation");
      check(id(next_fan_change_in).state == "0s", "PDO 81 receive vector boundary application duration presentation from exact uint32");
    }
    { // PDO 81 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[8];
      const uint32_t cid = feed(81, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n);
      check_store(81, Representation::UINT32, uint64_t(0x12cULL), 4, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n, cid, "PDO 81 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[8] == before + 1u, "PDO 81 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 300.0f, 0.0f), "PDO 81 receive vector normal primary sensor presentation");
      check(id(next_fan_change_in).state == "5m0s", "PDO 81 receive vector normal application duration presentation from exact uint32");
    }
    { // PDO 81 convention receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[8];
      const uint32_t cid = feed(81, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n);
      check_store(81, Representation::UINT32, uint64_t(0xffffffffULL), 4, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n, cid, "PDO 81 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[8] == before + 1u, "PDO 81 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 4.2949673e+09f, 0.0f), "PDO 81 receive vector convention primary sensor presentation");
      check(id(next_fan_change_in).state == "n/a", "PDO 81 receive vector convention application duration presentation from exact uint32");
    }
    { // PDO 81 float32 precision boundary
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[8];
      const uint32_t cid = feed(81, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x01}, g, n);
      check_store(81, Representation::UINT32, uint64_t(0x1000001ULL), 4, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x01}, g, n, cid, "PDO 81 float32 precision boundary receive vector exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[8] == before + 1u, "PDO 81 float32 precision boundary receive vector exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 16777216.0f, 0.0f), "PDO 81 float32 precision boundary receive vector primary sensor presentation");
      check(id(next_fan_change_in).state == "194d4h20m17s", "PDO 81 float32 precision boundary receive vector application duration presentation from exact uint32");
      check(id(next_fan_change_in_raw).get_raw_state() < 16777217.0 && id(next_fan_change_in_raw).get_raw_state() == 16777216.0f,
            "PDO 81 exact uint32 retained in store while ESPHome float presentation is lossy above 2^24");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 81 receive vector sweep produces no telemetry TX");
  }
  { // PDO 82 receive vectors: 4 value(s)
    { // PDO 82 boundary receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[9];
      const uint32_t cid = feed(82, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00}, g, n);
      check_store(82, Representation::UINT32, uint64_t(0x0ULL), 4, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00}, g, n, cid, "PDO 82 receive vector boundary exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[9] == before + 1u, "PDO 82 receive vector boundary exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 0.0f, 0.0f), "PDO 82 receive vector boundary primary sensor presentation");
      check(id(next_bypass_change_in).state == "0s", "PDO 82 receive vector boundary application duration presentation from exact uint32");
    }
    { // PDO 82 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[9];
      const uint32_t cid = feed(82, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n);
      check_store(82, Representation::UINT32, uint64_t(0x12cULL), 4, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n, cid, "PDO 82 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[9] == before + 1u, "PDO 82 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 300.0f, 0.0f), "PDO 82 receive vector normal primary sensor presentation");
      check(id(next_bypass_change_in).state == "5m0s", "PDO 82 receive vector normal application duration presentation from exact uint32");
    }
    { // PDO 82 convention receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[9];
      const uint32_t cid = feed(82, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n);
      check_store(82, Representation::UINT32, uint64_t(0xffffffffULL), 4, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n, cid, "PDO 82 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[9] == before + 1u, "PDO 82 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 4.2949673e+09f, 0.0f), "PDO 82 receive vector convention primary sensor presentation");
      check(id(next_bypass_change_in).state == "n/a", "PDO 82 receive vector convention application duration presentation from exact uint32");
    }
    { // PDO 82 float32 precision boundary
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[9];
      const uint32_t cid = feed(82, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x01}, g, n);
      check_store(82, Representation::UINT32, uint64_t(0x1000001ULL), 4, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x01}, g, n, cid, "PDO 82 float32 precision boundary receive vector exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[9] == before + 1u, "PDO 82 float32 precision boundary receive vector exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 16777216.0f, 0.0f), "PDO 82 float32 precision boundary receive vector primary sensor presentation");
      check(id(next_bypass_change_in).state == "194d4h20m17s", "PDO 82 float32 precision boundary receive vector application duration presentation from exact uint32");
      check(id(next_bypass_change_in_raw).get_raw_state() < 16777217.0 && id(next_bypass_change_in_raw).get_raw_state() == 16777216.0f,
            "PDO 82 exact uint32 retained in store while ESPHome float presentation is lossy above 2^24");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 82 receive vector sweep produces no telemetry TX");
  }
  { // PDO 117 receive vectors: 3 value(s)
    { // PDO 117 maximum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[10];
      const uint32_t cid = feed(117, std::vector<uint8_t>{0xff}, g, n);
      check_store(117, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 117 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[10] == before + 1u, "PDO 117 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_duty).get_raw_state(), 255.0f, 0.0f), "PDO 117 receive vector maximum primary sensor presentation");
    }
    { // PDO 117 minimum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[10];
      const uint32_t cid = feed(117, std::vector<uint8_t>{0x00}, g, n);
      check_store(117, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 117 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[10] == before + 1u, "PDO 117 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_duty).get_raw_state(), 0.0f, 0.0f), "PDO 117 receive vector minimum primary sensor presentation");
    }
    { // PDO 117 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[10];
      const uint32_t cid = feed(117, std::vector<uint8_t>{0x1c}, g, n);
      check_store(117, Representation::UINT8, uint64_t(0x1cULL), 1, std::vector<uint8_t>{0x1c}, g, n, cid, "PDO 117 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[10] == before + 1u, "PDO 117 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_duty).get_raw_state(), 28.0f, 0.0f), "PDO 117 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 117 receive vector sweep produces no telemetry TX");
  }
  { // PDO 118 receive vectors: 3 value(s)
    { // PDO 118 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[11];
      const uint32_t cid = feed(118, std::vector<uint8_t>{0xff}, g, n);
      check_store(118, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 118 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[11] == before + 1u, "PDO 118 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_duty).get_raw_state(), 255.0f, 0.0f), "PDO 118 receive vector maximum primary sensor presentation");
    }
    { // PDO 118 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[11];
      const uint32_t cid = feed(118, std::vector<uint8_t>{0x00}, g, n);
      check_store(118, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 118 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[11] == before + 1u, "PDO 118 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_duty).get_raw_state(), 0.0f, 0.0f), "PDO 118 receive vector minimum primary sensor presentation");
    }
    { // PDO 118 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[11];
      const uint32_t cid = feed(118, std::vector<uint8_t>{0x1c}, g, n);
      check_store(118, Representation::UINT8, uint64_t(0x1cULL), 1, std::vector<uint8_t>{0x1c}, g, n, cid, "PDO 118 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[11] == before + 1u, "PDO 118 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_duty).get_raw_state(), 28.0f, 0.0f), "PDO 118 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 118 receive vector sweep produces no telemetry TX");
  }
  { // PDO 119 receive vectors: 3 value(s)
    { // PDO 119 maximum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[12];
      const uint32_t cid = feed(119, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(119, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 119 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[12] == before + 1u, "PDO 119 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_flow).get_raw_state(), 65535.0f, 0.0f), "PDO 119 receive vector maximum primary sensor presentation");
    }
    { // PDO 119 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[12];
      const uint32_t cid = feed(119, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(119, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 119 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[12] == before + 1u, "PDO 119 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_flow).get_raw_state(), 0.0f, 0.0f), "PDO 119 receive vector minimum primary sensor presentation");
    }
    { // PDO 119 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[12];
      const uint32_t cid = feed(119, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(119, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 119 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[12] == before + 1u, "PDO 119 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_flow).get_raw_state(), 1069.0f, 0.0f), "PDO 119 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 119 receive vector sweep produces no telemetry TX");
  }
  { // PDO 120 receive vectors: 3 value(s)
    { // PDO 120 maximum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[13];
      const uint32_t cid = feed(120, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(120, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 120 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[13] == before + 1u, "PDO 120 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_flow).get_raw_state(), 65535.0f, 0.0f), "PDO 120 receive vector maximum primary sensor presentation");
    }
    { // PDO 120 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[13];
      const uint32_t cid = feed(120, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(120, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 120 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[13] == before + 1u, "PDO 120 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_flow).get_raw_state(), 0.0f, 0.0f), "PDO 120 receive vector minimum primary sensor presentation");
    }
    { // PDO 120 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[13];
      const uint32_t cid = feed(120, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(120, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 120 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[13] == before + 1u, "PDO 120 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_flow).get_raw_state(), 1069.0f, 0.0f), "PDO 120 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 120 receive vector sweep produces no telemetry TX");
  }
  { // PDO 121 receive vectors: 3 value(s)
    { // PDO 121 maximum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[14];
      const uint32_t cid = feed(121, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(121, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 121 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[14] == before + 1u, "PDO 121 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_speed).get_raw_state(), 65535.0f, 0.0f), "PDO 121 receive vector maximum primary sensor presentation");
    }
    { // PDO 121 minimum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[14];
      const uint32_t cid = feed(121, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(121, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 121 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[14] == before + 1u, "PDO 121 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_speed).get_raw_state(), 0.0f, 0.0f), "PDO 121 receive vector minimum primary sensor presentation");
    }
    { // PDO 121 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[14];
      const uint32_t cid = feed(121, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(121, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 121 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[14] == before + 1u, "PDO 121 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_fan_speed).get_raw_state(), 1069.0f, 0.0f), "PDO 121 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 121 receive vector sweep produces no telemetry TX");
  }
  { // PDO 122 receive vectors: 3 value(s)
    { // PDO 122 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[15];
      const uint32_t cid = feed(122, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(122, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 122 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[15] == before + 1u, "PDO 122 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_speed).get_raw_state(), 65535.0f, 0.0f), "PDO 122 receive vector maximum primary sensor presentation");
    }
    { // PDO 122 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[15];
      const uint32_t cid = feed(122, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(122, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 122 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[15] == before + 1u, "PDO 122 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_speed).get_raw_state(), 0.0f, 0.0f), "PDO 122 receive vector minimum primary sensor presentation");
    }
    { // PDO 122 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[15];
      const uint32_t cid = feed(122, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(122, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 122 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[15] == before + 1u, "PDO 122 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_fan_speed).get_raw_state(), 1069.0f, 0.0f), "PDO 122 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 122 receive vector sweep produces no telemetry TX");
  }
  { // PDO 128 receive vectors: 3 value(s)
    { // PDO 128 maximum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[16];
      const uint32_t cid = feed(128, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(128, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 128 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[16] == before + 1u, "PDO 128 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(power).get_raw_state(), 65535.0f, 0.0f), "PDO 128 receive vector maximum primary sensor presentation");
    }
    { // PDO 128 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[16];
      const uint32_t cid = feed(128, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(128, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 128 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[16] == before + 1u, "PDO 128 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(power).get_raw_state(), 0.0f, 0.0f), "PDO 128 receive vector minimum primary sensor presentation");
    }
    { // PDO 128 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[16];
      const uint32_t cid = feed(128, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(128, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 128 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[16] == before + 1u, "PDO 128 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(power).get_raw_state(), 1069.0f, 0.0f), "PDO 128 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 128 receive vector sweep produces no telemetry TX");
  }
  { // PDO 129 receive vectors: 3 value(s)
    { // PDO 129 maximum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[17];
      const uint32_t cid = feed(129, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(129, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 129 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[17] == before + 1u, "PDO 129 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(energy_ytd).get_raw_state(), 65535.0f, 0.0f), "PDO 129 receive vector maximum primary sensor presentation");
    }
    { // PDO 129 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[17];
      const uint32_t cid = feed(129, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(129, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 129 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[17] == before + 1u, "PDO 129 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(energy_ytd).get_raw_state(), 0.0f, 0.0f), "PDO 129 receive vector minimum primary sensor presentation");
    }
    { // PDO 129 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[17];
      const uint32_t cid = feed(129, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(129, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 129 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[17] == before + 1u, "PDO 129 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(energy_ytd).get_raw_state(), 1069.0f, 0.0f), "PDO 129 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 129 receive vector sweep produces no telemetry TX");
  }
  { // PDO 130 receive vectors: 3 value(s)
    { // PDO 130 maximum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[18];
      const uint32_t cid = feed(130, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(130, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 130 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[18] == before + 1u, "PDO 130 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(energy_since_start).get_raw_state(), 65535.0f, 0.0f), "PDO 130 receive vector maximum primary sensor presentation");
    }
    { // PDO 130 minimum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[18];
      const uint32_t cid = feed(130, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(130, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 130 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[18] == before + 1u, "PDO 130 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(energy_since_start).get_raw_state(), 0.0f, 0.0f), "PDO 130 receive vector minimum primary sensor presentation");
    }
    { // PDO 130 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[18];
      const uint32_t cid = feed(130, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(130, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 130 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[18] == before + 1u, "PDO 130 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(energy_since_start).get_raw_state(), 1069.0f, 0.0f), "PDO 130 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 130 receive vector sweep produces no telemetry TX");
  }
  { // PDO 192 receive vectors: 3 value(s)
    { // PDO 192 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[19];
      const uint32_t cid = feed(192, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(192, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 192 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[19] == before + 1u, "PDO 192 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(filter_replacement_remaining_days).get_raw_state(), 65535.0f, 0.0f), "PDO 192 receive vector maximum primary sensor presentation");
    }
    { // PDO 192 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[19];
      const uint32_t cid = feed(192, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(192, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 192 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[19] == before + 1u, "PDO 192 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(filter_replacement_remaining_days).get_raw_state(), 0.0f, 0.0f), "PDO 192 receive vector minimum primary sensor presentation");
    }
    { // PDO 192 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[19];
      const uint32_t cid = feed(192, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(192, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 192 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[19] == before + 1u, "PDO 192 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(filter_replacement_remaining_days).get_raw_state(), 1069.0f, 0.0f), "PDO 192 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 192 receive vector sweep produces no telemetry TX");
  }
  { // PDO 209 receive vectors: 3 value(s)
    { // PDO 209 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[20];
      const uint32_t cid = feed(209, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(209, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 209 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[20] == before + 1u, "PDO 209 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(running_mean_outdoor_temp).get_raw_state(), -32768.0f, 0.0f), "PDO 209 receive vector minimum primary sensor presentation");
    }
    { // PDO 209 negative receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[20];
      const uint32_t cid = feed(209, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(209, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 209 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[20] == before + 1u, "PDO 209 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(running_mean_outdoor_temp).get_raw_state(), -10.0f, 0.0f), "PDO 209 receive vector negative primary sensor presentation");
    }
    { // PDO 209 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[20];
      const uint32_t cid = feed(209, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(209, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 209 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[20] == before + 1u, "PDO 209 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(running_mean_outdoor_temp).get_raw_state(), 233.0f, 0.0f), "PDO 209 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 209 receive vector sweep produces no telemetry TX");
  }
  { // PDO 210 receive vectors: 3 value(s)
    { // PDO 210 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[21];
      const uint32_t cid = feed(210, std::vector<uint8_t>{0x01}, g, n);
      check_store(210, Representation::BOOL, uint64_t(0x1ULL), 1, std::vector<uint8_t>{0x01}, g, n, cid, "PDO 210 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[21] == before + 1u, "PDO 210 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 1.0f, 0.0f), "PDO 210 receive vector normal primary sensor presentation");
      check(id(heating_season).state == true, "PDO 210 receive vector normal application binary presentation");
    }
    { // PDO 210 convention receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[21];
      const uint32_t cid = feed(210, std::vector<uint8_t>{0xff}, g, n);
      check_store(210, Representation::BOOL, uint64_t(0x1ULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 210 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[21] == before + 1u, "PDO 210 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 1.0f, 0.0f), "PDO 210 receive vector convention primary sensor presentation");
      check(id(heating_season).state == true, "PDO 210 receive vector convention application binary presentation");
    }
    { // PDO 210 zero receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[21];
      const uint32_t cid = feed(210, std::vector<uint8_t>{0x00}, g, n);
      check_store(210, Representation::BOOL, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 210 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[21] == before + 1u, "PDO 210 receive vector zero exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 0.0f, 0.0f), "PDO 210 receive vector zero primary sensor presentation");
      check(id(heating_season).state == false, "PDO 210 receive vector zero application binary presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 210 receive vector sweep produces no telemetry TX");
  }
  { // PDO 211 receive vectors: 3 value(s)
    { // PDO 211 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[22];
      const uint32_t cid = feed(211, std::vector<uint8_t>{0x01}, g, n);
      check_store(211, Representation::BOOL, uint64_t(0x1ULL), 1, std::vector<uint8_t>{0x01}, g, n, cid, "PDO 211 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[22] == before + 1u, "PDO 211 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 1.0f, 0.0f), "PDO 211 receive vector normal primary sensor presentation");
      check(id(cooling_season).state == true, "PDO 211 receive vector normal application binary presentation");
    }
    { // PDO 211 convention receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[22];
      const uint32_t cid = feed(211, std::vector<uint8_t>{0xff}, g, n);
      check_store(211, Representation::BOOL, uint64_t(0x1ULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 211 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[22] == before + 1u, "PDO 211 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 1.0f, 0.0f), "PDO 211 receive vector convention primary sensor presentation");
      check(id(cooling_season).state == true, "PDO 211 receive vector convention application binary presentation");
    }
    { // PDO 211 zero receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[22];
      const uint32_t cid = feed(211, std::vector<uint8_t>{0x00}, g, n);
      check_store(211, Representation::BOOL, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 211 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[22] == before + 1u, "PDO 211 receive vector zero exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 0.0f, 0.0f), "PDO 211 receive vector zero primary sensor presentation");
      check(id(cooling_season).state == false, "PDO 211 receive vector zero application binary presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 211 receive vector sweep produces no telemetry TX");
  }
  { // PDO 212 receive vectors: 3 value(s)
    { // PDO 212 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[23];
      const uint32_t cid = feed(212, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(212, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 212 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[23] == before + 1u, "PDO 212 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(profile_target_temp).get_raw_state(), -32768.0f, 0.0f), "PDO 212 receive vector minimum primary sensor presentation");
    }
    { // PDO 212 negative receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[23];
      const uint32_t cid = feed(212, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(212, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 212 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[23] == before + 1u, "PDO 212 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(profile_target_temp).get_raw_state(), -10.0f, 0.0f), "PDO 212 receive vector negative primary sensor presentation");
    }
    { // PDO 212 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[23];
      const uint32_t cid = feed(212, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(212, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 212 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[23] == before + 1u, "PDO 212 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(profile_target_temp).get_raw_state(), 233.0f, 0.0f), "PDO 212 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 212 receive vector sweep produces no telemetry TX");
  }
  { // PDO 213 receive vectors: 3 value(s)
    { // PDO 213 maximum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[24];
      const uint32_t cid = feed(213, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(213, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 213 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[24] == before + 1u, "PDO 213 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_actual).get_raw_state(), 65535.0f, 0.0f), "PDO 213 receive vector maximum primary sensor presentation");
    }
    { // PDO 213 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[24];
      const uint32_t cid = feed(213, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(213, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 213 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[24] == before + 1u, "PDO 213 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_actual).get_raw_state(), 0.0f, 0.0f), "PDO 213 receive vector minimum primary sensor presentation");
    }
    { // PDO 213 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[24];
      const uint32_t cid = feed(213, std::vector<uint8_t>{0xdc, 0x05}, g, n);
      check_store(213, Representation::UINT16, uint64_t(0x5dcULL), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid, "PDO 213 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[24] == before + 1u, "PDO 213 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_actual).get_raw_state(), 1500.0f, 0.0f), "PDO 213 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 213 receive vector sweep produces no telemetry TX");
  }
  { // PDO 214 receive vectors: 3 value(s)
    { // PDO 214 maximum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[25];
      const uint32_t cid = feed(214, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(214, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 214 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[25] == before + 1u, "PDO 214 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_ytd).get_raw_state(), 65535.0f, 0.0f), "PDO 214 receive vector maximum primary sensor presentation");
    }
    { // PDO 214 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[25];
      const uint32_t cid = feed(214, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(214, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 214 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[25] == before + 1u, "PDO 214 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_ytd).get_raw_state(), 0.0f, 0.0f), "PDO 214 receive vector minimum primary sensor presentation");
    }
    { // PDO 214 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[25];
      const uint32_t cid = feed(214, std::vector<uint8_t>{0xdc, 0x05}, g, n);
      check_store(214, Representation::UINT16, uint64_t(0x5dcULL), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid, "PDO 214 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[25] == before + 1u, "PDO 214 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_ytd).get_raw_state(), 1500.0f, 0.0f), "PDO 214 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 214 receive vector sweep produces no telemetry TX");
  }
  { // PDO 215 receive vectors: 3 value(s)
    { // PDO 215 maximum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[26];
      const uint32_t cid = feed(215, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(215, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 215 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[26] == before + 1u, "PDO 215 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_total).get_raw_state(), 65535.0f, 0.0f), "PDO 215 receive vector maximum primary sensor presentation");
    }
    { // PDO 215 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[26];
      const uint32_t cid = feed(215, std::vector<uint8_t>{0xf4, 0x01}, g, n);
      check_store(215, Representation::UINT16, uint64_t(0x1f4ULL), 2, std::vector<uint8_t>{0xf4, 0x01}, g, n, cid, "PDO 215 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[26] == before + 1u, "PDO 215 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_total).get_raw_state(), 500.0f, 0.0f), "PDO 215 receive vector normal primary sensor presentation");
    }
    { // PDO 215 convention receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[26];
      const uint32_t cid = feed(215, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(215, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 215 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[26] == before + 1u, "PDO 215 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_heating_total).get_raw_state(), 0.0f, 0.0f), "PDO 215 receive vector convention primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 215 receive vector sweep produces no telemetry TX");
  }
  { // PDO 216 receive vectors: 3 value(s)
    { // PDO 216 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[27];
      const uint32_t cid = feed(216, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(216, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 216 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[27] == before + 1u, "PDO 216 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_actual).get_raw_state(), 65535.0f, 0.0f), "PDO 216 receive vector maximum primary sensor presentation");
    }
    { // PDO 216 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[27];
      const uint32_t cid = feed(216, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(216, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 216 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[27] == before + 1u, "PDO 216 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_actual).get_raw_state(), 0.0f, 0.0f), "PDO 216 receive vector minimum primary sensor presentation");
    }
    { // PDO 216 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[27];
      const uint32_t cid = feed(216, std::vector<uint8_t>{0xdc, 0x05}, g, n);
      check_store(216, Representation::UINT16, uint64_t(0x5dcULL), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid, "PDO 216 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[27] == before + 1u, "PDO 216 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_actual).get_raw_state(), 1500.0f, 0.0f), "PDO 216 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 216 receive vector sweep produces no telemetry TX");
  }
  { // PDO 217 receive vectors: 3 value(s)
    { // PDO 217 maximum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[28];
      const uint32_t cid = feed(217, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(217, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 217 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[28] == before + 1u, "PDO 217 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_ytd).get_raw_state(), 65535.0f, 0.0f), "PDO 217 receive vector maximum primary sensor presentation");
    }
    { // PDO 217 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[28];
      const uint32_t cid = feed(217, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(217, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 217 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[28] == before + 1u, "PDO 217 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_ytd).get_raw_state(), 0.0f, 0.0f), "PDO 217 receive vector minimum primary sensor presentation");
    }
    { // PDO 217 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[28];
      const uint32_t cid = feed(217, std::vector<uint8_t>{0xdc, 0x05}, g, n);
      check_store(217, Representation::UINT16, uint64_t(0x5dcULL), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid, "PDO 217 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[28] == before + 1u, "PDO 217 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_ytd).get_raw_state(), 1500.0f, 0.0f), "PDO 217 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 217 receive vector sweep produces no telemetry TX");
  }
  { // PDO 218 receive vectors: 3 value(s)
    { // PDO 218 maximum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[29];
      const uint32_t cid = feed(218, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(218, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 218 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[29] == before + 1u, "PDO 218 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_total).get_raw_state(), 65535.0f, 0.0f), "PDO 218 receive vector maximum primary sensor presentation");
    }
    { // PDO 218 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[29];
      const uint32_t cid = feed(218, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(218, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 218 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[29] == before + 1u, "PDO 218 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_total).get_raw_state(), 0.0f, 0.0f), "PDO 218 receive vector minimum primary sensor presentation");
    }
    { // PDO 218 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[29];
      const uint32_t cid = feed(218, std::vector<uint8_t>{0xdc, 0x05}, g, n);
      check_store(218, Representation::UINT16, uint64_t(0x5dcULL), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid, "PDO 218 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[29] == before + 1u, "PDO 218 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(avoided_cooling_total).get_raw_state(), 1500.0f, 0.0f), "PDO 218 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 218 receive vector sweep produces no telemetry TX");
  }
  { // PDO 220 receive vectors: 3 value(s)
    { // PDO 220 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[30];
      const uint32_t cid = feed(220, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(220, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 220 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[30] == before + 1u, "PDO 220 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_temp_before).get_raw_state(), -32768.0f, 0.0f), "PDO 220 receive vector minimum primary sensor presentation");
    }
    { // PDO 220 negative receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[30];
      const uint32_t cid = feed(220, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(220, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 220 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[30] == before + 1u, "PDO 220 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_temp_before).get_raw_state(), -10.0f, 0.0f), "PDO 220 receive vector negative primary sensor presentation");
    }
    { // PDO 220 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[30];
      const uint32_t cid = feed(220, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(220, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 220 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[30] == before + 1u, "PDO 220 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_temp_before).get_raw_state(), 233.0f, 0.0f), "PDO 220 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 220 receive vector sweep produces no telemetry TX");
  }
  { // PDO 221 receive vectors: 3 value(s)
    { // PDO 221 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[31];
      const uint32_t cid = feed(221, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(221, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 221 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[31] == before + 1u, "PDO 221 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(post_heater_temp_after).get_raw_state(), -32768.0f, 0.0f), "PDO 221 receive vector minimum primary sensor presentation");
    }
    { // PDO 221 negative receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[31];
      const uint32_t cid = feed(221, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(221, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 221 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[31] == before + 1u, "PDO 221 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(post_heater_temp_after).get_raw_state(), -10.0f, 0.0f), "PDO 221 receive vector negative primary sensor presentation");
    }
    { // PDO 221 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[31];
      const uint32_t cid = feed(221, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(221, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 221 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[31] == before + 1u, "PDO 221 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(post_heater_temp_after).get_raw_state(), 233.0f, 0.0f), "PDO 221 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 221 receive vector sweep produces no telemetry TX");
  }
  { // PDO 225 receive vectors: 3 value(s)
    { // PDO 225 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[32];
      const uint32_t cid = feed(225, std::vector<uint8_t>{0x01}, g, n);
      check_store(225, Representation::UINT8, uint64_t(0x1ULL), 1, std::vector<uint8_t>{0x01}, g, n, cid, "PDO 225 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[32] == before + 1u, "PDO 225 receive vector normal exactly one on_pdo serving publication");
      check(id(ventilation_mode).state == "Active", "PDO 225 receive vector normal application text-map presentation");
    }
    { // PDO 225 two receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[32];
      const uint32_t cid = feed(225, std::vector<uint8_t>{0x02}, g, n);
      check_store(225, Representation::UINT8, uint64_t(0x2ULL), 1, std::vector<uint8_t>{0x02}, g, n, cid, "PDO 225 receive vector two exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[32] == before + 1u, "PDO 225 receive vector two exactly one on_pdo serving publication");
      check(id(ventilation_mode).state == "Overruling", "PDO 225 receive vector two application text-map presentation");
    }
    { // PDO 225 zero receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[32];
      const uint32_t cid = feed(225, std::vector<uint8_t>{0x00}, g, n);
      check_store(225, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 225 receive vector zero exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[32] == before + 1u, "PDO 225 receive vector zero exactly one on_pdo serving publication");
      check(id(ventilation_mode).state == "Disabled", "PDO 225 receive vector zero application text-map presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 225 receive vector sweep produces no telemetry TX");
  }
  { // PDO 226 receive vectors: 3 value(s)
    { // PDO 226 maximum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[33];
      const uint32_t cid = feed(226, std::vector<uint8_t>{0xff, 0xff}, g, n);
      check_store(226, Representation::UINT16, uint64_t(0xffffULL), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 226 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[33] == before + 1u, "PDO 226 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(modulated_fan_speed).get_raw_state(), 65535.0f, 0.0f), "PDO 226 receive vector maximum primary sensor presentation");
    }
    { // PDO 226 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[33];
      const uint32_t cid = feed(226, std::vector<uint8_t>{0x00, 0x00}, g, n);
      check_store(226, Representation::UINT16, uint64_t(0x0ULL), 2, std::vector<uint8_t>{0x00, 0x00}, g, n, cid, "PDO 226 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[33] == before + 1u, "PDO 226 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(modulated_fan_speed).get_raw_state(), 0.0f, 0.0f), "PDO 226 receive vector minimum primary sensor presentation");
    }
    { // PDO 226 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[33];
      const uint32_t cid = feed(226, std::vector<uint8_t>{0x2d, 0x04}, g, n);
      check_store(226, Representation::UINT16, uint64_t(0x42dULL), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid, "PDO 226 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[33] == before + 1u, "PDO 226 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(modulated_fan_speed).get_raw_state(), 1069.0f, 0.0f), "PDO 226 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 226 receive vector sweep produces no telemetry TX");
  }
  { // PDO 227 receive vectors: 3 value(s)
    { // PDO 227 maximum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[34];
      const uint32_t cid = feed(227, std::vector<uint8_t>{0xff}, g, n);
      check_store(227, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 227 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[34] == before + 1u, "PDO 227 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(bypass_state).get_raw_state(), 255.0f, 0.0f), "PDO 227 receive vector maximum primary sensor presentation");
    }
    { // PDO 227 minimum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[34];
      const uint32_t cid = feed(227, std::vector<uint8_t>{0x00}, g, n);
      check_store(227, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 227 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[34] == before + 1u, "PDO 227 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(bypass_state).get_raw_state(), 0.0f, 0.0f), "PDO 227 receive vector minimum primary sensor presentation");
    }
    { // PDO 227 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[34];
      const uint32_t cid = feed(227, std::vector<uint8_t>{0x1c}, g, n);
      check_store(227, Representation::UINT8, uint64_t(0x1cULL), 1, std::vector<uint8_t>{0x1c}, g, n, cid, "PDO 227 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[34] == before + 1u, "PDO 227 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(bypass_state).get_raw_state(), 28.0f, 0.0f), "PDO 227 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 227 receive vector sweep produces no telemetry TX");
  }
  { // PDO 230 receive vectors: 5 value(s)
    { // PDO 230 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[35];
      const uint32_t cid = feed(230, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, g, n);
      check_store(230, Representation::UINT64, uint64_t(0xffffffffffffffffULL), 8, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, g, n, cid, "PDO 230 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[35] == before + 1u, "PDO 230 receive vector maximum exactly one on_pdo serving publication");
      check(id(airflow_constraints).state == "0xffffffffffffffff: Resistance, PreheaterNegative, NoiseGuard, ResistanceGuard, FrostProtection, Bypass, AnalogInput1, AnalogInput2, AnalogInput3, AnalogInput4, Hood, AnalogPreset, ComfoCool, PreheaterPositive, RFSensorFlowPreset, RFSensorFlowProportional, TemperatureComfort, HumidityComfort, HumidityProtection, CO2ZoneX1, CO2ZoneX2, CO2ZoneX3, CO2ZoneX4, CO2ZoneX5, CO2ZoneX6, CO2ZoneX7, CO2ZoneX8, Unknown(bit 0), Unknown(bit 1), Unknown(bit 11), Unknown(bit 17), Unknown(bit 20), Unknown(bit 21), Unknown(bit 28), Unknown(bit 29), Unknown(bit 30), Unknown(bit 31), Unknown(bit 32), Unknown(bit 33), Unknown(bit 34), Unknown(bit 35), Unknown(bit 36), Unknown(bit 37), Unknown(bit 38), Unknown(bit 39), Unknown(bit 40), Unknown(bit 41), Unknown(bit 42), Unknown(bit 43), Unknown(bit 44), Unknown(bit 46), Unknown(bit 55), Unknown(bit 56), Unknown(bit 57), Unknown(bit 58), Unknown(bit 59), Unknown(bit 60), Unknown(bit 61), Unknown(bit 62), Unknown(bit 63)", "PDO 230 receive vector maximum exact hex + application bit-label presentation");
    }
    { // PDO 230 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[35];
      const uint32_t cid = feed(230, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n);
      check_store(230, Representation::UINT64, uint64_t(0x0ULL), 8, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n, cid, "PDO 230 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[35] == before + 1u, "PDO 230 receive vector minimum exactly one on_pdo serving publication");
      check(id(airflow_constraints).state == "0x0000000000000000: unavailable", "PDO 230 receive vector minimum exact hex + application bit-label presentation");
    }
    { // PDO 230 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[35];
      const uint32_t cid = feed(230, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n);
      check_store(230, Representation::UINT64, uint64_t(0x1ULL), 8, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n, cid, "PDO 230 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[35] == before + 1u, "PDO 230 receive vector normal exactly one on_pdo serving publication");
      check(id(airflow_constraints).state == "0x0000000000000001: unavailable", "PDO 230 receive vector normal exact hex + application bit-label presentation");
    }
    { // PDO 230 bit 45 plus-one path
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[35];
      const uint32_t cid = feed(230, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00}, g, n);
      check_store(230, Representation::UINT64, uint64_t(0x200000000000ULL), 8, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00}, g, n, cid, "PDO 230 bit 45 plus-one receive vector exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[35] == before + 1u, "PDO 230 bit 45 plus-one receive vector exactly one on_pdo serving publication");
      check(id(airflow_constraints).state == "0x0000200000000000: None", "PDO 230 bit 45 plus-one receive vector exact hex + application bit-label presentation");
    }
    { // PDO 230 bit 45/46 minus-one path
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[35];
      const uint32_t cid = feed(230, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00}, g, n);
      check_store(230, Representation::UINT64, uint64_t(0x600000000000ULL), 8, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00}, g, n, cid, "PDO 230 bit 45/46 minus-one receive vector exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[35] == before + 1u, "PDO 230 bit 45/46 minus-one receive vector exactly one on_pdo serving publication");
      check(id(airflow_constraints).state == "0x0000600000000000: Unknown(bit 46)", "PDO 230 bit 45/46 minus-one receive vector exact hex + application bit-label presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 230 receive vector sweep produces no telemetry TX");
  }
  { // PDO 274 receive vectors: 3 value(s)
    { // PDO 274 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[36];
      const uint32_t cid = feed(274, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(274, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 274 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[36] == before + 1u, "PDO 274 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(extract_air_temp).get_raw_state(), -32768.0f, 0.0f), "PDO 274 receive vector minimum primary sensor presentation");
    }
    { // PDO 274 negative receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[36];
      const uint32_t cid = feed(274, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(274, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 274 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[36] == before + 1u, "PDO 274 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(extract_air_temp).get_raw_state(), -10.0f, 0.0f), "PDO 274 receive vector negative primary sensor presentation");
    }
    { // PDO 274 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[36];
      const uint32_t cid = feed(274, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(274, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 274 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[36] == before + 1u, "PDO 274 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(extract_air_temp).get_raw_state(), 233.0f, 0.0f), "PDO 274 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 274 receive vector sweep produces no telemetry TX");
  }
  { // PDO 275 receive vectors: 3 value(s)
    { // PDO 275 minimum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[37];
      const uint32_t cid = feed(275, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(275, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 275 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[37] == before + 1u, "PDO 275 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_air_temp).get_raw_state(), -32768.0f, 0.0f), "PDO 275 receive vector minimum primary sensor presentation");
    }
    { // PDO 275 negative receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[37];
      const uint32_t cid = feed(275, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(275, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 275 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[37] == before + 1u, "PDO 275 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_air_temp).get_raw_state(), -10.0f, 0.0f), "PDO 275 receive vector negative primary sensor presentation");
    }
    { // PDO 275 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[37];
      const uint32_t cid = feed(275, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(275, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 275 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[37] == before + 1u, "PDO 275 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_air_temp).get_raw_state(), 233.0f, 0.0f), "PDO 275 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 275 receive vector sweep produces no telemetry TX");
  }
  { // PDO 276 receive vectors: 3 value(s)
    { // PDO 276 minimum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[38];
      const uint32_t cid = feed(276, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(276, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 276 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[38] == before + 1u, "PDO 276 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(outdoor_air_temp).get_raw_state(), -32768.0f, 0.0f), "PDO 276 receive vector minimum primary sensor presentation");
    }
    { // PDO 276 negative receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[38];
      const uint32_t cid = feed(276, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(276, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 276 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[38] == before + 1u, "PDO 276 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(outdoor_air_temp).get_raw_state(), -10.0f, 0.0f), "PDO 276 receive vector negative primary sensor presentation");
    }
    { // PDO 276 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[38];
      const uint32_t cid = feed(276, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(276, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 276 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[38] == before + 1u, "PDO 276 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(outdoor_air_temp).get_raw_state(), 233.0f, 0.0f), "PDO 276 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 276 receive vector sweep produces no telemetry TX");
  }
  { // PDO 277 receive vectors: 3 value(s)
    { // PDO 277 minimum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[39];
      const uint32_t cid = feed(277, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(277, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 277 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[39] == before + 1u, "PDO 277 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_temp_after).get_raw_state(), -32768.0f, 0.0f), "PDO 277 receive vector minimum primary sensor presentation");
    }
    { // PDO 277 negative receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[39];
      const uint32_t cid = feed(277, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(277, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 277 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[39] == before + 1u, "PDO 277 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_temp_after).get_raw_state(), -10.0f, 0.0f), "PDO 277 receive vector negative primary sensor presentation");
    }
    { // PDO 277 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[39];
      const uint32_t cid = feed(277, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(277, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 277 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[39] == before + 1u, "PDO 277 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_temp_after).get_raw_state(), 233.0f, 0.0f), "PDO 277 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 277 receive vector sweep produces no telemetry TX");
  }
  { // PDO 278 receive vectors: 3 value(s)
    { // PDO 278 minimum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[40];
      const uint32_t cid = feed(278, std::vector<uint8_t>{0x00, 0x80}, g, n);
      check_store(278, Representation::INT16, uint64_t(int64_t(-32768)), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 278 receive vector minimum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[40] == before + 1u, "PDO 278 receive vector minimum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_air_temp).get_raw_state(), -32768.0f, 0.0f), "PDO 278 receive vector minimum primary sensor presentation");
    }
    { // PDO 278 negative receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[40];
      const uint32_t cid = feed(278, std::vector<uint8_t>{0xf6, 0xff}, g, n);
      check_store(278, Representation::INT16, uint64_t(int64_t(-10)), 2, std::vector<uint8_t>{0xf6, 0xff}, g, n, cid, "PDO 278 receive vector negative exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[40] == before + 1u, "PDO 278 receive vector negative exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_air_temp).get_raw_state(), -10.0f, 0.0f), "PDO 278 receive vector negative primary sensor presentation");
    }
    { // PDO 278 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[40];
      const uint32_t cid = feed(278, std::vector<uint8_t>{0xe9, 0x00}, g, n);
      check_store(278, Representation::INT16, uint64_t(0xe9ULL), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid, "PDO 278 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[40] == before + 1u, "PDO 278 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_air_temp).get_raw_state(), 233.0f, 0.0f), "PDO 278 receive vector normal primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 278 receive vector sweep produces no telemetry TX");
  }
  { // PDO 290 receive vectors: 3 value(s)
    { // PDO 290 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[41];
      const uint32_t cid = feed(290, std::vector<uint8_t>{0xff}, g, n);
      check_store(290, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 290 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[41] == before + 1u, "PDO 290 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(extract_air_humidity).get_raw_state(), 255.0f, 0.0f), "PDO 290 receive vector maximum primary sensor presentation");
    }
    { // PDO 290 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[41];
      const uint32_t cid = feed(290, std::vector<uint8_t>{0x31}, g, n);
      check_store(290, Representation::UINT8, uint64_t(0x31ULL), 1, std::vector<uint8_t>{0x31}, g, n, cid, "PDO 290 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[41] == before + 1u, "PDO 290 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(extract_air_humidity).get_raw_state(), 49.0f, 0.0f), "PDO 290 receive vector normal primary sensor presentation");
    }
    { // PDO 290 convention receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[41];
      const uint32_t cid = feed(290, std::vector<uint8_t>{0x00}, g, n);
      check_store(290, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 290 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[41] == before + 1u, "PDO 290 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(extract_air_humidity).get_raw_state(), 0.0f, 0.0f), "PDO 290 receive vector convention primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 290 receive vector sweep produces no telemetry TX");
  }
  { // PDO 291 receive vectors: 3 value(s)
    { // PDO 291 maximum receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[42];
      const uint32_t cid = feed(291, std::vector<uint8_t>{0xff}, g, n);
      check_store(291, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 291 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[42] == before + 1u, "PDO 291 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_air_humidity).get_raw_state(), 255.0f, 0.0f), "PDO 291 receive vector maximum primary sensor presentation");
    }
    { // PDO 291 normal receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[42];
      const uint32_t cid = feed(291, std::vector<uint8_t>{0x31}, g, n);
      check_store(291, Representation::UINT8, uint64_t(0x31ULL), 1, std::vector<uint8_t>{0x31}, g, n, cid, "PDO 291 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[42] == before + 1u, "PDO 291 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_air_humidity).get_raw_state(), 49.0f, 0.0f), "PDO 291 receive vector normal primary sensor presentation");
    }
    { // PDO 291 convention receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[42];
      const uint32_t cid = feed(291, std::vector<uint8_t>{0x00}, g, n);
      check_store(291, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 291 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[42] == before + 1u, "PDO 291 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(exhaust_air_humidity).get_raw_state(), 0.0f, 0.0f), "PDO 291 receive vector convention primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 291 receive vector sweep produces no telemetry TX");
  }
  { // PDO 292 receive vectors: 3 value(s)
    { // PDO 292 maximum receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[43];
      const uint32_t cid = feed(292, std::vector<uint8_t>{0xff}, g, n);
      check_store(292, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 292 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[43] == before + 1u, "PDO 292 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(outdoor_air_humidity).get_raw_state(), 255.0f, 0.0f), "PDO 292 receive vector maximum primary sensor presentation");
    }
    { // PDO 292 normal receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[43];
      const uint32_t cid = feed(292, std::vector<uint8_t>{0x31}, g, n);
      check_store(292, Representation::UINT8, uint64_t(0x31ULL), 1, std::vector<uint8_t>{0x31}, g, n, cid, "PDO 292 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[43] == before + 1u, "PDO 292 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(outdoor_air_humidity).get_raw_state(), 49.0f, 0.0f), "PDO 292 receive vector normal primary sensor presentation");
    }
    { // PDO 292 convention receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[43];
      const uint32_t cid = feed(292, std::vector<uint8_t>{0x00}, g, n);
      check_store(292, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 292 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[43] == before + 1u, "PDO 292 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(outdoor_air_humidity).get_raw_state(), 0.0f, 0.0f), "PDO 292 receive vector convention primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 292 receive vector sweep produces no telemetry TX");
  }
  { // PDO 293 receive vectors: 3 value(s)
    { // PDO 293 maximum receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[44];
      const uint32_t cid = feed(293, std::vector<uint8_t>{0xff}, g, n);
      check_store(293, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 293 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[44] == before + 1u, "PDO 293 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_humidity_after).get_raw_state(), 255.0f, 0.0f), "PDO 293 receive vector maximum primary sensor presentation");
    }
    { // PDO 293 normal receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[44];
      const uint32_t cid = feed(293, std::vector<uint8_t>{0x31}, g, n);
      check_store(293, Representation::UINT8, uint64_t(0x31ULL), 1, std::vector<uint8_t>{0x31}, g, n, cid, "PDO 293 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[44] == before + 1u, "PDO 293 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_humidity_after).get_raw_state(), 49.0f, 0.0f), "PDO 293 receive vector normal primary sensor presentation");
    }
    { // PDO 293 convention receive vector
      const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
      const uint32_t before = p4_startup_serving::raw_publishes[44];
      const uint32_t cid = feed(293, std::vector<uint8_t>{0x00}, g, n);
      check_store(293, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 293 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[44] == before + 1u, "PDO 293 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(pre_heater_humidity_after).get_raw_state(), 0.0f, 0.0f), "PDO 293 receive vector convention primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 293 receive vector sweep produces no telemetry TX");
  }
  { // PDO 294 receive vectors: 3 value(s)
    { // PDO 294 maximum receive vector
      const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
      const uint32_t before = p4_startup_serving::raw_publishes[45];
      const uint32_t cid = feed(294, std::vector<uint8_t>{0xff}, g, n);
      check_store(294, Representation::UINT8, uint64_t(0xffULL), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 294 receive vector maximum exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[45] == before + 1u, "PDO 294 receive vector maximum exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_air_humidity).get_raw_state(), 255.0f, 0.0f), "PDO 294 receive vector maximum primary sensor presentation");
    }
    { // PDO 294 normal receive vector
      const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
      const uint32_t before = p4_startup_serving::raw_publishes[45];
      const uint32_t cid = feed(294, std::vector<uint8_t>{0x31}, g, n);
      check_store(294, Representation::UINT8, uint64_t(0x31ULL), 1, std::vector<uint8_t>{0x31}, g, n, cid, "PDO 294 receive vector normal exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[45] == before + 1u, "PDO 294 receive vector normal exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_air_humidity).get_raw_state(), 49.0f, 0.0f), "PDO 294 receive vector normal primary sensor presentation");
    }
    { // PDO 294 convention receive vector
      const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
      const uint32_t before = p4_startup_serving::raw_publishes[45];
      const uint32_t cid = feed(294, std::vector<uint8_t>{0x00}, g, n);
      check_store(294, Representation::UINT8, uint64_t(0x0ULL), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 294 receive vector convention exact raw/store/provenance");
      check(p4_startup_serving::raw_publishes[45] == before + 1u, "PDO 294 receive vector convention exactly one on_pdo serving publication");
      check(p4_startup_serving::near(id(supply_air_humidity).get_raw_state(), 0.0f, 0.0f), "PDO 294 receive vector convention primary sensor presentation");
    }
    check(bus.sent.empty() && bus.requests.empty(), "PDO 294 receive vector sweep produces no telemetry TX");
  }
  check(bus.sent.empty() && bus.requests.empty(), "46-row receive vector sweep produces no telemetry TX");
}
