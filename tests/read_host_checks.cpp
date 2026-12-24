using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto &readcore = *id(reader);
ZehnderComfoAirRead::Sample sample;
check(!readcore.copy_reported(0, sample), "reported absence before real read");
check(bus.sent.empty() && bus.requests.empty(), "no startup or default RMI/PDO requests");
check(readcore.request(0), "explicit single GET starts");
check(bus.sent.size() == 1 && bus.sent.back().data[0] == 1 && bus.sent.back().data[3] == 0x10,
      "actual single GET opcode and type byte");
auto request_id = bus.sent.back().can_id;
auto reply_id = make_rmi_response_expectation(request_id);
auto set_result = id(commands).submit("filter", CommandValue::u16(180), ExplicitCommandIntent::user_action());
check(set_result.accepted(), "canonical command admission while read is active");
check(bus.sent.size() == 2 && bus.sent.back().data[0] == 3 && bus.sent.back().data[4] == 180,
      "canonical requested control preserves SET bytes while read is active");
check(((bus.sent.back().can_id >> 17) & 3) != ((request_id >> 17) & 3),
      "command and active read sequences cannot collide");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {});
CommandSnapshot command_outcome;
check(id(commands).consume_outcome(set_result.handle, command_outcome), "command consumer releases outcome credit");
check(!readcore.copy_reported(0, sample), "command ACK is not reported read state");
bus.receive_frame(reply_id ^ 1, {0xfe, 0xff});
bus.receive_frame(reply_id ^ (1u << 12), {0xfe, 0xff});
check(!readcore.copy_reported(0, sample), "wrong peer and counter cannot populate state");
const auto before = millis();
bus.receive_frame(reply_id, {0xfe, 0xff});
const auto after = millis();
check(readcore.copy_reported(0, sample) && sample.length == 2 && sample.encoded[0] == 0xfe && sample.encoded[1] == 0xff,
      "entity-independent exact U16 reported bytes");
check(sample.source == ReadSource{1, 28, 1, 3} && sample.representation == Representation::UINT16 &&
      sample.can_id == reply_id && uint32_t(sample.received_ms - before) <= uint32_t(after - before),
      "reported source identity type origin and receipt time");
const auto old_sample = sample;
bus.receive_frame(reply_id, {0, 0});
check(readcore.copy_reported(0, sample) && sample.commit_id == old_sample.commit_id && sample.encoded == old_sample.encoded,
      "duplicate and late reply cannot overwrite reported sample");
check(readcore.request(1), "explicit separate existing-setting GET starts");
request_id = bus.sent.back().can_id;
check(bus.sent.back().can_data_length_code == 5 && bus.sent.back().data[0] == 1 &&
      bus.sent.back().data[1] == 29 && bus.sent.back().data[3] == 0x10 && bus.sent.back().data[4] == 4,
      "numeric property uses its established GET, not a fabricated numeric batch");
reply_id = make_rmi_response_expectation(request_id);
bus.receive_frame(reply_id, {2});
check(readcore.copy_reported(1, sample) && sample.source.property == 4 && sample.encoded[0] == 2,
      "separate GET committed to its own selected source");
const auto batch_commit = sample.commit_id;
check(!readcore.copy_for_serve(0, batch_commit, sample), "wrong or non-exposed event cannot serve source");
bus.receive(81, std::vector<uint8_t>{255,255,255,255});
const auto *pdo = id(comfoair).get_raw_state({81,true,0,0});
check(pdo && pdo->value.raw == 0xffffffffu, "actual PDO exact state survives alongside RMI reads and legacy controls");
const auto sent_before = bus.sent.size();
readcore.copy_reported(0, sample);
readcore.loop();
check(bus.sent.size() == sent_before && bus.requests.empty(), "receive raw access and serving never trigger TX");
check(readcore.request(2), "explicit permitted bounded-text multi-GET starts without entities");
check(bus.sent.back().can_data_length_code == 6 && bus.sent.back().data[0] == 2 &&
      bus.sent.back().data[1] == 1 && bus.sent.back().data[2] == 26 &&
      bus.sent.back().data[4] == 0x11 && bus.sent.back().data[5] == 4,
      "actual permitted text multi-GET group selectors and type byte");
reply_id = make_rmi_response_expectation(bus.sent.back().can_id) | (1u << 14);
bus.receive_frame(reply_id, {0, 'a', 'b', 'c', 'd', 'e', 'f', 'g'});
check(!readcore.copy_reported(2, sample), "partial text has no reported sample");
bus.receive_frame(reply_id, {0x81, 'h', 0});
check(readcore.copy_reported(2, sample) && sample.representation == Representation::TEXT &&
      sample.length == 9 && sample.encoded[7] == 'h' && sample.encoded[8] == 0,
      "actual fragmented bounded text bytes survive entity-free read");
RmiOutcome outcome;
check(readcore.copy_outcome(2, outcome) && outcome.status == RmiOutcomeStatus::OK,
      "read lifecycle outcome separate from exact source sample");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
