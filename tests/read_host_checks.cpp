using namespace zehnder_comfoair_q;
using zehnder_read_test::response_id;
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
auto reply_id = response_id(request_id);
check(id(comfoair).set_filter_lifetime(180), "legacy requested control is accepted while a read is active");
check(bus.sent.size() == 2 && bus.sent.back().data[0] == 3 && bus.sent.back().data[4] == 180,
      "legacy requested control preserved while read is active");
check(((bus.sent.back().can_id >> 17) & 3) != ((request_id >> 17) & 3),
      "legacy and active read sequences cannot collide");
bus.receive_frame(response_id(bus.sent.back().can_id), {});
check(!readcore.copy_reported(0, sample), "legacy ACK is not reported read state");
bus.receive_frame(reply_id ^ 1, {0xfe, 0xff});
bus.receive_frame(reply_id ^ (1u << 12), {0xfe, 0xff});
check(!readcore.copy_reported(0, sample), "wrong peer and counter cannot populate state");
const auto before = millis();
bus.receive_frame(reply_id, {0xfe, 0xff});
const auto after = millis();
check(readcore.copy_reported(0, sample) && sample.length == 2 && sample.encoded[0] == 0xfe && sample.encoded[1] == 0xff,
      "entity-independent exact U16 reported bytes");
check(sample.source == ReadSource{1, 28, 1, 3} && sample.representation == Representation::UINT16 &&
      sample.can_id == reply_id && sample.extended && !sample.remote_transmission_request &&
      uint32_t(sample.received_ms - before) <= uint32_t(after - before),
      "reported source identity type origin and receipt time");
RmiOutcome outcome0;
check(readcore.copy_outcome(0, outcome0) && outcome0.status == RmiOutcomeStatus::OK &&
      outcome0.origin == RmiOutcomeOrigin::NONE && outcome0.local_cause == RmiLocalCause::NONE &&
      outcome0.completed_ms == outcome0.received_ms &&
      uint32_t(outcome0.completed_ms - before) <= uint32_t(after - before),
      "successful read outcome exposes frame-time completion time distinct from start");
const auto completed0 = outcome0.completed_ms;
const auto old_sample = sample;
bus.receive_frame(reply_id, {0, 0});
check(readcore.copy_reported(0, sample) && sample.commit_id == old_sample.commit_id && sample.encoded == old_sample.encoded,
      "duplicate and late reply cannot overwrite reported sample");
check(readcore.request(1), "explicit separate existing-setting GET starts");
request_id = bus.sent.back().can_id;
check(bus.sent.back().can_data_length_code == 5 && bus.sent.back().data[0] == 1 &&
      bus.sent.back().data[1] == 29 && bus.sent.back().data[3] == 0x10 && bus.sent.back().data[4] == 4,
      "numeric property uses its established GET, not a fabricated numeric batch");
reply_id = response_id(request_id);
bus.receive_frame(reply_id, {2});
check(readcore.copy_reported(1, sample) && sample.source.property == 4 && sample.encoded[0] == 2,
      "separate GET committed to its own selected source");
check(sample.commit_id != old_sample.commit_id, "per-source accepted commit identity is distinct");
const auto batch_commit = sample.commit_id;
check(!readcore.copy_for_serve(0, batch_commit, sample), "wrong or non-exposed event cannot serve source");
bus.receive(81, std::vector<uint8_t>{255,255,255,255});
const auto *pdo = id(comfoair).get_raw_state({81,true,0,0});
check(pdo && pdo->value.raw == 0xffffffffu, "actual PDO exact state survives alongside RMI reads and legacy controls");
const auto sent_before = bus.sent.size();
readcore.copy_reported(0, sample);
readcore.loop();
check(bus.sent.size() == sent_before && bus.requests.empty(), "receive raw access and serving never trigger TX");
check(readcore.copy_outcome(0, outcome0) && outcome0.completed_ms == completed0 &&
      outcome0.received_ms == completed0,
      "loop and repeated outcome copy retain stored completion time");
const auto pair_start = bus.sent.size();
check(readcore.request(2), "explicit permitted scoped grouped TEXT pair starts without entities");
check(bus.sent.size() == pair_start + 2, "10-byte grouped TEXT request is fragmented into two frames");
const auto &pair_frame0 = bus.sent[pair_start];
const auto &pair_frame1 = bus.sent[pair_start + 1];
check(pair_frame0.can_data_length_code == 8 && pair_frame0.data[0] == 0x00 &&
      pair_frame0.data[1] == 2 && pair_frame0.data[2] == 2 && pair_frame0.data[3] == 1 &&
      pair_frame0.data[4] == 1 && pair_frame0.data[5] == 0x11 && pair_frame0.data[6] == 20 &&
      pair_frame0.data[7] == 26,
      "grouped TEXT pair first fragmented request frame exact bytes");
check(pair_frame1.can_data_length_code == 4 && pair_frame1.data[0] == 0x81 &&
      pair_frame1.data[1] == 1 && pair_frame1.data[2] == 0x11 && pair_frame1.data[3] == 4 &&
      pair_frame1.can_id == pair_frame0.can_id,
      "grouped TEXT pair second fragmented request frame exact bytes");
reply_id = response_id(pair_frame0.can_id) | (1u << 14);
// Binding order: NODE 01/01/20 empty NUL-only text, then HMI 0x1a/1/4 text.
// 1+8=9 reply bytes require two fragmented frames with exact consumed offsets.
bus.receive_frame(reply_id, {0x00, 0x00, 'h', 'm', 'i', 't', 'e', 'x'});
check(!readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
      "partial grouped TEXT pair reply has no per-member sample");
const auto pair_reply_before = millis();
bus.receive_frame(reply_id, {0x81, 't', 0});
const auto pair_reply_after = millis();
check(readcore.copy_reported(2, sample) && sample.representation == Representation::TEXT &&
      sample.source == ReadSource{1, 1, 1, 20} && sample.length == 1 &&
      sample.text_length == 0 && sample.encoded[0] == 0,
      "grouped TEXT pair retains NODE NUL-only empty text with exact identity");
const auto node_empty_id = sample.commit_id;
check(node_empty_id != 0, "grouped TEXT pair NODE accepted commit identity");
check(readcore.copy_reported(3, sample) && sample.representation == Representation::TEXT &&
      sample.source == ReadSource{1, 26, 1, 4} && sample.length == 8 &&
      sample.text_length == 7 && sample.encoded[0] == 'h' && sample.encoded[7] == 0,
      "grouped TEXT pair retains HMI text with exact identity and NUL byte");
const auto hmi_text_id = sample.commit_id;
check(hmi_text_id != 0 && hmi_text_id != node_empty_id,
      "grouped TEXT pair members get distinct per-source accepted commit identities");
ZehnderComfoAirRead::Sample served;
check(readcore.copy_for_serve(2, node_empty_id, served) && served.source == ReadSource{1, 1, 1, 20} &&
      !readcore.copy_for_serve(2, hmi_text_id, served) &&
      !readcore.copy_for_serve(3, node_empty_id, served) &&
      readcore.copy_for_serve(3, hmi_text_id, served) &&
      served.source == ReadSource{1, 26, 1, 4},
      "grouped TEXT pair exact per-source serving tokens do not cross sources");
RmiOutcome outcome;
check(readcore.copy_outcome(2, outcome) && outcome.status == RmiOutcomeStatus::OK &&
      outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE &&
      outcome.completed_ms == outcome.received_ms &&
      uint32_t(outcome.completed_ms - pair_reply_before) <= uint32_t(pair_reply_after - pair_reply_before),
      "grouped TEXT pair whole-group lifecycle outcome retains final-frame completion time");
const auto pair_completed = outcome.completed_ms;
RmiOutcome outcome_copy;
check(readcore.copy_outcome(2, outcome_copy) && outcome_copy.completed_ms == pair_completed,
      "repeated whole-group outcome copy does not advance completion time");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
