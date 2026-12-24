using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto &reader = *id(reported_settings);
ZehnderComfoAirRead::Sample sample;
check(!reader.copy_reported({1, 1, 1, 1}, sample) &&
      !reader.copy_reported({1, 0x1c, 1, 3}, sample) &&
      !reader.copy_reported({1, 0x01, 1, 6}, sample),
      "node, existing reported and VERSION sources are absent before reads");
check(bus.sent.empty() && bus.requests.empty(),
      "composed reader has no startup, boot or polling TX");

check(reader.request({1, 1, 1, 1}, RmiGetType::ACTUAL),
      "explicit NODE GET in composed reader");
auto request_id = bus.sent.back().can_id;
bus.receive_frame(make_rmi_response_expectation(request_id), {0x42});
check(reader.copy_reported({1, 1, 1, 1}, sample) &&
      sample.source == ReadSource{1, 1, 1, 1} &&
      sample.representation == Representation::UINT8 && sample.value.raw == 0x42,
      "NODE source stays exact alongside existing selections");

check(reader.request({1, 0x1c, 1, 3}, RmiGetType::ACTUAL),
      "explicit existing reported-settings GET");
request_id = bus.sent.back().can_id;
bus.receive_frame(make_rmi_response_expectation(request_id), {0x34, 0x12});
check(reader.copy_reported({1, 0x1c, 1, 3}, sample) &&
      sample.source == ReadSource{1, 0x1c, 1, 3} &&
      sample.representation == Representation::UINT16 && sample.value.raw == 0x1234,
      "existing reported-settings exact source remains intact");
check(id(filter_lifetime_reported).state == 4660.0f,
      "existing reported-settings serving callback still runs");

check(reader.request({1, 0x01, 1, 6}, RmiGetType::ACTUAL),
      "explicit existing VERSION GET");
request_id = bus.sent.back().can_id;
bus.receive_frame(make_rmi_response_expectation(request_id), {0x78, 0x56, 0x34, 0x12});
check(reader.copy_reported({1, 0x01, 1, 6}, sample) &&
      sample.source == ReadSource{1, 0x01, 1, 6} &&
      sample.representation == Representation::VERSION &&
      sample.value.raw == 0x12345678 && sample.length == 4,
      "existing VERSION exact source remains intact");
check(id(version_01_01_06_raw).state == "12345678",
      "existing VERSION serving callback still runs");

check(reader.copy_reported({1, 1, 1, 1}, sample) && sample.value.raw == 0x42,
      "node source survives later reported/VERSION commits");
check(reader.copy_reported({1, 0x1c, 1, 3}, sample) && sample.value.raw == 0x1234,
      "reported source survives later VERSION and node access");
check(reader.copy_reported({1, 0x01, 1, 6}, sample) && sample.value.raw == 0x12345678,
      "VERSION source survives later entity-free access");
const auto sent_before_copy = bus.sent.size();
reader.copy_reported({1, 1, 1, 1}, sample);
reader.copy_reported({1, 0x1c, 1, 3}, sample);
reader.copy_reported({1, 0x01, 1, 6}, sample);
check(bus.sent.size() == sent_before_copy && bus.requests.empty(),
      "composition copies emit no TX and create no PDO request");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
