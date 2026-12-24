using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *readcore = id(reported_settings);
constexpr uint16_t kPairGroup = @PAIR_INDEX@;
ZehnderComfoAirRead::Sample sample;
check(!readcore->copy_reported({1, 1, 1, 20}, sample) &&
      !readcore->copy_reported({1, 26, 1, 4}, sample) &&
      !readcore->copy_reported({1, 0x1c, 1, 3}, sample) &&
      !readcore->copy_reported({1, 0x01, 1, 6}, sample),
      "pair and existing settings/VERSION sources are absent before reads");
check(bus.sent.empty() && bus.requests.empty(),
      "composed pair reader has no production boot/poll traffic");

const uint32_t pair_response = grouped_read_test::request_pair(readcore, bus, kPairGroup);
grouped_read_test::reply_pair(readcore, bus, kPairGroup, pair_response,
                              "Alpha", "Beta", "pair in composed reader");

check(readcore->request({1, 0x1c, 1, 3}, RmiGetType::ACTUAL),
      "explicit existing reported-settings GET beside the pair");
auto request_id = bus.sent.back().can_id;
bus.receive_frame(make_rmi_response_expectation(request_id), {0x34, 0x12});
check(readcore->copy_reported({1, 0x1c, 1, 3}, sample) &&
      sample.source == ReadSource{1, 0x1c, 1, 3} &&
      sample.representation == Representation::UINT16 && sample.value.raw == 0x1234,
      "existing reported-settings exact source remains intact");
check(id(filter_lifetime_reported).state == 4660.0f,
      "existing reported-settings serving callback still runs");

check(readcore->request({1, 0x01, 1, 6}, RmiGetType::ACTUAL),
      "explicit existing VERSION GET beside the pair");
request_id = bus.sent.back().can_id;
bus.receive_frame(make_rmi_response_expectation(request_id), {0x78, 0x56, 0x34, 0x12});
check(readcore->copy_reported({1, 0x01, 1, 6}, sample) &&
      sample.source == ReadSource{1, 0x01, 1, 6} &&
      sample.representation == Representation::VERSION &&
      sample.value.raw == 0x12345678 && sample.length == 4,
      "existing VERSION exact source remains intact");
check(id(version_01_01_06_raw).state == "12345678",
      "existing VERSION serving callback still runs");

check(readcore->copy_reported({1, 1, 1, 20}, sample) &&
      sample.source == ReadSource{1, 1, 1, 20} &&
      sample.representation == Representation::TEXT &&
      sample.text_length == 5 && sample.length == 6 &&
      sample.encoded[0] == 'A' && sample.encoded[5] == 0,
      "first pair member survives existing settings/VERSION requests");
check(readcore->copy_reported({1, 26, 1, 4}, sample) &&
      sample.source == ReadSource{1, 26, 1, 4} &&
      sample.representation == Representation::TEXT &&
      sample.text_length == 4 && sample.length == 5 &&
      sample.encoded[0] == 'B' && sample.encoded[4] == 0,
      "second pair member survives existing settings/VERSION requests");
check(readcore->copy_reported({1, 0x1c, 1, 3}, sample) &&
      sample.value.raw == 0x1234 &&
      readcore->copy_reported({1, 0x01, 1, 6}, sample) &&
      sample.value.raw == 0x12345678,
      "existing reported/VERSION sources remain independent of the pair");
const auto sent_before_copy = bus.sent.size();
readcore->copy_reported({1, 1, 1, 20}, sample);
readcore->copy_reported({1, 26, 1, 4}, sample);
readcore->copy_reported({1, 0x1c, 1, 3}, sample);
readcore->copy_reported({1, 0x01, 1, 6}, sample);
check(bus.sent.size() == sent_before_copy && bus.requests.empty(),
      "composed pair and existing copies emit no TX or PDO request");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);