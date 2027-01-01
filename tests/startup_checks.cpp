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
auto same_raw_sample = [](const zehnder_comfoair_q::PdoStateSample &left,
                          const zehnder_comfoair_q::PdoStateSample &right) {
  if (left.commit_id != right.commit_id || left.identity.endpoint != right.identity.endpoint || left.identity.node != right.identity.node || left.identity.group != right.identity.group || left.identity.any_node != right.identity.any_node || left.representation != right.representation ||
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

// Literal payloads reconstruct through the actual component's public CAN boundary.
uint32_t previous_sequence = 0;
const uint32_t expected_command_ids[] = {0x1f03006au, 0x1f05406au, 0x1f07406au,
                                         0x1f01406au, 0x1f03006au};
size_t command_case = 0;
for (size_t length : {8u, 9u, 14u, 15u, 4u}) {
  std::vector<uint8_t> payload(length);
  for (size_t i = 0; i < length; i++)
    payload[i] = uint8_t(0x20 + i);
  bus.sent.clear();
  id(comfoair).send_command(payload);
  const bool fragmented = length > 8;
  check(bus.sent.size() == (fragmented ? (length + 6) / 7 : 1), "command frame count respects 8/7 byte boundaries");
  if (bus.sent.empty()) continue; // Report the missing frames rather than dereferencing front().
  std::vector<uint8_t> reconstructed;
  for (size_t i = 0; i < bus.sent.size(); i++) {
    const auto &frame = bus.sent[i];
    check(frame.use_extended_id && !frame.remote_transmission_request,
          "commands use extended data frames, not RTR");
    check(frame.can_id == bus.sent.front().can_id && (frame.can_id & 0x3f) == 0x2a &&
          ((frame.can_id >> 6) & 0x3f) == 1 && ((frame.can_id >> 14) & 1) == fragmented,
          "command fragments share destination, local node, sequence and fragmentation flag");
    check(frame.can_id == expected_command_ids[command_case],
          "command identifier keeps the exact literal base, request, sequence, multi and node bits");
    if (fragmented)
      check(frame.data[0] == (i | (i + 1 == bus.sent.size() ? 0x80 : 0)),
            "only the final fragment has its final marker");
    reconstructed.insert(reconstructed.end(), frame.data + (fragmented ? 1 : 0),
                         frame.data + frame.can_data_length_code);
  }
  check(reconstructed == payload, "all payload bytes survive CAN fragmentation in order");
  const auto sequence = (bus.sent.front().can_id >> 17) & 3;
  if (length != 8)
    check(sequence == ((previous_sequence + 1) & 3), "command sequence advances and wraps modulo four");
  previous_sequence = sequence;
  command_case++;
}
bus.sent.clear();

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
// Existing production BOOL bindings 210/211 (Heating/Cooling Season): any
// non-zero wire byte normalizes to canonical true and refreshes both the exact
// store and the real on_pdo serving entities without transmitting.
bus.receive(210, std::vector<uint8_t>{0xff});
const auto *heating_ff = id(comfoair).get_raw_state({210,true,0,0});
check(heating_ff != nullptr && heating_ff->representation == zehnder_comfoair_q::Representation::BOOL &&
      heating_ff->value.raw == 1 && !heating_ff->value.is_signed &&
      heating_ff->encoded_length == 1 && heating_ff->encoded[0] == 0xff &&
      heating_ff->origin.can_id == ((210u << 14) | 0x41) && heating_ff->commit_id != 0,
      "PDO 210 ff stores canonical BOOL true with the original byte and origin");
check(id(heating_season_raw).get_raw_state() == 1 && id(heating_season).state,
      "PDO 210 ff publishes Heating Season true through production serving");
bus.receive(211, std::vector<uint8_t>{0x02});
const auto *cooling_two = id(comfoair).get_raw_state({211,true,0,0});
check(cooling_two != nullptr && cooling_two->representation == zehnder_comfoair_q::Representation::BOOL &&
      cooling_two->value.raw == 1 && cooling_two->encoded_length == 1 &&
      cooling_two->encoded[0] == 0x02,
      "PDO 211 02 stores canonical BOOL true with the original byte");
check(id(cooling_season_raw).get_raw_state() == 1 && id(cooling_season).state,
      "PDO 211 02 publishes Cooling Season true through production serving");
bus.receive(210, std::vector<uint8_t>{0x00});
check(id(heating_season_raw).get_raw_state() == 0 && !id(heating_season).state,
      "PDO 210 00 publishes Heating Season false");
const auto *heating_before_malformed = id(comfoair).get_raw_state({210,true,0,0});
const zehnder_comfoair_q::PdoStateSample heating_snapshot = *heating_before_malformed;
bus.receive(210, std::vector<uint8_t>{0x01, 0x02});
const auto *heating_after_malformed = id(comfoair).get_raw_state({210,true,0,0});
check(heating_after_malformed != nullptr &&
      same_raw_sample(heating_snapshot, *heating_after_malformed) &&
      !id(heating_season).state,
      "wrong-width BOOL frame retains last-good store and published state");
check(bus.sent.empty(), "BOOL 210/211 feedback publishes without transmitting");
bus.receive(276, std::vector<uint8_t>{0x85, 0xff}); // -123 raw; configured app raw/10 presentation
check(std::abs(id(outdoor_air_temp).state + 12.3f) < 0.001f, "INT16 PDO preserves negative raw/10 application presentation");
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
check(fan_sample != nullptr && fan_sample->representation == zehnder_comfoair_q::Representation::UINT32 &&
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
check(id(next_fan_change_in).state == "24855d3h14m8s", "UINT32 above INT32_MAX keeps exact application duration text");
check(id(next_fan_change_in_raw).get_raw_state() == 2147483648.0f,
      "UINT32 duration above INT32_MAX keeps the exact raw boundary");
check(fan_raw_publishes == fan_raw_before_valid + 1 &&
      fan_text_publishes == fan_text_before_valid + 1,
      "a stored duration publishes each existing entity exactly once");
check(fan_sample != nullptr && fan_sample->commit_id != 0,
      "duration 81 stores a nonzero accepted commit identity");
const zehnder_comfoair_q::PdoStateSample first_fan_snapshot = *fan_sample;
bus.receive(81, std::vector<uint8_t>{0x00, 0x00, 0x00, 0x80});
const auto *repeated_fan = id(comfoair).get_raw_state({81,true,0,0});
check(repeated_fan != nullptr && repeated_fan->value.raw == 0x80000000u &&
      repeated_fan->commit_id == first_fan_snapshot.commit_id + 1,
      "repeated identical duration receive gets a fresh accepted commit identity");
check(first_fan_snapshot.commit_id != 0 && first_fan_snapshot.value.raw == 0x80000000u,
      "copied duration snapshot retains its original identity and value");
check(id(comfoair).get_raw_state({82,true,0,0}) == nullptr,
      "duration 82 stays absent while only 81 has been received");
bus.receive(82, std::vector<uint8_t>{0xfe, 0xff, 0xff, 0xff});
const auto *bypass_sample = id(comfoair).get_raw_state({82,true,0,0});
check(bypass_sample != nullptr && bypass_sample->value.raw == 0xfffffffeu &&
      bypass_sample->encoded_length == 4 &&
      bypass_sample->encoded[0] == 0xfe && bypass_sample->encoded[1] == 0xff &&
      bypass_sample->encoded[2] == 0xff && bypass_sample->encoded[3] == 0xff,
      "duration 82 stores the all-ones-adjacent UINT32 exactly");
check(id(next_bypass_change_in).state == "49710d6h28m14s", "UINT32 adjacent to all-ones keeps exact application duration text");

// Serving reentry: an entity callback receives the outer stored sample and
// triggers a nested real RX commit. The callback-owned snapshot, all event
// callbacks and the outer formatted publication must retain the outer event
// identity/value while the exact store advances to the nested commit.
static bool reentry_active = false;
static bool reentry_outer_seen = false;
static zehnder_comfoair_q::PdoStateSample reentry_outer_sample;
static uint64_t reentry_nested_commit_id = 0;
id(next_fan_change_in_raw).add_on_raw_state_callback([](float) {
  if (!reentry_active)
    return;
  reentry_active = false;
  const auto *current = id(comfoair).get_raw_state({81,true,0,0});
  if (current == nullptr)
    return;
  reentry_outer_sample = *current;
  reentry_outer_seen = true;
  id(test_bus).receive(81, std::vector<uint8_t>{9, 0, 0, 0});
  const auto *nested = id(comfoair).get_raw_state({81,true,0,0});
  if (nested != nullptr)
    reentry_nested_commit_id = nested->commit_id;
});
reentry_active = true;
bus.receive(81, std::vector<uint8_t>{7, 0, 0, 0});
check(reentry_outer_seen && reentry_outer_sample.value.raw == 7 &&
      reentry_outer_sample.commit_id != 0 &&
      reentry_outer_sample.identity.endpoint == 81,
      "reentrant duration callback observes the outer event sample identity");
check(reentry_nested_commit_id == reentry_outer_sample.commit_id + 1,
      "nested real RX during duration publication allocates the next identity");
const auto *reentrant_final = id(comfoair).get_raw_state({81,true,0,0});
check(reentrant_final != nullptr && reentrant_final->value.raw == 9 &&
      reentrant_final->commit_id == reentry_nested_commit_id,
      "nested real RX replaces stored state while callback snapshot keeps outer identity");
check(id(next_fan_change_in).state == "7s",
      "outer formatted duration keeps its own event value through reentry");

bus.receive(81, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff});
fan_sample = id(comfoair).get_raw_state({81,true,0,0});
check(fan_sample != nullptr && fan_sample->value.raw == 0xffffffffu &&
      fan_sample->encoded[0] == 0xff && fan_sample->encoded[3] == 0xff,
      "all-ones UINT32 is stored exactly, not as zero or absence");
check(id(next_fan_change_in).state == "n/a", "application duration presentation renders all-ones as n/a");
check(id(next_fan_change_in_raw).get_raw_state() > 0,
      "all-ones UINT32 is not filtered out of the existing raw publication");
const zehnder_comfoair_q::PdoStateSample bypass_snapshot = *bypass_sample;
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
const zehnder_comfoair_q::PdoStateSample bypass_widths_snapshot = *bypass_before_widths;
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
const zehnder_comfoair_q::PdoStateSample fan_direct_snapshot = *fan_before_direct_rejections;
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
                               (81u << 14) | 0x41 | 0x10000000u, true, false) ==
          zehnder_comfoair_q::PdoReceiveResult::REJECTED_FRAME,
      "direct receive rejects a frame with identifier bit 28 set");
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
        "configured constraints text retains exact hex and application bit-label presentation");
}
bus.receive(230, std::vector<uint8_t>{1});
check(id(airflow_constraints).state == "0x8000200000000000: Unknown(bit 63)" && bus.sent.empty(),
      "malformed constraints preserve state and feedback sends no commands");

for (const auto &entry : std::vector<std::pair<float, std::vector<uint8_t>>>{
         {300, {0x03, 0x1c, 0x01, 0x03, 0x2c, 0x01}},
         {0, {0x03, 0x1c, 0x01, 0x03, 0, 0}},
         {65535, {0x03, 0x1c, 0x01, 0x03, 0xff, 0xff}}}) {
  bus.sent.clear();
  auto call = id(filter_lifetime_requested).make_call();
  call.set_value(entry.first);
  call.perform();
  check(bus.sent.size() == 1 &&
        std::vector<uint8_t>(bus.sent[0].data, bus.sent[0].data + bus.sent[0].can_data_length_code) == entry.second &&
        id(filter_lifetime_requested).state == entry.first,
        "explicit filter lifetime uses exact little-endian UINT16 property bytes");
}
for (float invalid : {-1.0f, 300.5f, 65536.0f, NAN, INFINITY}) {
  bus.sent.clear();
  auto call = id(filter_lifetime_requested).make_call();
  call.set_value(invalid);
  call.perform();
  check(bus.sent.empty() && id(filter_lifetime_requested).state == 65535,
        "invalid lifetime does not send a command or replace requested state");
  check(!id(comfoair).set_filter_lifetime(invalid) && bus.sent.empty(),
        "direct lifetime API also validates values at its boundary");
}
id(comfoair).set_temperature_passive(zehnder_comfoair_q::OAO_ON);
check(bus.sent.size() == 1 &&
      std::vector<uint8_t>(bus.sent[0].data, bus.sent[0].data + bus.sent[0].can_data_length_code) ==
          std::vector<uint8_t>({0x03, 0x1d, 0x01, 0x04, 0x02}),
      "existing UINT8 property writes remain unchanged");
bus.sent.clear();

for (const auto &entry : std::vector<std::pair<std::string, uint8_t>>{{"Adaptive", 0}, {"Fixed", 1}}) {
  bus.sent.clear();
  auto call = id(temperature_profile_mode_requested).make_call();
  call.set_option(entry.first);
  call.perform();
  check(bus.sent.size() == 1 &&
        std::vector<uint8_t>(bus.sent[0].data, bus.sent[0].data + bus.sent[0].can_data_length_code) ==
            std::vector<uint8_t>({0x03, 0x1d, 0x01, 0x08, entry.second}) &&
        id(temperature_profile_mode_requested).current_option() == entry.first,
        "profile mode writes its UINT8 property, not a Normal/Cool/Warm timer");
}
bus.sent.clear();
auto invalid_mode = id(temperature_profile_mode_requested).make_call();
invalid_mode.set_option("External setpoint");
invalid_mode.perform();
check(bus.sent.empty(), "unverified external-setpoint mode is not exposed");

// The reporter's polling workaround: no lambda means update is a no-op.
id(temperature_profile).update();
check(!id(temperature_profile).has_state(), "polling must not invent a temperature profile");
check(bus.sent.empty(), "polling must not send profile commands");

// PDO 65 feedback regression from fresh boot/fan-off: legal uint8 bytes
// 4..255 are not mapped fan speeds. They must stay exact raw/text
// presentation and manufacture no fan/select/switch control intent or CAN
// traffic, regardless of clamp behavior in ESPHome's FanCall.
check(!id(comfoair_fan).state && id(comfoair_fan).speed == 0,
      "fresh boot starts with the fan off before PDO 65 feedback");
for (const uint8_t unmapped : {uint8_t(0x04), uint8_t(0x0a), uint8_t(0xff)}) {
  bus.sent.clear();
  bus.requests.clear();
  bus.receive(65, std::vector<uint8_t>{unmapped});
  const auto *sample = id(comfoair).get_raw_state({65, true, 0, 0});
  check(sample != nullptr && sample->representation == zehnder_comfoair_q::Representation::UINT8 &&
        sample->value.raw == unmapped && sample->encoded_length == 1 && sample->encoded[0] == unmapped,
        "fresh-boot PDO 65 unmapped byte keeps exact raw store/bytes");
  check(id(fan_level_raw).get_raw_state() == float(unmapped) &&
        id(fan_level).state == std::to_string(int(unmapped)),
        "fresh-boot PDO 65 unmapped byte stays raw/text presentation");
  check(!id(comfoair_fan).state && id(comfoair_fan).speed == 0,
        "fresh-boot PDO 65 unmapped feedback does not change the fan");
  check(bus.sent.empty() && bus.requests.empty(),
        "fresh-boot PDO 65 0x04/0x0a/0xff feedback causes zero frames/requests");
}

bus.receive(67, 2);
check(id(temperature_profile).state == "Warm", "profile PDO updates the sensor");
check(id(temperature_profile_select).current_option() == "Warm", "profile PDO updates the select");
check(id(temperature_profile_mode_requested).current_option() == "Fixed",
      "Normal/Cool/Warm feedback is independent of requested profile mode");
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

// PDO 65 unmapped feedback from fan-on speed 1 and speed 2 preconditions:
// mapped feedback arms each precondition without traffic, then every legal
// unmapped byte must cause zero outbound frames/requests and leave the fan
// speed/state untouched while the exact raw value and text presentation update.
for (const uint8_t precondition_speed : {uint8_t(1), uint8_t(2)}) {
  bus.sent.clear();
  bus.requests.clear();
  bus.receive(65, std::vector<uint8_t>{precondition_speed});
  check(id(comfoair_fan).state && id(comfoair_fan).speed == precondition_speed &&
        bus.sent.empty() && bus.requests.empty(),
        "mapped PDO 65 feedback arms fan-on speed precondition without commands");
  for (const uint8_t unmapped : {uint8_t(0x04), uint8_t(0x0a), uint8_t(0xff)}) {
    bus.sent.clear();
    bus.requests.clear();
    bus.receive(65, std::vector<uint8_t>{unmapped});
    const auto *sample = id(comfoair).get_raw_state({65, true, 0, 0});
    check(sample != nullptr && sample->value.raw == unmapped &&
          sample->encoded_length == 1 && sample->encoded[0] == unmapped,
          "fan-on PDO 65 unmapped byte keeps exact raw store/bytes");
    check(id(fan_level_raw).get_raw_state() == float(unmapped) &&
          id(fan_level).state == std::to_string(int(unmapped)),
          "fan-on PDO 65 unmapped byte stays raw/text presentation");
    check(id(comfoair_fan).state && id(comfoair_fan).speed == precondition_speed,
          "fan-on PDO 65 unmapped feedback preserves fan state and speed");
    check(bus.sent.empty() && bus.requests.empty(),
          "fan-on speed 1/2 PDO 65 0x04/0x0a/0xff feedback causes zero frames/requests");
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

// Feedback suppression must not suppress genuine user controls.
bus.sent.clear();
auto profile_call = id(temperature_profile_select).make_call();
profile_call.set_option("Cool");
profile_call.perform();
check(bus.sent.size() == 2 && bus.sent[0].data[1] == 0x84 &&
      bus.sent[0].data[3] == 0x03 && bus.sent[1].data[6] == 1,
      "user profile selection sends the Cool timer command");

bus.sent.clear();
auto level_call = id(fan_level_select).make_call();
level_call.set_option("High");
level_call.perform();
check(bus.sent.size() == 2 && bus.sent[0].data[3] == 0x01 &&
      bus.sent[1].data[6] == 3, "user fan selection sends the High timer command");

bus.sent.clear();
id(auto_ventilation).turn_off();
check(bus.sent.size() == 2 && bus.sent[0].data[3] == 0x08,
      "user manual-mode switch still sends a command");
bus.sent.clear();
id(away_mode).turn_on();
check(bus.sent.size() == 2 && bus.sent[0].data[4] == 0x0b,
      "user Away switch still sends a command");

bus.receive(49, 255);  // Auto: no delayed manual-limited workaround in this case.
bus.sent.clear();
auto fan_call = id(comfoair_fan).turn_on();
fan_call.set_speed(1);
fan_call.perform();
check(bus.sent.size() == 4 && bus.sent[0].data[0] == 0x85 &&
      bus.sent[0].data[2] == 0x08 && bus.sent[1].data[2] == 0x01 && bus.sent[3].data[6] == 1,
      "user fan ON/Low still sends Auto and Low commands");
bus.receive(65, 1);
bus.sent.clear();
id(auto_ventilation).turn_on();
check(bus.sent.size() == 2 &&
      std::vector<uint8_t>(bus.sent[0].data, bus.sent[0].data + bus.sent[0].can_data_length_code) == std::vector<uint8_t>({0x85, 0x15, 0x08, 0x01}) &&
      std::vector<uint8_t>(bus.sent[1].data, bus.sent[1].data + bus.sent[1].can_data_length_code) == std::vector<uint8_t>({0x85, 0x15, 0x01, 0x01}),
      "explicit Auto cancels manual mode then the temporary speed override");
bus.sent.clear();
id(comfoair_fan).turn_off().perform();
check(bus.sent.size() == 2 && bus.sent[1].data[6] == 0,
      "user fan OFF still sends Away level");

bus.sent.clear();

// The selected-PDO root registered before connect, and the configured raw
// diagnostic trigger registered during construction before setup connected the
// transport. The registry is now frozen and failed constructions expose
// ESPHome's failed state without changing the active listeners.
check(!id(comfoair).is_failed(), "component with configured raw listeners completed setup");
check(!id(comfoair).get_transport()->reserve_frame_listeners(2),
      "transport listener budget is locked after setup connect");
check(!id(comfoair).configure_frame_listeners(2),
      "root listener configuration is refused after setup connect");
{
  zehnder_comfoair_q::CanFrameTrigger late(id(comfoair).get_transport(), 0, 0, true);
  check(late.is_failed(), "raw trigger construction reports refused locked registration");
  check(bus.sent.empty(), "a failed raw trigger construction sends no frame");
}
{
  zehnder_comfoair_q::CanTransport local_transport;
  check(local_transport.reserve_frame_listeners(0), "local zero listener budget reservation succeeds");
  zehnder_comfoair_q::CanFrameTrigger over_budget(&local_transport, 0, 0, true);
  check(over_budget.is_failed(), "raw trigger construction reports an over-budget refusal");
}
{
  zehnder_comfoair_q::CanTransport local_transport;
  check(local_transport.reserve_frame_listeners(1), "local one listener budget reservation succeeds");
  zehnder_comfoair_q::CanFrameTrigger admitted(&local_transport, 0, 0, true);
  check(!admitted.is_failed(), "raw trigger construction succeeds within the reserved budget");
}
{
  zehnder_comfoair_q::CanFrameTrigger orphan(nullptr, 0, 0, true);
  check(orphan.is_failed(), "raw trigger construction reports a missing parent transport");
}
{
  // Transport connect failure must expose the failed component state, not a
  // silently running unconfigured pipeline.
  zehnder_comfoair_q::ZehnderComfoAirQ orphan_core;
  check(orphan_core.configure_frame_listeners(1), "orphan component reserves its root listener");
  orphan_core.setup();
  check(orphan_core.is_failed(), "transport connect failure marks the component failed");
  check(bus.sent.empty(), "failed transport connect schedules no outbound traffic");
}

// Every migrated binding uses the actual transport/store route in this build.
struct ExpectedPdo { uint16_t endpoint; zehnder_comfoair_q::Representation type; unsigned width; };
const ExpectedPdo migrated[] = {
    {16, zehnder_comfoair_q::Representation::UINT8, 1},
    {49, zehnder_comfoair_q::Representation::UINT8, 1},
    {54, zehnder_comfoair_q::Representation::UINT8, 1},
    {55, zehnder_comfoair_q::Representation::UINT8, 1},
    {56, zehnder_comfoair_q::Representation::UINT8, 1},
    {65, zehnder_comfoair_q::Representation::UINT8, 1},
    {66, zehnder_comfoair_q::Representation::UINT8, 1},
    {67, zehnder_comfoair_q::Representation::UINT8, 1},
    {81, zehnder_comfoair_q::Representation::UINT32, 4},
    {82, zehnder_comfoair_q::Representation::UINT32, 4},
    {117, zehnder_comfoair_q::Representation::UINT8, 1},
    {118, zehnder_comfoair_q::Representation::UINT8, 1},
    {119, zehnder_comfoair_q::Representation::UINT16, 2},
    {120, zehnder_comfoair_q::Representation::UINT16, 2},
    {121, zehnder_comfoair_q::Representation::UINT16, 2},
    {122, zehnder_comfoair_q::Representation::UINT16, 2},
    {128, zehnder_comfoair_q::Representation::UINT16, 2},
    {129, zehnder_comfoair_q::Representation::UINT16, 2},
    {130, zehnder_comfoair_q::Representation::UINT16, 2},
    {192, zehnder_comfoair_q::Representation::UINT16, 2},
    {209, zehnder_comfoair_q::Representation::INT16, 2},
    {210, zehnder_comfoair_q::Representation::BOOL, 1},
    {211, zehnder_comfoair_q::Representation::BOOL, 1},
    {212, zehnder_comfoair_q::Representation::INT16, 2},
    {213, zehnder_comfoair_q::Representation::UINT16, 2},
    {214, zehnder_comfoair_q::Representation::UINT16, 2},
    {215, zehnder_comfoair_q::Representation::UINT16, 2},
    {216, zehnder_comfoair_q::Representation::UINT16, 2},
    {217, zehnder_comfoair_q::Representation::UINT16, 2},
    {218, zehnder_comfoair_q::Representation::UINT16, 2},
    {220, zehnder_comfoair_q::Representation::INT16, 2},
    {221, zehnder_comfoair_q::Representation::INT16, 2},
    {225, zehnder_comfoair_q::Representation::UINT8, 1},
    {226, zehnder_comfoair_q::Representation::UINT16, 2},
    {227, zehnder_comfoair_q::Representation::UINT8, 1},
    {230, zehnder_comfoair_q::Representation::UINT64, 8},
    {274, zehnder_comfoair_q::Representation::INT16, 2},
    {275, zehnder_comfoair_q::Representation::INT16, 2},
    {276, zehnder_comfoair_q::Representation::INT16, 2},
    {277, zehnder_comfoair_q::Representation::INT16, 2},
    {278, zehnder_comfoair_q::Representation::INT16, 2},
    {290, zehnder_comfoair_q::Representation::UINT8, 1},
    {291, zehnder_comfoair_q::Representation::UINT8, 1},
    {292, zehnder_comfoair_q::Representation::UINT8, 1},
    {293, zehnder_comfoair_q::Representation::UINT8, 1},
    {294, zehnder_comfoair_q::Representation::UINT8, 1}
};
for (const auto &expected : migrated) {
  bus.receive(expected.endpoint, std::vector<uint8_t>(expected.width,0));
  const auto *sample = id(comfoair).get_raw_state({expected.endpoint,true,0,0});
  check(sample && sample->representation == expected.type && sample->encoded_length == expected.width && sample->value.raw == 0,
        "all46 real selected receive bindings commit their declared exact type/width");
}
// Group-independent passive receive on the real transport listener for all46:
// rotate representative non-bit0 groups including zero/high-bit; exact group,
// node and full origin survive while production stored-only serving runs.
const uint8_t non_bit0_groups[] = {0, 2, 4, 0x2a, 0x80};
for (size_t i = 0; i < sizeof(migrated) / sizeof(migrated[0]); ++i) {
  const auto &expected = migrated[i];
  const uint8_t group = non_bit0_groups[i % (sizeof(non_bit0_groups) / sizeof(non_bit0_groups[0]))];
  const uint32_t can_id = (uint32_t(expected.endpoint) << 14) | (uint32_t(group) << 6) | 1u;
  bus.receive_with_id(can_id, std::vector<uint8_t>(expected.width, 0));
  const auto *sample = id(comfoair).get_raw_state({expected.endpoint,true,0,0});
  check(sample && sample->representation == expected.type && sample->encoded_length == expected.width &&
        sample->value.raw == 0 && sample->identity.group == group && sample->identity.node == 1 &&
        sample->origin.can_id == can_id && sample->origin.extended && !sample->origin.remote_transmission_request,
        "all46 real selected receive bindings admit non-bit0 groups and retain exact provenance");
}
bus.receive_with_id((276u << 14) | (0x2au << 6) | 1u, std::vector<uint8_t>{0x85, 0xff});
const auto *temperature_group = id(comfoair).get_raw_state({276,true,0,0});
check(temperature_group != nullptr && temperature_group->identity.group == 0x2a &&
      temperature_group->origin.can_id == ((276u << 14) | (0x2au << 6) | 1u) &&
      std::abs(id(outdoor_air_temp).state + 12.3f) < 0.001f,
      "default276 non-bit0 group reaches store and stored-only serving");
bus.receive_with_id((81u << 14) | (0x80u << 6) | 1u, std::vector<uint8_t>{7, 0, 0, 0});
const auto *duration_group = id(comfoair).get_raw_state({81,true,0,0});
check(duration_group != nullptr && duration_group->identity.group == 0x80 &&
      duration_group->origin.can_id == ((81u << 14) | (0x80u << 6) | 1u) &&
      id(next_fan_change_in).state == "7s",
      "duration81 high-bit group reaches store and stored-only serving");
bus.receive_with_id((226u << 14) | (0x2au << 6) | 1u, std::vector<uint8_t>{0x2c, 0x01});
const auto *modulated_group = id(comfoair).get_raw_state({226,true,0,0});
check(modulated_group != nullptr && modulated_group->identity.group == 0x2a &&
      modulated_group->origin.can_id == ((226u << 14) | (0x2au << 6) | 1u) &&
      id(modulated_fan_speed).state == 300,
      "optional226 non-bit0 group reaches store and stored-only serving");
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
