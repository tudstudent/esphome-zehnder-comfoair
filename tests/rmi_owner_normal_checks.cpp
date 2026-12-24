// Approved normal feature flow only. No replay, malformed data or identifier experiment.
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
check(bus.sent.empty() && bus.requests.empty(), "common/read setup emits no requests");
ZehnderComfoAirRead::Sample source;
check(!id(reader).copy_reported(0, source), "ACTUAL absent before the explicit read");
check(id(reader).request(0), "common owner starts normal filter ACTUAL");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0});
check(id(reader).copy_reported(0, source) && source.value.raw == 180 && source.encoded[0] == 180 &&
      source.source == ReadSource{1, 28, 1, 3} && source.representation == Representation::UINT16,
      "owner completion retains typed exact ACTUAL source");
const auto actual_commit = source.commit_id;
check(id(reader).request(1), "common owner starts individually admitted RANGE");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0, 0, 0, 244, 1, 1, 0});
ZehnderComfoAirRead::Descriptor range;
check(id(reader).copy_descriptor(1, range) && range.read_part == RmiGetType::RANGE &&
      range.actual.raw == 180 && range.maximum.raw == 500 && range.step.raw == 1,
      "typed RANGE result remains separate from ACTUAL");
check(id(reader).request(2), "common owner starts individually admitted STEP");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0, 0, 0, 244, 1, 1, 0});
ZehnderComfoAirRead::Descriptor step;
check(id(reader).copy_descriptor(2, step) && step.read_part == RmiGetType::STEP && step.step.raw == 1,
      "typed STEP result identity retained");
check(id(reader).copy_reported(0, source) && source.value.raw == 180 && source.commit_id == actual_commit,
      "descriptor reception does not replace ACTUAL state");
check(id(reader).request(3), "common owner starts admitted one-member TEXT multi-GET");
const auto text_reply = make_rmi_response_expectation(bus.sent.back().can_id) | (1u << 14);
bus.receive_frame(text_reply, {0, 'a', 'b', 'c', 'd', 'e', 'f', 'g'});
bus.receive_frame(text_reply, {1, 'h', 'i', 'j', 'k', 'l', 'm', 'n'});
bus.receive_frame(text_reply, {0x82, 'o', 'p', 'q', 'r', 's', 't', 0});
check(id(reader).copy_reported(3, source) && source.representation == Representation::TEXT &&
      source.text_length == 20 && source.length == 21 && source.encoded[19] == 't' && source.encoded[20] == 0,
      "normal fragmented TEXT retained exactly within selected32 budget");
bus.receive(81, std::vector<uint8_t>{42, 0, 0, 0});
const auto *pdo = id(comfoair).get_raw_state({81, true, 0, 0});
check(pdo && pdo->value.raw == 42, "existing independent numeric PDO path remains active");
check(bus.sent.size() == 4 && bus.requests.empty(), "raw/descriptor copies and reception emit no extra TX");
std::exit(esphome::test_canbus::failures ? 1 : 0);
