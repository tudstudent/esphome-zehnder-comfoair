// Existing-46 per-row production serving proof, phase A: typical/first values.
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto &core = *id(comfoair);
id(comfoair).set_request_ids({});
bus.sent.clear();
bus.requests.clear();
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
#define P4S_SENSOR_CB(entity, idx) (entity)->add_on_raw_state_callback([](float) { ++p4_startup_serving::raw_publishes[idx]; })
#define P4S_TEXT_CB(entity, idx) (entity)->add_on_raw_state_callback([](const std::string &) { ++p4_startup_serving::raw_publishes[idx]; })
P4S_SENSOR_CB(id(away_indicator_raw), 0);
P4S_TEXT_CB(id(operating_mode), 1);
P4S_TEXT_CB(id(supply_fan_mode), 2);
P4S_TEXT_CB(id(exhaust_fan_mode), 3);
P4S_SENSOR_CB(id(manual_mode_raw), 4);
P4S_SENSOR_CB(id(fan_level_raw), 5);
P4S_TEXT_CB(id(bypass_activation_mode), 6);
P4S_TEXT_CB(id(temperature_profile), 7);
P4S_SENSOR_CB(id(next_fan_change_in_raw), 8);
P4S_SENSOR_CB(id(next_bypass_change_in_raw), 9);
P4S_SENSOR_CB(id(exhaust_fan_duty), 10);
P4S_SENSOR_CB(id(supply_fan_duty), 11);
P4S_SENSOR_CB(id(exhaust_fan_flow), 12);
P4S_SENSOR_CB(id(supply_fan_flow), 13);
P4S_SENSOR_CB(id(exhaust_fan_speed), 14);
P4S_SENSOR_CB(id(supply_fan_speed), 15);
P4S_SENSOR_CB(id(power), 16);
P4S_SENSOR_CB(id(energy_ytd), 17);
P4S_SENSOR_CB(id(energy_since_start), 18);
P4S_SENSOR_CB(id(filter_replacement_remaining_days), 19);
P4S_SENSOR_CB(id(running_mean_outdoor_temp), 20);
P4S_SENSOR_CB(id(heating_season_raw), 21);
P4S_SENSOR_CB(id(cooling_season_raw), 22);
P4S_SENSOR_CB(id(profile_target_temp), 23);
P4S_SENSOR_CB(id(avoided_heating_actual), 24);
P4S_SENSOR_CB(id(avoided_heating_ytd), 25);
P4S_SENSOR_CB(id(avoided_heating_total), 26);
P4S_SENSOR_CB(id(avoided_cooling_actual), 27);
P4S_SENSOR_CB(id(avoided_cooling_ytd), 28);
P4S_SENSOR_CB(id(avoided_cooling_total), 29);
P4S_SENSOR_CB(id(pre_heater_temp_before), 30);
P4S_SENSOR_CB(id(post_heater_temp_after), 31);
P4S_TEXT_CB(id(ventilation_mode), 32);
P4S_SENSOR_CB(id(modulated_fan_speed), 33);
P4S_SENSOR_CB(id(bypass_state), 34);
P4S_TEXT_CB(id(airflow_constraints), 35);
P4S_SENSOR_CB(id(extract_air_temp), 36);
P4S_SENSOR_CB(id(exhaust_air_temp), 37);
P4S_SENSOR_CB(id(outdoor_air_temp), 38);
P4S_SENSOR_CB(id(pre_heater_temp_after), 39);
P4S_SENSOR_CB(id(supply_air_temp), 40);
P4S_SENSOR_CB(id(extract_air_humidity), 41);
P4S_SENSOR_CB(id(exhaust_air_humidity), 42);
P4S_SENSOR_CB(id(outdoor_air_humidity), 43);
P4S_SENSOR_CB(id(pre_heater_humidity_after), 44);
P4S_SENSOR_CB(id(supply_air_humidity), 45);
#undef P4S_SENSOR_CB
#undef P4S_TEXT_CB
{ // PDO 16 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[0];
  const uint32_t cid0 = feed(16, std::vector<uint8_t>{0x0a}, g, n);
  check_store(16, Representation::UINT8, uint64_t(10), 1, std::vector<uint8_t>{0x0a}, g, n, cid0, "PDO 16 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[0] == before0 + 1u, "PDO 16 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 10.0f), "PDO 16 typical served entity value");
  check(!id(away_indicator).state, "PDO 16 typical served entity value");
  const uint32_t before1 = p4_startup_serving::raw_publishes[0];
  const uint32_t cid1 = feed(16, std::vector<uint8_t>{0x07}, g, n);
  check_store(16, Representation::UINT8, uint64_t(7), 1, std::vector<uint8_t>{0x07}, g, n, cid1, "PDO 16 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[0] == before1 + 1u, "PDO 16 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(away_indicator_raw).get_raw_state(), 7.0f), "PDO 16 typical served entity value");
  check(id(away_indicator).state, "PDO 16 typical served entity value");
}
{ // PDO 49 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[1];
  const uint32_t cid0 = feed(49, std::vector<uint8_t>{0x05}, g, n);
  check_store(49, Representation::UINT8, uint64_t(5), 1, std::vector<uint8_t>{0x05}, g, n, cid0, "PDO 49 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[1] == before0 + 1u, "PDO 49 typical single on_pdo serving publication");
  check(id(operating_mode).state == "Manual (permanent)", "PDO 49 typical served entity value");
}
{ // PDO 54 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[2];
  const uint32_t cid0 = feed(54, std::vector<uint8_t>{0x01}, g, n);
  check_store(54, Representation::UINT8, uint64_t(1), 1, std::vector<uint8_t>{0x01}, g, n, cid0, "PDO 54 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[2] == before0 + 1u, "PDO 54 typical single on_pdo serving publication");
  check(id(supply_fan_mode).state == "Supply Only", "PDO 54 typical served entity value");
}
{ // PDO 55 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[3];
  const uint32_t cid0 = feed(55, std::vector<uint8_t>{0x01}, g, n);
  check_store(55, Representation::UINT8, uint64_t(1), 1, std::vector<uint8_t>{0x01}, g, n, cid0, "PDO 55 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[3] == before0 + 1u, "PDO 55 typical single on_pdo serving publication");
  check(id(exhaust_fan_mode).state == "Exhaust Only", "PDO 55 typical served entity value");
}
{ // PDO 56 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[4];
  const uint32_t cid0 = feed(56, std::vector<uint8_t>{0x01}, g, n);
  check_store(56, Representation::UINT8, uint64_t(1), 1, std::vector<uint8_t>{0x01}, g, n, cid0, "PDO 56 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[4] == before0 + 1u, "PDO 56 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(manual_mode_raw).get_raw_state(), 1.0f), "PDO 56 typical served entity value");
}
{ // PDO 65 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[5];
  const uint32_t cid0 = feed(65, std::vector<uint8_t>{0x02}, g, n);
  check_store(65, Representation::UINT8, uint64_t(2), 1, std::vector<uint8_t>{0x02}, g, n, cid0, "PDO 65 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[5] == before0 + 1u, "PDO 65 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(fan_level_raw).get_raw_state(), 2.0f), "PDO 65 typical served entity value");
  check(id(fan_level).state == "Medium", "PDO 65 typical served entity value");
}
{ // PDO 66 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[6];
  const uint32_t cid0 = feed(66, std::vector<uint8_t>{0x01}, g, n);
  check_store(66, Representation::UINT8, uint64_t(1), 1, std::vector<uint8_t>{0x01}, g, n, cid0, "PDO 66 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[6] == before0 + 1u, "PDO 66 typical single on_pdo serving publication");
  check(id(bypass_activation_mode).state == "Activated", "PDO 66 typical served entity value");
}
{ // PDO 67 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[7];
  const uint32_t cid0 = feed(67, std::vector<uint8_t>{0x02}, g, n);
  check_store(67, Representation::UINT8, uint64_t(2), 1, std::vector<uint8_t>{0x02}, g, n, cid0, "PDO 67 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[7] == before0 + 1u, "PDO 67 typical single on_pdo serving publication");
  check(id(temperature_profile).state == "Warm", "PDO 67 typical served entity value");
}
{ // PDO 81 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[8];
  const uint32_t cid0 = feed(81, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n);
  check_store(81, Representation::UINT32, uint64_t(300), 4, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n, cid0, "PDO 81 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[8] == before0 + 1u, "PDO 81 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(next_fan_change_in_raw).get_raw_state(), 300.0f), "PDO 81 typical served entity value");
  check(id(next_fan_change_in).state == "5m0s", "PDO 81 typical served entity value");
}
{ // PDO 82 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[9];
  const uint32_t cid0 = feed(82, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n);
  check_store(82, Representation::UINT32, uint64_t(300), 4, std::vector<uint8_t>{0x2c, 0x01, 0x00, 0x00}, g, n, cid0, "PDO 82 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[9] == before0 + 1u, "PDO 82 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(next_bypass_change_in_raw).get_raw_state(), 300.0f), "PDO 82 typical served entity value");
  check(id(next_bypass_change_in).state == "5m0s", "PDO 82 typical served entity value");
}
{ // PDO 117 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[10];
  const uint32_t cid0 = feed(117, std::vector<uint8_t>{0x1c}, g, n);
  check_store(117, Representation::UINT8, uint64_t(28), 1, std::vector<uint8_t>{0x1c}, g, n, cid0, "PDO 117 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[10] == before0 + 1u, "PDO 117 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_fan_duty).get_raw_state(), 28.0f), "PDO 117 typical served entity value");
}
{ // PDO 118 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[11];
  const uint32_t cid0 = feed(118, std::vector<uint8_t>{0x1c}, g, n);
  check_store(118, Representation::UINT8, uint64_t(28), 1, std::vector<uint8_t>{0x1c}, g, n, cid0, "PDO 118 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[11] == before0 + 1u, "PDO 118 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_fan_duty).get_raw_state(), 28.0f), "PDO 118 typical served entity value");
}
{ // PDO 119 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[12];
  const uint32_t cid0 = feed(119, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(119, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 119 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[12] == before0 + 1u, "PDO 119 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_fan_flow).get_raw_state(), 1069.0f), "PDO 119 typical served entity value");
}
{ // PDO 120 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[13];
  const uint32_t cid0 = feed(120, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(120, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 120 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[13] == before0 + 1u, "PDO 120 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_fan_flow).get_raw_state(), 1069.0f), "PDO 120 typical served entity value");
}
{ // PDO 121 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[14];
  const uint32_t cid0 = feed(121, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(121, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 121 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[14] == before0 + 1u, "PDO 121 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_fan_speed).get_raw_state(), 1069.0f), "PDO 121 typical served entity value");
}
{ // PDO 122 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[15];
  const uint32_t cid0 = feed(122, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(122, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 122 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[15] == before0 + 1u, "PDO 122 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_fan_speed).get_raw_state(), 1069.0f), "PDO 122 typical served entity value");
}
{ // PDO 128 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[16];
  const uint32_t cid0 = feed(128, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(128, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 128 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[16] == before0 + 1u, "PDO 128 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(power).get_raw_state(), 1069.0f), "PDO 128 typical served entity value");
}
{ // PDO 129 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[17];
  const uint32_t cid0 = feed(129, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(129, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 129 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[17] == before0 + 1u, "PDO 129 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(energy_ytd).get_raw_state(), 1069.0f), "PDO 129 typical served entity value");
  check(p4_startup_serving::near(id(energy_ytd).state, 1069.0f), "PDO 129 typical served entity value");
}
{ // PDO 130 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[18];
  const uint32_t cid0 = feed(130, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(130, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 130 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[18] == before0 + 1u, "PDO 130 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(energy_since_start).get_raw_state(), 1069.0f), "PDO 130 typical served entity value");
  check(p4_startup_serving::near(id(energy_since_start).state, 1069.0f), "PDO 130 typical served entity value");
}
{ // PDO 192 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[19];
  const uint32_t cid0 = feed(192, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(192, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 192 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[19] == before0 + 1u, "PDO 192 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(filter_replacement_remaining_days).get_raw_state(), 1069.0f), "PDO 192 typical served entity value");
  check(p4_startup_serving::near(id(filter_replacement_remaining_days).state, 1069.0f), "PDO 192 typical served entity value");
}
{ // PDO 209 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[20];
  const uint32_t cid0 = feed(209, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(209, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 209 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[20] == before0 + 1u, "PDO 209 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(running_mean_outdoor_temp).get_raw_state(), 233.0f), "PDO 209 typical served entity value");
  check(p4_startup_serving::near(id(running_mean_outdoor_temp).state, 23.3f, 0.02f), "PDO 209 typical served entity value");
}
{ // PDO 210 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[21];
  const uint32_t cid0 = feed(210, std::vector<uint8_t>{0xff}, g, n);
  check_store(210, Representation::BOOL, uint64_t(1), 1, std::vector<uint8_t>{0xff}, g, n, cid0, "PDO 210 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[21] == before0 + 1u, "PDO 210 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 1.0f), "PDO 210 typical served entity value");
  check(id(heating_season).state, "PDO 210 typical served entity value");
  const uint32_t before1 = p4_startup_serving::raw_publishes[21];
  const uint32_t cid1 = feed(210, std::vector<uint8_t>{0x02}, g, n);
  check_store(210, Representation::BOOL, uint64_t(1), 1, std::vector<uint8_t>{0x02}, g, n, cid1, "PDO 210 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[21] == before1 + 1u, "PDO 210 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(heating_season_raw).get_raw_state(), 1.0f), "PDO 210 typical served entity value");
  check(id(heating_season).state, "PDO 210 typical served entity value");
}
{ // PDO 211 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[22];
  const uint32_t cid0 = feed(211, std::vector<uint8_t>{0xff}, g, n);
  check_store(211, Representation::BOOL, uint64_t(1), 1, std::vector<uint8_t>{0xff}, g, n, cid0, "PDO 211 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[22] == before0 + 1u, "PDO 211 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 1.0f), "PDO 211 typical served entity value");
  check(id(cooling_season).state, "PDO 211 typical served entity value");
  const uint32_t before1 = p4_startup_serving::raw_publishes[22];
  const uint32_t cid1 = feed(211, std::vector<uint8_t>{0x02}, g, n);
  check_store(211, Representation::BOOL, uint64_t(1), 1, std::vector<uint8_t>{0x02}, g, n, cid1, "PDO 211 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[22] == before1 + 1u, "PDO 211 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(cooling_season_raw).get_raw_state(), 1.0f), "PDO 211 typical served entity value");
  check(id(cooling_season).state, "PDO 211 typical served entity value");
}
{ // PDO 212 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[23];
  const uint32_t cid0 = feed(212, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(212, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 212 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[23] == before0 + 1u, "PDO 212 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(profile_target_temp).get_raw_state(), 233.0f), "PDO 212 typical served entity value");
  check(p4_startup_serving::near(id(profile_target_temp).state, 23.3f, 0.02f), "PDO 212 typical served entity value");
}
{ // PDO 213 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[24];
  const uint32_t cid0 = feed(213, std::vector<uint8_t>{0xdc, 0x05}, g, n);
  check_store(213, Representation::UINT16, uint64_t(1500), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid0, "PDO 213 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[24] == before0 + 1u, "PDO 213 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_heating_actual).get_raw_state(), 1500.0f), "PDO 213 typical served entity value");
}
{ // PDO 214 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[25];
  const uint32_t cid0 = feed(214, std::vector<uint8_t>{0xdc, 0x05}, g, n);
  check_store(214, Representation::UINT16, uint64_t(1500), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid0, "PDO 214 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[25] == before0 + 1u, "PDO 214 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_heating_ytd).get_raw_state(), 1500.0f), "PDO 214 typical served entity value");
  check(p4_startup_serving::near(id(avoided_heating_ytd).state, 1500.0f), "PDO 214 typical served entity value");
}
{ // PDO 215 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[26];
  const uint32_t cid0 = feed(215, std::vector<uint8_t>{0xf4, 0x01}, g, n);
  check_store(215, Representation::UINT16, uint64_t(500), 2, std::vector<uint8_t>{0xf4, 0x01}, g, n, cid0, "PDO 215 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[26] == before0 + 1u, "PDO 215 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_heating_total).get_raw_state(), 500.0f), "PDO 215 typical served entity value");
  check(p4_startup_serving::near(id(avoided_heating_total).state, 500.0f), "PDO 215 typical served entity value");
}
{ // PDO 216 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[27];
  const uint32_t cid0 = feed(216, std::vector<uint8_t>{0xdc, 0x05}, g, n);
  check_store(216, Representation::UINT16, uint64_t(1500), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid0, "PDO 216 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[27] == before0 + 1u, "PDO 216 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_cooling_actual).get_raw_state(), 1500.0f), "PDO 216 typical served entity value");
}
{ // PDO 217 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[28];
  const uint32_t cid0 = feed(217, std::vector<uint8_t>{0xdc, 0x05}, g, n);
  check_store(217, Representation::UINT16, uint64_t(1500), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid0, "PDO 217 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[28] == before0 + 1u, "PDO 217 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_cooling_ytd).get_raw_state(), 1500.0f), "PDO 217 typical served entity value");
  check(p4_startup_serving::near(id(avoided_cooling_ytd).state, 1500.0f), "PDO 217 typical served entity value");
}
{ // PDO 218 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[29];
  const uint32_t cid0 = feed(218, std::vector<uint8_t>{0xdc, 0x05}, g, n);
  check_store(218, Representation::UINT16, uint64_t(1500), 2, std::vector<uint8_t>{0xdc, 0x05}, g, n, cid0, "PDO 218 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[29] == before0 + 1u, "PDO 218 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(avoided_cooling_total).get_raw_state(), 1500.0f), "PDO 218 typical served entity value");
  check(p4_startup_serving::near(id(avoided_cooling_total).state, 1500.0f), "PDO 218 typical served entity value");
}
{ // PDO 220 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[30];
  const uint32_t cid0 = feed(220, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(220, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 220 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[30] == before0 + 1u, "PDO 220 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(pre_heater_temp_before).get_raw_state(), 233.0f), "PDO 220 typical served entity value");
  check(p4_startup_serving::near(id(pre_heater_temp_before).state, 23.3f, 0.02f), "PDO 220 typical served entity value");
}
{ // PDO 221 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[31];
  const uint32_t cid0 = feed(221, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(221, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 221 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[31] == before0 + 1u, "PDO 221 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(post_heater_temp_after).get_raw_state(), 233.0f), "PDO 221 typical served entity value");
  check(p4_startup_serving::near(id(post_heater_temp_after).state, 23.3f, 0.02f), "PDO 221 typical served entity value");
}
{ // PDO 225 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[32];
  const uint32_t cid0 = feed(225, std::vector<uint8_t>{0x01}, g, n);
  check_store(225, Representation::UINT8, uint64_t(1), 1, std::vector<uint8_t>{0x01}, g, n, cid0, "PDO 225 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[32] == before0 + 1u, "PDO 225 typical single on_pdo serving publication");
  check(id(ventilation_mode).state == "Active", "PDO 225 typical served entity value");
}
{ // PDO 226 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[33];
  const uint32_t cid0 = feed(226, std::vector<uint8_t>{0x2d, 0x04}, g, n);
  check_store(226, Representation::UINT16, uint64_t(1069), 2, std::vector<uint8_t>{0x2d, 0x04}, g, n, cid0, "PDO 226 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[33] == before0 + 1u, "PDO 226 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(modulated_fan_speed).get_raw_state(), 1069.0f), "PDO 226 typical served entity value");
  check(p4_startup_serving::near(id(modulated_fan_speed).state, 1069.0f), "PDO 226 typical served entity value");
}
{ // PDO 227 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[34];
  const uint32_t cid0 = feed(227, std::vector<uint8_t>{0x1c}, g, n);
  check_store(227, Representation::UINT8, uint64_t(28), 1, std::vector<uint8_t>{0x1c}, g, n, cid0, "PDO 227 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[34] == before0 + 1u, "PDO 227 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(bypass_state).get_raw_state(), 28.0f), "PDO 227 typical served entity value");
  check(p4_startup_serving::near(id(bypass_state).state, 28.0f), "PDO 227 typical served entity value");
}
{ // PDO 230 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[35];
  const uint32_t cid0 = feed(230, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n);
  check_store(230, Representation::UINT64, uint64_t(1), 8, std::vector<uint8_t>{0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n, cid0, "PDO 230 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[35] == before0 + 1u, "PDO 230 typical single on_pdo serving publication");
  check(id(airflow_constraints).state == "0x0000000000000001: unavailable", "PDO 230 typical served entity value");
  const uint32_t before1 = p4_startup_serving::raw_publishes[35];
  const uint32_t cid1 = feed(230, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n);
  check_store(230, Representation::UINT64, uint64_t(0), 8, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, g, n, cid1, "PDO 230 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[35] == before1 + 1u, "PDO 230 typical single on_pdo serving publication");
  check(id(airflow_constraints).state == "0x0000000000000000: unavailable", "PDO 230 typical served entity value");
}
{ // PDO 274 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[36];
  const uint32_t cid0 = feed(274, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(274, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 274 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[36] == before0 + 1u, "PDO 274 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(extract_air_temp).get_raw_state(), 233.0f), "PDO 274 typical served entity value");
  check(p4_startup_serving::near(id(extract_air_temp).state, 23.3f, 0.02f), "PDO 274 typical served entity value");
}
{ // PDO 275 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[37];
  const uint32_t cid0 = feed(275, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(275, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 275 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[37] == before0 + 1u, "PDO 275 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_air_temp).get_raw_state(), 233.0f), "PDO 275 typical served entity value");
  check(p4_startup_serving::near(id(exhaust_air_temp).state, 23.3f, 0.02f), "PDO 275 typical served entity value");
}
{ // PDO 276 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[38];
  const uint32_t cid0 = feed(276, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(276, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 276 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[38] == before0 + 1u, "PDO 276 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(outdoor_air_temp).get_raw_state(), 233.0f), "PDO 276 typical served entity value");
  check(p4_startup_serving::near(id(outdoor_air_temp).state, 23.3f, 0.02f), "PDO 276 typical served entity value");
}
{ // PDO 277 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[39];
  const uint32_t cid0 = feed(277, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(277, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 277 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[39] == before0 + 1u, "PDO 277 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(pre_heater_temp_after).get_raw_state(), 233.0f), "PDO 277 typical served entity value");
  check(p4_startup_serving::near(id(pre_heater_temp_after).state, 23.3f, 0.02f), "PDO 277 typical served entity value");
}
{ // PDO 278 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[40];
  const uint32_t cid0 = feed(278, std::vector<uint8_t>{0xe9, 0x00}, g, n);
  check_store(278, Representation::INT16, uint64_t(233), 2, std::vector<uint8_t>{0xe9, 0x00}, g, n, cid0, "PDO 278 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[40] == before0 + 1u, "PDO 278 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_air_temp).get_raw_state(), 233.0f), "PDO 278 typical served entity value");
  check(p4_startup_serving::near(id(supply_air_temp).state, 23.3f, 0.02f), "PDO 278 typical served entity value");
}
{ // PDO 290 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[41];
  const uint32_t cid0 = feed(290, std::vector<uint8_t>{0x31}, g, n);
  check_store(290, Representation::UINT8, uint64_t(49), 1, std::vector<uint8_t>{0x31}, g, n, cid0, "PDO 290 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[41] == before0 + 1u, "PDO 290 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(extract_air_humidity).get_raw_state(), 49.0f), "PDO 290 typical served entity value");
  check(p4_startup_serving::near(id(extract_air_humidity).state, 49.0f), "PDO 290 typical served entity value");
}
{ // PDO 291 typical/first phase
  const uint8_t g = uint8_t(4); const uint8_t n = uint8_t(3);
  const uint32_t before0 = p4_startup_serving::raw_publishes[42];
  const uint32_t cid0 = feed(291, std::vector<uint8_t>{0x31}, g, n);
  check_store(291, Representation::UINT8, uint64_t(49), 1, std::vector<uint8_t>{0x31}, g, n, cid0, "PDO 291 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[42] == before0 + 1u, "PDO 291 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(exhaust_air_humidity).get_raw_state(), 49.0f), "PDO 291 typical served entity value");
  check(p4_startup_serving::near(id(exhaust_air_humidity).state, 49.0f), "PDO 291 typical served entity value");
}
{ // PDO 292 typical/first phase
  const uint8_t g = uint8_t(2); const uint8_t n = uint8_t(4);
  const uint32_t before0 = p4_startup_serving::raw_publishes[43];
  const uint32_t cid0 = feed(292, std::vector<uint8_t>{0x31}, g, n);
  check_store(292, Representation::UINT8, uint64_t(49), 1, std::vector<uint8_t>{0x31}, g, n, cid0, "PDO 292 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[43] == before0 + 1u, "PDO 292 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(outdoor_air_humidity).get_raw_state(), 49.0f), "PDO 292 typical served entity value");
  check(p4_startup_serving::near(id(outdoor_air_humidity).state, 49.0f), "PDO 292 typical served entity value");
}
{ // PDO 293 typical/first phase
  const uint8_t g = uint8_t(128); const uint8_t n = uint8_t(1);
  const uint32_t before0 = p4_startup_serving::raw_publishes[44];
  const uint32_t cid0 = feed(293, std::vector<uint8_t>{0x31}, g, n);
  check_store(293, Representation::UINT8, uint64_t(49), 1, std::vector<uint8_t>{0x31}, g, n, cid0, "PDO 293 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[44] == before0 + 1u, "PDO 293 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(pre_heater_humidity_after).get_raw_state(), 49.0f), "PDO 293 typical served entity value");
  check(p4_startup_serving::near(id(pre_heater_humidity_after).state, 49.0f), "PDO 293 typical served entity value");
}
{ // PDO 294 typical/first phase
  const uint8_t g = uint8_t(42); const uint8_t n = uint8_t(2);
  const uint32_t before0 = p4_startup_serving::raw_publishes[45];
  const uint32_t cid0 = feed(294, std::vector<uint8_t>{0x31}, g, n);
  check_store(294, Representation::UINT8, uint64_t(49), 1, std::vector<uint8_t>{0x31}, g, n, cid0, "PDO 294 typical raw/store/group/node/origin");
  check(p4_startup_serving::raw_publishes[45] == before0 + 1u, "PDO 294 typical single on_pdo serving publication");
  check(p4_startup_serving::near(id(supply_air_humidity).get_raw_state(), 49.0f), "PDO 294 typical served entity value");
  check(p4_startup_serving::near(id(supply_air_humidity).state, 49.0f), "PDO 294 typical served entity value");
}
check(bus.sent.empty() && bus.requests.empty(), "46 per-row typical/first serving produces no telemetry TX");
