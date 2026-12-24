// Compiled as an on_boot lambda inside the real generated ESPHome firmware.
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
check(bus.sent.empty(), "setup must not write ventilation settings");
bus.sent.clear();

// The exact raw duration store stays empty until real telemetry arrives;
// absence is distinct from the numeric value zero.
check(id(comfoair).get_raw_state({81,true,0,0}) == nullptr && id(comfoair).get_raw_state({82,true,0,0}) == nullptr,
      "raw duration store has no sample before the first receive");
check(id(comfoair).get_raw_state({80,true,0,0}) == nullptr,
      "unselected endpoints are absent from the raw store");

// Raw publish callbacks fire before sensor filters, so malformed frames that
// leave the displayed value unchanged are still detectable as a republish.
static uint32_t fan_raw_publishes = 0;
static uint32_t fan_text_publishes = 0;
static uint32_t bypass_raw_publishes = 0;
static uint32_t bypass_text_publishes = 0;
id(next_fan_change_in_raw).add_on_raw_state_callback([](float) { ++fan_raw_publishes; });
id(next_fan_change_in).add_on_raw_state_callback([](const std::string &) { ++fan_text_publishes; });
id(next_bypass_change_in_raw).add_on_raw_state_callback([](float) { ++bypass_raw_publishes; });
id(next_bypass_change_in).add_on_raw_state_callback([](const std::string &) { ++bypass_text_publishes; });

// Independent value comparison proves a rejected frame cannot mutate any field
// of the stored sample; comparing two pointers to the same mutable slot cannot.
auto same_raw_sample = [](const zehnder_comfoair_q::RawStateSample &left,
                          const zehnder_comfoair_q::RawStateSample &right) {
  if (left.commit_id != right.commit_id || left.identity.endpoint != right.identity.endpoint || left.identity.node != right.identity.node || left.identity.group != right.identity.group || left.identity.any_node != right.identity.any_node || left.type != right.type ||
      left.value.raw != right.value.raw || left.value.is_signed != right.value.is_signed ||
      left.encoded_length != right.encoded_length || left.received_ms != right.received_ms ||
      left.origin.can_id != right.origin.can_id || left.origin.extended != right.origin.extended ||
      left.origin.remote_transmission_request != right.origin.remote_transmission_request)
    return false;
  for (size_t i = 0; i < left.encoded_length; i++)
    if (left.encoded[i] != right.encoded[i])
      return false;
  return true;
};

// The retired unchecked arbitrary-payload sender is not a test surface.
// Current 4/5/6/13-byte commands and ACTION fragmentation are covered through
// actual canonical callers in test_timer_commands.py; predecessor tests stay archived.

for (const auto &entry : std::vector<std::pair<uint16_t, sensor::Sensor *>>{
         {119, id(exhaust_fan_flow)}, {120, id(supply_fan_flow)},
         {121, id(exhaust_fan_speed)}, {122, id(supply_fan_speed)},
         {128, id(power)}, {129, id(energy_ytd)}, {130, id(energy_since_start)},
         {192, id(filter_replacement_remaining_days)},
         {213, id(avoided_heating_actual)}, {214, id(avoided_heating_ytd)},
         {215, id(avoided_heating_total)}, {216, id(avoided_cooling_actual)},
         {217, id(avoided_cooling_ytd)}, {218, id(avoided_cooling_total)}}) {
  bus.receive(entry.first, std::vector<uint8_t>{0x40, 0x9c}); // 40000 unsigned
  check(entry.second->get_raw_state() == 40000, "documented UINT16 PDO retains values above 32767");
}
bus.receive(276, std::vector<uint8_t>{0x85, 0xff}); // -123 tenths C
check(std::abs(id(outdoor_air_temp).state + 12.3f) < 0.001f, "INT16 PDO preserves negative temperature");
for (const auto &payload : std::vector<std::vector<uint8_t>>{{}, {1, 2, 3}, {1, 2, 3, 4, 5}}) {
  bus.receive(129, payload);
  check(id(energy_ytd).get_raw_state() == 40000, "unsupported PDO widths do not publish invented state");
}
check(bus.sent.empty(), "numeric PDO decoding never sends control commands");

const uint32_t fan_raw_before_valid = fan_raw_publishes;
const uint32_t fan_text_before_valid = fan_text_publishes;
const uint32_t fan_before = millis();
bus.receive(81, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x80});
const uint32_t fan_after = millis();
const auto *fan_sample = id(comfoair).get_raw_state({81,true,0,0});
check(fan_sample != nullptr && fan_sample->type == zehnder_comfoair_q::PdoType::UINT32 &&
      fan_sample->value.raw == 0x80000000u && fan_sample->encoded_length == 4 &&
      fan_sample->encoded[0] == 0x00 && fan_sample->encoded[1] == 0x00 &&
      fan_sample->encoded[2] == 0x00 && fan_sample->encoded[3] == 0x80,
      "duration 81 stores the exact UINT32 bits and original encoded bytes");
check(fan_sample != nullptr && fan_sample->origin.can_id == ((81u << 14) | 0x41) &&
      fan_sample->origin.extended && !fan_sample->origin.remote_transmission_request,
      "duration 81 stores the full CAN id and extended/RTR origin");
check(fan_sample != nullptr && fan_sample->received_ms >= fan_before &&
      fan_sample->received_ms <= fan_after,
      "duration 81 receipt timestamp is the bridge receive time");
check(id(next_fan_change_in).state == "24855d3h14m8s", "UINT32 duration above INT32_MAX is not a no-change sentinel");
check(id(next_fan_change_in_raw).get_raw_state() == 2147483648.0f,
      "UINT32 duration above INT32_MAX keeps the exact raw boundary");
check(fan_raw_publishes == fan_raw_before_valid + 1 &&
      fan_text_publishes == fan_text_before_valid + 1,
      "a stored duration publishes each existing entity exactly once");
check(id(comfoair).get_raw_state({82,true,0,0}) == nullptr,
      "duration 82 stays absent while only 81 has been received");
bus.receive(82, std::vector<uint8_t>{0xfe, 0xff, 0xff, 0xff});
const auto *bypass_sample = id(comfoair).get_raw_state({82,true,0,0});
check(bypass_sample != nullptr && bypass_sample->value.raw == 0xfffffffeu &&
      bypass_sample->encoded_length == 4 &&
      bypass_sample->encoded[0] == 0xfe && bypass_sample->encoded[1] == 0xff &&
      bypass_sample->encoded[2] == 0xff && bypass_sample->encoded[3] == 0xff,
      "duration 82 stores the adjacent-sentinel UINT32 exactly");
check(id(next_bypass_change_in).state == "49710d6h28m14s", "UINT32 duration adjacent to sentinel remains exact");
bus.receive(81, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff});
fan_sample = id(comfoair).get_raw_state({81,true,0,0});
check(fan_sample != nullptr && fan_sample->value.raw == 0xffffffffu &&
      fan_sample->encoded[0] == 0xff && fan_sample->encoded[3] == 0xff,
      "all-ones sentinel is stored exactly, not as zero or absence");
check(id(next_fan_change_in).state == "n/a", "all-ones duration sentinel means no scheduled change");
check(id(next_fan_change_in_raw).get_raw_state() > 0,
      "sentinel is not filtered out of the existing raw publication");
const zehnder_comfoair_q::RawStateSample bypass_snapshot = *bypass_sample;
const uint32_t fan_raw_before_malformed = fan_raw_publishes;
const uint32_t fan_text_before_malformed = fan_text_publishes;
const uint32_t bypass_raw_before_malformed = bypass_raw_publishes;
const uint32_t bypass_text_before_malformed = bypass_text_publishes;
bus.receive(82, std::vector<uint8_t>{1, 2, 3});
check(id(next_bypass_change_in).state == "49710d6h28m14s", "malformed duration does not replace real state");
const auto *bypass_after_malformed = id(comfoair).get_raw_state({82,true,0,0});
check(bypass_after_malformed != nullptr && same_raw_sample(bypass_snapshot, *bypass_after_malformed),
      "malformed duration leaves the entire prior sample, origin and timestamp intact");
check(fan_raw_publishes == fan_raw_before_malformed &&
      fan_text_publishes == fan_text_before_malformed &&
      bypass_raw_publishes == bypass_raw_before_malformed &&
      bypass_text_publishes == bypass_text_before_malformed,
      "malformed duration does not republish either entity");
check(bus.sent.empty(), "duration PDO feedback is read-only");

// Wrong-width duration frames must leave the stored sample and both published
// representations intact. Width 9 is outside classic CAN and stays in the pure
// codec/store tests rather than the fixed 8-byte test bus buffer.
bus.receive(82, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x80});
check(id(next_bypass_change_in_raw).get_raw_state() == 2147483648.0f &&
      id(next_bypass_change_in).state == "24855d3h14m8s",
      "UINT32 duration raw boundary and formatted text stay exact");
const auto *bypass_before_widths = id(comfoair).get_raw_state({82,true,0,0});
const zehnder_comfoair_q::RawStateSample bypass_widths_snapshot = *bypass_before_widths;
const float bypass_widths_published = id(next_bypass_change_in_raw).get_raw_state();
const uint32_t fan_raw_before_widths = fan_raw_publishes;
const uint32_t fan_text_before_widths = fan_text_publishes;
const uint32_t bypass_raw_before_widths = bypass_raw_publishes;
const uint32_t bypass_text_before_widths = bypass_text_publishes;
for (size_t width = 0; width <= 8; width++) {
  if (width == 4) continue;
  bus.receive(82, std::vector<uint8_t>(width, 0x11));
  const auto *current = id(comfoair).get_raw_state({82,true,0,0});
  check(current != nullptr && same_raw_sample(bypass_widths_snapshot, *current),
        "wrong-width duration preserves the entire stored sample, origin and timestamp");
  check(id(next_bypass_change_in_raw).get_raw_state() == bypass_widths_published &&
        id(next_bypass_change_in).state == "24855d3h14m8s",
        "wrong-width duration preserves both raw and formatted state");
  check(fan_raw_publishes == fan_raw_before_widths &&
        fan_text_publishes == fan_text_before_widths &&
        bypass_raw_publishes == bypass_raw_before_widths &&
        bypass_text_publishes == bypass_text_before_widths,
        "wrong-width duration does not republish either entity");
}
check(bus.sent.empty(), "duration PDO feedback is read-only");

// The component receive entry enforces the same frame class and identity as the
// production filtered route for direct callers, without changing the store.
const auto *fan_before_direct_rejections = id(comfoair).get_raw_state({81,true,0,0});
const zehnder_comfoair_q::RawStateSample fan_direct_snapshot = *fan_before_direct_rejections;
const uint32_t fan_raw_before_direct = fan_raw_publishes;
const uint32_t fan_text_before_direct = fan_text_publishes;
check(id(comfoair).receive_pdo(81, std::vector<uint8_t>{0, 0, 0, 0},
                               (81u << 14) | 0x41, true, true) ==
          zehnder_comfoair_q::PdoReceiveResult::REJECTED_FRAME,
      "direct receive rejects an RTR frame");
check(id(comfoair).receive_pdo(81, std::vector<uint8_t>{0, 0, 0, 0},
                               (81u << 14) | 0x41, false, false) ==
          zehnder_comfoair_q::PdoReceiveResult::REJECTED_FRAME,
      "direct receive rejects a standard (non-extended) frame");
check(id(comfoair).receive_pdo(81, std::vector<uint8_t>{0, 0, 0, 0},
                               (81u << 14) | 0x01, true, false) ==
          zehnder_comfoair_q::PdoReceiveResult::REJECTED_FRAME,
      "direct receive rejects a frame outside the established PDO filter");
check(id(comfoair).receive_pdo(82, std::vector<uint8_t>{0, 0, 0, 0},
                               (81u << 14) | 0x41, true, false) ==
          zehnder_comfoair_q::PdoReceiveResult::REJECTED_FRAME,
      "direct receive rejects a frame whose identity disagrees with the endpoint");
check(id(comfoair).get_raw_state({81,true,0,0}) != nullptr &&
      same_raw_sample(fan_direct_snapshot, *id(comfoair).get_raw_state({81,true,0,0})) &&
      id(comfoair).get_raw_state({82,true,0,0}) != nullptr,
      "direct receive rejections leave stored samples untouched");
check(fan_raw_publishes == fan_raw_before_direct && fan_text_publishes == fan_text_before_direct,
      "direct receive rejections do not republish duration entities");
check(bus.sent.empty(), "direct receive rejections send no commands");

for (const auto &entry : std::vector<std::pair<std::vector<uint8_t>, float>>{
         {{0, 0}, 0}, {{0x2c, 0x01}, 300}, {{0xff, 0xff}, 65535}}) {
  bus.receive(226, entry.first);
  check(id(modulated_fan_speed).state == entry.second, "modulated speed is independent UINT16 diagnostic state");
}
bus.receive(226, std::vector<uint8_t>{1});
check(id(modulated_fan_speed).state == 65535 && bus.sent.empty(),
      "malformed modulated speed cannot change state or send commands");

for (const auto &entry : std::vector<std::pair<std::vector<uint8_t>, std::string>>{
         {{0, 0, 0, 0, 0, 0, 0, 0}, "0x0000000000000000: unavailable"},
         {{0, 0, 0, 0, 0, 0x20, 0, 0}, "0x0000200000000000: None"},
         {{0, 2, 0, 0, 0, 0x20, 0, 0}, "0x0000200000000200: FrostProtection"},
         {{0xa0, 0, 0, 0, 0, 0x20, 0x40, 0}, "0x00402000000000a0: NoiseGuard, CO2ZoneX8"},
         {{0, 0, 0, 0, 0, 0x20, 0, 0x80}, "0x8000200000000000: Unknown(bit 63)"}}) {
  bus.receive(230, entry.first);
  check(id(airflow_constraints).state == entry.second,
        "constraints retain all bits and interpret validity, grouped reasons and high/unknown bits");
}
bus.receive(230, std::vector<uint8_t>{1});
check(id(airflow_constraints).state == "0x8000200000000000: Unknown(bit 63)" && bus.sent.empty(),
      "malformed constraints preserve state and feedback sends no commands");

// Property SET coverage moves to test_commands.py's fresh canonical fixtures:
// actual five UI bindings, exact enum/U16 bytes, admission, local rejection,
// requested preferences/restore, terminal credit consumption and raw isolation.
// Do not assume unchecked unlimited sends inside this legacy timer scenario.
bus.sent.clear();

// The reporter's polling workaround: no lambda means update is a no-op.
id(temperature_profile).update();
check(!id(temperature_profile).has_state(), "polling must not invent a temperature profile");
check(bus.sent.empty(), "polling must not send profile commands");

const auto requested_profile_initial =
    id(temperature_profile_mode_requested).current_option();
check(requested_profile_initial == "Adaptive",
      "requested profile mode has the actual product initial value");
for (uint8_t mode : {uint8_t(0), uint8_t(1), uint8_t(2)}) {
  const char *names[] = {"Normal", "Cool", "Warm"};
  bus.receive(67, mode);
  check(id(temperature_profile).state == names[mode], "profile PDO updates the sensor");
  check(id(temperature_profile_select).current_option() == names[mode],
        "profile PDO updates the select");
  check(id(temperature_profile_mode_requested).current_option() ==
            requested_profile_initial,
        "Normal/Cool/Warm feedback is independent of requested profile mode");
}
check(bus.sent.empty(), "profile feedback must not write to CAN");
id(temperature_profile).update();
check(id(temperature_profile).state == "Warm" && bus.sent.empty(),
      "polling after a PDO must preserve the device's profile");

bus.receive(65, 1);
check(id(comfoair_fan).state && id(comfoair_fan).speed == 1 && bus.sent.empty(),
      "first nonzero fan PDO before any mode PDO must update without sending commands");

// Exercise both PDO orders and all fan levels, including ON/OFF transitions.
for (bool mode_first : {false, true}) {
  for (uint8_t level : {uint8_t(0), uint8_t(1), uint8_t(3), uint8_t(2), uint8_t(0)}) {
    bus.sent.clear();
    if (mode_first)
      bus.receive(49, 1);  // Manual (limited)
    bus.receive(65, level);
    if (!mode_first)
      bus.receive(49, 1);
    check(id(comfoair_fan).state == (level != 0), "fan PDO updates ON/OFF state");
    if (level != 0)
      check(id(comfoair_fan).speed == level, "fan PDO updates speed");
    check(bus.sent.empty(), "fan/mode feedback must not change the unit's mode or level");
  }
}

// Issue #110: changing the fan level in permanent manual mode starts preset timer 1,
// so PDO 49 reports 1 while the manual-mode instance (PDO 56) is still active.
bus.receive(56, 255);
bus.receive(49, 5);
check(id(operating_mode).state == "Manual (permanent)", "PDO 49 = 5 is permanent manual mode");
bus.receive(56, 1);
bus.sent.clear();
auto issue_call = id(fan_level_select).make_call();
issue_call.set_option("High");
issue_call.perform();
check(id(operating_mode).state == "Manual (permanent)" && bus.sent.size() == 2 && bus.sent[1].data[6] == 3,
      "fan selection in permanent manual mode sends the level timer");
bus.receive(65, 3);
bus.receive(49, 1);
bus.receive(81, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff});
check(id(operating_mode).state == "Manual (permanent)" && id(next_fan_change_in).state == "n/a",
      "PDO 49 = 1 with manual mode active and no countdown stays permanent");
bus.receive(56, 255);
check(id(operating_mode).state == "Manual (limited)", "PDO 49 = 1 without manual mode is limited manual");
bus.receive(49, 1);
bus.receive(56, 1);
check(id(operating_mode).state == "Manual (permanent)",
      "late manual-mode feedback refines an already-published PDO 49 = 1");
bus.receive(56, 255);
bus.receive(49, 255);
bus.receive(65, 0);

// Timer/Auto/balance/fan/climate controls now use bounded admission/credits.
// Their actual UI, guards, order, 1s decisions, partial transport and preferences
// are exercised in fresh normal test_timer_commands.py fixtures, not unchecked
// immediate-send assumptions inside this unrelated PDO regression scenario.
bus.sent.clear();

// Every migrated binding uses the actual transport/store route in this build.
struct ExpectedPdo { uint16_t endpoint; zehnder_comfoair_q::PdoType type; unsigned width; };
const ExpectedPdo migrated[] = {
    {16, zehnder_comfoair_q::PdoType::UINT8, 1},
    {49, zehnder_comfoair_q::PdoType::UINT8, 1},
    {54, zehnder_comfoair_q::PdoType::UINT8, 1},
    {55, zehnder_comfoair_q::PdoType::UINT8, 1},
    {56, zehnder_comfoair_q::PdoType::UINT8, 1},
    {65, zehnder_comfoair_q::PdoType::UINT8, 1},
    {66, zehnder_comfoair_q::PdoType::UINT8, 1},
    {67, zehnder_comfoair_q::PdoType::UINT8, 1},
    {81, zehnder_comfoair_q::PdoType::UINT32, 4},
    {82, zehnder_comfoair_q::PdoType::UINT32, 4},
    {117, zehnder_comfoair_q::PdoType::UINT8, 1},
    {118, zehnder_comfoair_q::PdoType::UINT8, 1},
    {119, zehnder_comfoair_q::PdoType::UINT16, 2},
    {120, zehnder_comfoair_q::PdoType::UINT16, 2},
    {121, zehnder_comfoair_q::PdoType::UINT16, 2},
    {122, zehnder_comfoair_q::PdoType::UINT16, 2},
    {128, zehnder_comfoair_q::PdoType::UINT16, 2},
    {129, zehnder_comfoair_q::PdoType::UINT16, 2},
    {130, zehnder_comfoair_q::PdoType::UINT16, 2},
    {192, zehnder_comfoair_q::PdoType::UINT16, 2},
    {209, zehnder_comfoair_q::PdoType::INT16, 2},
    {210, zehnder_comfoair_q::PdoType::BOOL, 1},
    {211, zehnder_comfoair_q::PdoType::BOOL, 1},
    {212, zehnder_comfoair_q::PdoType::INT16, 2},
    {213, zehnder_comfoair_q::PdoType::UINT16, 2},
    {214, zehnder_comfoair_q::PdoType::UINT16, 2},
    {215, zehnder_comfoair_q::PdoType::UINT16, 2},
    {216, zehnder_comfoair_q::PdoType::UINT16, 2},
    {217, zehnder_comfoair_q::PdoType::UINT16, 2},
    {218, zehnder_comfoair_q::PdoType::UINT16, 2},
    {220, zehnder_comfoair_q::PdoType::INT16, 2},
    {221, zehnder_comfoair_q::PdoType::INT16, 2},
    {225, zehnder_comfoair_q::PdoType::UINT8, 1},
    {226, zehnder_comfoair_q::PdoType::UINT16, 2},
    {227, zehnder_comfoair_q::PdoType::UINT8, 1},
    {230, zehnder_comfoair_q::PdoType::UINT64, 8},
    {274, zehnder_comfoair_q::PdoType::INT16, 2},
    {275, zehnder_comfoair_q::PdoType::INT16, 2},
    {276, zehnder_comfoair_q::PdoType::INT16, 2},
    {277, zehnder_comfoair_q::PdoType::INT16, 2},
    {278, zehnder_comfoair_q::PdoType::INT16, 2},
    {290, zehnder_comfoair_q::PdoType::UINT8, 1},
    {291, zehnder_comfoair_q::PdoType::UINT8, 1},
    {292, zehnder_comfoair_q::PdoType::UINT8, 1},
    {293, zehnder_comfoair_q::PdoType::UINT8, 1},
    {294, zehnder_comfoair_q::PdoType::UINT8, 1}
};
for (const auto &expected : migrated) {
  bus.receive(expected.endpoint, std::vector<uint8_t>(expected.width,0));
  const auto *sample = id(comfoair).get_raw_state({expected.endpoint,true,0,0});
  check(sample && sample->type == expected.type && sample->encoded_length == expected.width && sample->value.raw == 0,
        "all46 real selected receive bindings commit their declared exact type/width");
}
check(bus.sent.empty(), "all46 telemetry and stored-only serving do not send controls");
bus.receive(230,std::vector<uint8_t>{255,255,255,255,255,255,255,255});
const auto *wide = id(comfoair).get_raw_state({230,true,0,0});
check(wide && wide->value.raw == UINT64_MAX, "optional230 exact all-bits raw store");
const float power_before_wide = id(power).state;
check(wide && !zehnder_comfoair_q::serve_pdo_sensor(id(comfoair), id(power), {230,true,0,0}, wide->received_ms, wide->commit_id) &&
      (id(power).state == power_before_wide || (std::isnan(id(power).state) && std::isnan(power_before_wide))),
      "wide float serving refuses silent rounding");
check(wide && zehnder_comfoair_q::serve_pdo_text(id(comfoair), id(airflow_constraints), {230,true,0,0}, wide->received_ms, wide->commit_id) &&
      id(airflow_constraints).state == "18446744073709551615", "optional exact decimal text serving retains UINT64_MAX");
check(wide && !zehnder_comfoair_q::serve_pdo_text(id(comfoair), id(airflow_constraints), {230,true,0,0}, wide->received_ms+1, wide->commit_id),
      "stored-only serving rejects a different event timestamp");
bus.receive(49,255);
bus.receive(65,0);
bus.sent.clear();
