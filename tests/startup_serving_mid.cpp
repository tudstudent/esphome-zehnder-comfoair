// Existing-46 per-row production serving proof, phase B: first filtered outputs + boundary/application-convention sends.
// These boundary/application-convention vectors (for example 0xffffffff, 0xff, 0x00 and -32768/"n/a" presentation)
// are application presentation/boundary conventions, NOT proven device sentinels or physical units.
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto &core = *id(comfoair);
check(p4_startup_serving::near(id(next_fan_change_in_raw).state, 300.0f), "PDO 81 first filtered serving output");
check(p4_startup_serving::near(id(next_bypass_change_in_raw).state, 300.0f), "PDO 82 first filtered serving output");
check(p4_startup_serving::near(id(exhaust_fan_duty).state, 28.0f), "PDO 117 first filtered serving output");
check(p4_startup_serving::near(id(supply_fan_duty).state, 28.0f), "PDO 118 first filtered serving output");
check(p4_startup_serving::near(id(exhaust_fan_flow).state, 1069.0f), "PDO 119 first filtered serving output");
check(p4_startup_serving::near(id(supply_fan_flow).state, 1069.0f), "PDO 120 first filtered serving output");
check(p4_startup_serving::near(id(exhaust_fan_speed).state, 1070.0f), "PDO 121 first filtered serving output");
check(p4_startup_serving::near(id(supply_fan_speed).state, 1070.0f), "PDO 122 first filtered serving output");
check(p4_startup_serving::near(id(power).state, 1069.0f), "PDO 128 first filtered serving output");
check(p4_startup_serving::near(id(avoided_heating_actual).state, 1.5f, 0.02f), "PDO 213 first filtered serving output");
check(p4_startup_serving::near(id(avoided_cooling_actual).state, 1.5f, 0.02f), "PDO 216 first filtered serving output");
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
{ // PDO 16 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[0];
  const uint32_t cid = feed(16, std::vector<uint8_t>{0xff}, g, n);
  check_store(16, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 16 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[0] == before + 1u, "PDO 16 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 255.0f), "PDO 16 boundary/application-convention immediate served entity/raw");
  check(!id(away_indicator).state, "PDO 16 boundary/application-convention immediate served entity/raw");
}
{ // PDO 49 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[1];
  const uint32_t cid = feed(49, std::vector<uint8_t>{0xff}, g, n);
  check_store(49, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 49 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[1] == before + 1u, "PDO 49 boundary/application-convention single on_pdo serving publication");
  check(id(operating_mode).state == "Auto", "PDO 49 boundary/application-convention immediate served entity/raw");
}
{ // PDO 54 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[2];
  const uint32_t cid = feed(54, std::vector<uint8_t>{0xff}, g, n);
  check_store(54, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 54 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[2] == before + 1u, "PDO 54 boundary/application-convention single on_pdo serving publication");
  check(id(supply_fan_mode).state == "Balanced", "PDO 54 boundary/application-convention immediate served entity/raw");
}
{ // PDO 55 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[3];
  const uint32_t cid = feed(55, std::vector<uint8_t>{0xff}, g, n);
  check_store(55, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 55 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[3] == before + 1u, "PDO 55 boundary/application-convention single on_pdo serving publication");
  check(id(exhaust_fan_mode).state == "Balanced", "PDO 55 boundary/application-convention immediate served entity/raw");
}
{ // PDO 56 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[4];
  const uint32_t cid = feed(56, std::vector<uint8_t>{0xff}, g, n);
  check_store(56, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 56 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[4] == before + 1u, "PDO 56 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(manual_mode_raw).get_raw_state(), 255.0f), "PDO 56 boundary/application-convention immediate served entity/raw");
}
{ // PDO 65 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[5];
  const uint32_t cid = feed(65, std::vector<uint8_t>{0x03}, g, n);
  check_store(65, Representation::UINT8, uint64_t(3), 1, std::vector<uint8_t>{0x03}, g, n, cid, "PDO 65 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[5] == before + 1u, "PDO 65 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(fan_level_raw).get_raw_state(), 3.0f), "PDO 65 boundary/application-convention immediate served entity/raw");
  check(id(fan_level).state == "High", "PDO 65 boundary/application-convention immediate served entity/raw");
}
{ // PDO 66 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[6];
  const uint32_t cid = feed(66, std::vector<uint8_t>{0xff}, g, n);
  check_store(66, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 66 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[6] == before + 1u, "PDO 66 boundary/application-convention single on_pdo serving publication");
  check(id(bypass_activation_mode).state == "255", "PDO 66 boundary/application-convention immediate served entity/raw");
}
{ // PDO 67 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[7];
  const uint32_t cid = feed(67, std::vector<uint8_t>{0xff}, g, n);
  check_store(67, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 67 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[7] == before + 1u, "PDO 67 boundary/application-convention single on_pdo serving publication");
  check(id(temperature_profile).state == "255", "PDO 67 boundary/application-convention immediate served entity/raw");
}
{ // PDO 81 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[8];
  const uint32_t cid = feed(81, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n);
  check_store(81, Representation::UINT32, uint64_t(4294967295), 4, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n, cid, "PDO 81 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[8] == before + 1u, "PDO 81 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 4294967296.0f, 0.5f), "PDO 81 boundary/application-convention immediate served entity/raw");
  check(id(next_fan_change_in).state == "n/a", "PDO 81 boundary/application-convention immediate served entity/raw");
}
{ // PDO 82 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[9];
  const uint32_t cid = feed(82, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n);
  check_store(82, Representation::UINT32, uint64_t(4294967295), 4, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff}, g, n, cid, "PDO 82 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[9] == before + 1u, "PDO 82 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 4294967296.0f, 0.5f), "PDO 82 boundary/application-convention immediate served entity/raw");
  check(id(next_bypass_change_in).state == "n/a", "PDO 82 boundary/application-convention immediate served entity/raw");
}
{ // PDO 117 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[10];
  const uint32_t cid = feed(117, std::vector<uint8_t>{0xff}, g, n);
  check_store(117, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 117 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[10] == before + 1u, "PDO 117 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_fan_duty).get_raw_state(), 255.0f), "PDO 117 boundary/application-convention immediate served entity/raw");
}
{ // PDO 118 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[11];
  const uint32_t cid = feed(118, std::vector<uint8_t>{0xff}, g, n);
  check_store(118, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 118 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[11] == before + 1u, "PDO 118 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_fan_duty).get_raw_state(), 255.0f), "PDO 118 boundary/application-convention immediate served entity/raw");
}
{ // PDO 119 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[12];
  const uint32_t cid = feed(119, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(119, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 119 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[12] == before + 1u, "PDO 119 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_fan_flow).get_raw_state(), 65535.0f), "PDO 119 boundary/application-convention immediate served entity/raw");
}
{ // PDO 120 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[13];
  const uint32_t cid = feed(120, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(120, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 120 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[13] == before + 1u, "PDO 120 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_fan_flow).get_raw_state(), 65535.0f), "PDO 120 boundary/application-convention immediate served entity/raw");
}
{ // PDO 121 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[14];
  const uint32_t cid = feed(121, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(121, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 121 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[14] == before + 1u, "PDO 121 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_fan_speed).get_raw_state(), 65535.0f), "PDO 121 boundary/application-convention immediate served entity/raw");
}
{ // PDO 122 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[15];
  const uint32_t cid = feed(122, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(122, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 122 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[15] == before + 1u, "PDO 122 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_fan_speed).get_raw_state(), 65535.0f), "PDO 122 boundary/application-convention immediate served entity/raw");
}
{ // PDO 128 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[16];
  const uint32_t cid = feed(128, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(128, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 128 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[16] == before + 1u, "PDO 128 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(power).get_raw_state(), 65535.0f), "PDO 128 boundary/application-convention immediate served entity/raw");
}
{ // PDO 129 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[17];
  const uint32_t cid = feed(129, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(129, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 129 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[17] == before + 1u, "PDO 129 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(energy_ytd).get_raw_state(), 65535.0f), "PDO 129 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(energy_ytd).state, 65535.0f), "PDO 129 boundary/application-convention immediate served entity/raw");
}
{ // PDO 130 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[18];
  const uint32_t cid = feed(130, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(130, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 130 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[18] == before + 1u, "PDO 130 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(energy_since_start).get_raw_state(), 65535.0f), "PDO 130 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(energy_since_start).state, 65535.0f), "PDO 130 boundary/application-convention immediate served entity/raw");
}
{ // PDO 192 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[19];
  const uint32_t cid = feed(192, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(192, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 192 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[19] == before + 1u, "PDO 192 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(filter_replacement_remaining_days).get_raw_state(), 65535.0f), "PDO 192 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(filter_replacement_remaining_days).state, 65535.0f), "PDO 192 boundary/application-convention immediate served entity/raw");
}
{ // PDO 209 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[20];
  const uint32_t cid = feed(209, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(209, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 209 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[20] == before + 1u, "PDO 209 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(running_mean_outdoor_temp).get_raw_state(), -32768.0f), "PDO 209 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(running_mean_outdoor_temp).state, -3276.8f, 0.05f), "PDO 209 boundary/application-convention immediate served entity/raw");
}
{ // PDO 210 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[21];
  const uint32_t cid = feed(210, std::vector<uint8_t>{0x00}, g, n);
  check_store(210, Representation::BOOL, uint64_t(0), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 210 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[21] == before + 1u, "PDO 210 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 0.0f), "PDO 210 boundary/application-convention immediate served entity/raw");
  check(!id(heating_season).state, "PDO 210 boundary/application-convention immediate served entity/raw");
}
{ // PDO 211 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[22];
  const uint32_t cid = feed(211, std::vector<uint8_t>{0x00}, g, n);
  check_store(211, Representation::BOOL, uint64_t(0), 1, std::vector<uint8_t>{0x00}, g, n, cid, "PDO 211 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[22] == before + 1u, "PDO 211 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 0.0f), "PDO 211 boundary/application-convention immediate served entity/raw");
  check(!id(cooling_season).state, "PDO 211 boundary/application-convention immediate served entity/raw");
}
{ // PDO 212 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[23];
  const uint32_t cid = feed(212, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(212, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 212 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[23] == before + 1u, "PDO 212 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(profile_target_temp).get_raw_state(), -32768.0f), "PDO 212 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(profile_target_temp).state, -3276.8f, 0.05f), "PDO 212 boundary/application-convention immediate served entity/raw");
}
{ // PDO 213 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[24];
  const uint32_t cid = feed(213, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(213, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 213 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[24] == before + 1u, "PDO 213 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_heating_actual).get_raw_state(), 65535.0f), "PDO 213 boundary/application-convention immediate served entity/raw");
}
{ // PDO 214 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[25];
  const uint32_t cid = feed(214, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(214, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 214 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[25] == before + 1u, "PDO 214 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_heating_ytd).get_raw_state(), 65535.0f), "PDO 214 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(avoided_heating_ytd).state, 65535.0f), "PDO 214 boundary/application-convention immediate served entity/raw");
}
{ // PDO 215 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[26];
  const uint32_t cid = feed(215, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(215, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 215 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[26] == before + 1u, "PDO 215 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_heating_total).get_raw_state(), 65535.0f), "PDO 215 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(avoided_heating_total).state, 65535.0f), "PDO 215 boundary/application-convention immediate served entity/raw");
}
{ // PDO 216 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[27];
  const uint32_t cid = feed(216, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(216, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 216 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[27] == before + 1u, "PDO 216 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_cooling_actual).get_raw_state(), 65535.0f), "PDO 216 boundary/application-convention immediate served entity/raw");
}
{ // PDO 217 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[28];
  const uint32_t cid = feed(217, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(217, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 217 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[28] == before + 1u, "PDO 217 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_cooling_ytd).get_raw_state(), 65535.0f), "PDO 217 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(avoided_cooling_ytd).state, 65535.0f), "PDO 217 boundary/application-convention immediate served entity/raw");
}
{ // PDO 218 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[29];
  const uint32_t cid = feed(218, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(218, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 218 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[29] == before + 1u, "PDO 218 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_cooling_total).get_raw_state(), 65535.0f), "PDO 218 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(avoided_cooling_total).state, 65535.0f), "PDO 218 boundary/application-convention immediate served entity/raw");
}
{ // PDO 220 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[30];
  const uint32_t cid = feed(220, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(220, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 220 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[30] == before + 1u, "PDO 220 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(pre_heater_temp_before).get_raw_state(), -32768.0f), "PDO 220 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(pre_heater_temp_before).state, -3276.8f, 0.05f), "PDO 220 boundary/application-convention immediate served entity/raw");
}
{ // PDO 221 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[31];
  const uint32_t cid = feed(221, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(221, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 221 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[31] == before + 1u, "PDO 221 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(post_heater_temp_after).get_raw_state(), -32768.0f), "PDO 221 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(post_heater_temp_after).state, -3276.8f, 0.05f), "PDO 221 boundary/application-convention immediate served entity/raw");
}
{ // PDO 225 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[32];
  const uint32_t cid = feed(225, std::vector<uint8_t>{0x02}, g, n);
  check_store(225, Representation::UINT8, uint64_t(2), 1, std::vector<uint8_t>{0x02}, g, n, cid, "PDO 225 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[32] == before + 1u, "PDO 225 boundary/application-convention single on_pdo serving publication");
  check(id(ventilation_mode).state == "Overruling", "PDO 225 boundary/application-convention immediate served entity/raw");
}
{ // PDO 226 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[33];
  const uint32_t cid = feed(226, std::vector<uint8_t>{0xff, 0xff}, g, n);
  check_store(226, Representation::UINT16, uint64_t(65535), 2, std::vector<uint8_t>{0xff, 0xff}, g, n, cid, "PDO 226 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[33] == before + 1u, "PDO 226 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(modulated_fan_speed).get_raw_state(), 65535.0f), "PDO 226 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(modulated_fan_speed).state, 65535.0f), "PDO 226 boundary/application-convention immediate served entity/raw");
}
{ // PDO 227 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[34];
  const uint32_t cid = feed(227, std::vector<uint8_t>{0xff}, g, n);
  check_store(227, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 227 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[34] == before + 1u, "PDO 227 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(bypass_state).get_raw_state(), 255.0f), "PDO 227 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(bypass_state).state, 255.0f), "PDO 227 boundary/application-convention immediate served entity/raw");
}
{ // PDO 230 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[35];
  const uint32_t cid = feed(230, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, g, n);
  check_store(230, Representation::UINT64, uint64_t(UINT64_MAX), 8, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, g, n, cid, "PDO 230 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[35] == before + 1u, "PDO 230 boundary/application-convention single on_pdo serving publication");
  check(id(airflow_constraints).state == "0xffffffffffffffff: Resistance, PreheaterNegative, NoiseGuard, ResistanceGuard, FrostProtection, Bypass, AnalogInput1, AnalogInput2, AnalogInput3, AnalogInput4, Hood, AnalogPreset, ComfoCool, PreheaterPositive, RFSensorFlowPreset, RFSensorFlowProportional, TemperatureComfort, HumidityComfort, HumidityProtection, CO2ZoneX1, CO2ZoneX2, CO2ZoneX3, CO2ZoneX4, CO2ZoneX5, CO2ZoneX6, CO2ZoneX7, CO2ZoneX8, Unknown(bit 0), Unknown(bit 1), Unknown(bit 11), Unknown(bit 17), Unknown(bit 20), Unknown(bit 21), Unknown(bit 28), Unknown(bit 29), Unknown(bit 30), Unknown(bit 31), Unknown(bit 32), Unknown(bit 33), Unknown(bit 34), Unknown(bit 35), Unknown(bit 36), Unknown(bit 37), Unknown(bit 38), Unknown(bit 39), Unknown(bit 40), Unknown(bit 41), Unknown(bit 42), Unknown(bit 43), Unknown(bit 44), Unknown(bit 46), Unknown(bit 55), Unknown(bit 56), Unknown(bit 57), Unknown(bit 58), Unknown(bit 59), Unknown(bit 60), Unknown(bit 61), Unknown(bit 62), Unknown(bit 63)", "PDO 230 boundary/application-convention immediate served entity/raw");
}
{ // PDO 274 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[36];
  const uint32_t cid = feed(274, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(274, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 274 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[36] == before + 1u, "PDO 274 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(extract_air_temp).get_raw_state(), -32768.0f), "PDO 274 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(extract_air_temp).state, -3276.8f, 0.05f), "PDO 274 boundary/application-convention immediate served entity/raw");
}
{ // PDO 275 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[37];
  const uint32_t cid = feed(275, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(275, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 275 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[37] == before + 1u, "PDO 275 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_air_temp).get_raw_state(), -32768.0f), "PDO 275 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(exhaust_air_temp).state, -3276.8f, 0.05f), "PDO 275 boundary/application-convention immediate served entity/raw");
}
{ // PDO 276 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[38];
  const uint32_t cid = feed(276, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(276, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 276 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[38] == before + 1u, "PDO 276 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(outdoor_air_temp).get_raw_state(), -32768.0f), "PDO 276 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(outdoor_air_temp).state, -3276.8f, 0.05f), "PDO 276 boundary/application-convention immediate served entity/raw");
}
{ // PDO 277 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[39];
  const uint32_t cid = feed(277, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(277, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 277 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[39] == before + 1u, "PDO 277 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(pre_heater_temp_after).get_raw_state(), -32768.0f), "PDO 277 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(pre_heater_temp_after).state, -3276.8f, 0.05f), "PDO 277 boundary/application-convention immediate served entity/raw");
}
{ // PDO 278 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[40];
  const uint32_t cid = feed(278, std::vector<uint8_t>{0x00, 0x80}, g, n);
  check_store(278, Representation::INT16, uint64_t(uint64_t(int64_t(-32768))), 2, std::vector<uint8_t>{0x00, 0x80}, g, n, cid, "PDO 278 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[40] == before + 1u, "PDO 278 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_air_temp).get_raw_state(), -32768.0f), "PDO 278 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(supply_air_temp).state, -3276.8f, 0.05f), "PDO 278 boundary/application-convention immediate served entity/raw");
}
{ // PDO 290 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[41];
  const uint32_t cid = feed(290, std::vector<uint8_t>{0xff}, g, n);
  check_store(290, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 290 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[41] == before + 1u, "PDO 290 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(extract_air_humidity).get_raw_state(), 255.0f), "PDO 290 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(extract_air_humidity).state, 255.0f), "PDO 290 boundary/application-convention immediate served entity/raw");
}
{ // PDO 291 boundary/application-convention phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before = p4_startup_serving::raw_publishes[42];
  const uint32_t cid = feed(291, std::vector<uint8_t>{0xff}, g, n);
  check_store(291, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 291 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[42] == before + 1u, "PDO 291 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_air_humidity).get_raw_state(), 255.0f), "PDO 291 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(exhaust_air_humidity).state, 255.0f), "PDO 291 boundary/application-convention immediate served entity/raw");
}
{ // PDO 292 boundary/application-convention phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before = p4_startup_serving::raw_publishes[43];
  const uint32_t cid = feed(292, std::vector<uint8_t>{0xff}, g, n);
  check_store(292, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 292 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[43] == before + 1u, "PDO 292 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(outdoor_air_humidity).get_raw_state(), 255.0f), "PDO 292 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(outdoor_air_humidity).state, 255.0f), "PDO 292 boundary/application-convention immediate served entity/raw");
}
{ // PDO 293 boundary/application-convention phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before = p4_startup_serving::raw_publishes[44];
  const uint32_t cid = feed(293, std::vector<uint8_t>{0xff}, g, n);
  check_store(293, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 293 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[44] == before + 1u, "PDO 293 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(pre_heater_humidity_after).get_raw_state(), 255.0f), "PDO 293 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(pre_heater_humidity_after).state, 255.0f), "PDO 293 boundary/application-convention immediate served entity/raw");
}
{ // PDO 294 boundary/application-convention phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before = p4_startup_serving::raw_publishes[45];
  const uint32_t cid = feed(294, std::vector<uint8_t>{0xff}, g, n);
  check_store(294, Representation::UINT8, uint64_t(255), 1, std::vector<uint8_t>{0xff}, g, n, cid, "PDO 294 boundary/application-convention raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[45] == before + 1u, "PDO 294 boundary/application-convention single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_air_humidity).get_raw_state(), 255.0f), "PDO 294 boundary/application-convention immediate served entity/raw");
  check(p4_startup_serving::near(id(supply_air_humidity).state, 255.0f), "PDO 294 boundary/application-convention immediate served entity/raw");
}
check(bus.sent.empty() && bus.requests.empty(), "46 per-row boundary/application-convention serving produces no telemetry TX");
