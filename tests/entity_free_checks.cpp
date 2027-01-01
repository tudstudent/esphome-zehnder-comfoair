// Compiled as an on_boot lambda in a real ESPHome host configuration that has
// no sensor, binary_sensor or text_sensor components. Only raw component access
// and the host-only CAN fake are used.
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
check(bus.sent.empty() && bus.requests.empty(),
      "entity-free setup sends no CAN frames or requests");
bus.sent.clear();
bus.requests.clear();

check(id(comfoair).get_raw_state({81, true, 0, 0}) == nullptr &&
      id(comfoair).get_raw_state({82, true, 0, 0}) == nullptr,
      "entity-free raw store is absent before real RX");
check(id(comfoair).get_raw_state({80, true, 0, 0}) == nullptr,
      "unselected endpoint is absent from the entity-free raw store");

auto same_raw_sample = [](const zehnder_comfoair_q::PdoStateSample &left,
                          const zehnder_comfoair_q::PdoStateSample &right) {
  if (left.identity.endpoint != right.identity.endpoint ||
      left.identity.any_node != right.identity.any_node ||
      left.identity.node != right.identity.node ||
      left.identity.group != right.identity.group ||
      left.representation != right.representation ||
      left.value.raw != right.value.raw || left.value.is_signed != right.value.is_signed ||
      left.encoded_length != right.encoded_length || left.text_length != right.text_length ||
      left.received_ms != right.received_ms || left.commit_id != right.commit_id ||
      left.origin.can_id != right.origin.can_id || left.origin.extended != right.origin.extended ||
      left.origin.remote_transmission_request != right.origin.remote_transmission_request)
    return false;
  for (size_t i = 0; i < left.encoded_length; i++)
    if (left.encoded[i] != right.encoded[i])
      return false;
  return true;
};

// Real frames through the component transport listener and selected pipeline
// reach the entity-free decode/store/read path.
bus.receive(81, std::vector<uint8_t>{1, 0, 0, 1});
const zehnder_comfoair_q::StateIdentity key81{81, true, 0, 0};
const auto *first_ptr = id(comfoair).get_raw_state(key81);
check(first_ptr != nullptr && first_ptr->identity.endpoint == 81 &&
      !first_ptr->identity.any_node && first_ptr->identity.node == 1 &&
      first_ptr->identity.group == 1 &&
      first_ptr->representation == zehnder_comfoair_q::Representation::UINT32 &&
      first_ptr->value.raw == 16777217 && !first_ptr->value.is_signed &&
      first_ptr->encoded_length == 4 && first_ptr->encoded[0] == 1 &&
      first_ptr->encoded[1] == 0 && first_ptr->encoded[2] == 0 &&
      first_ptr->encoded[3] == 1,
      "entity-free real RX decodes exact 2^24+1 UINT32 into the raw store");
check(first_ptr != nullptr && first_ptr->origin.can_id == ((81u << 14) | 0x41) &&
      first_ptr->origin.extended && !first_ptr->origin.remote_transmission_request,
      "entity-free raw sample retains the full CAN id and extended/RTR origin");
check(first_ptr != nullptr && first_ptr->commit_id != 0,
      "entity-free raw sample carries a nonzero accepted commit identity");
const zehnder_comfoair_q::PdoStateSample first_snapshot = *first_ptr;

bus.receive(81, std::vector<uint8_t>{1, 0, 0, 1});
const auto *repeated = id(comfoair).get_raw_state(key81);
check(repeated != nullptr && repeated->value.raw == first_snapshot.value.raw &&
      repeated->commit_id == first_snapshot.commit_id + 1,
      "entity-free repeated identical real RX gets the next commit identity");
check(first_snapshot.commit_id != 0 && first_snapshot.value.raw == 16777217 &&
      first_snapshot.encoded[0] == 1 && first_snapshot.encoded[3] == 1,
      "entity-free copied snapshot retains its original identity and exact bytes");
const zehnder_comfoair_q::PdoStateSample repeated_snapshot = *repeated;

bus.receive(81, std::vector<uint8_t>{1, 2, 3});
const auto *after_reject = id(comfoair).get_raw_state(key81);
check(after_reject != nullptr && same_raw_sample(repeated_snapshot, *after_reject),
      "entity-free malformed width preserves sample, metadata and commit identity");

check(id(comfoair).receive_pdo(81, std::vector<uint8_t>{1, 2, 3},
                               (81u << 14) | 0x41, true, false) ==
          zehnder_comfoair_q::PdoReceiveResult::REJECTED_FRAME,
      "entity-free receive returns explicit frame/width rejection");
check(id(comfoair).receive_pdo(80, std::vector<uint8_t>{1, 0, 0, 0},
                               (80u << 14) | 0x41, true, false) ==
          zehnder_comfoair_q::PdoReceiveResult::IGNORED_UNSELECTED,
      "entity-free receive rejects an unselected endpoint without state");
check(id(comfoair).get_raw_state({80, true, 0, 0}) == nullptr,
      "unselected direct receive remains absent");
const uint32_t grouped_can_id = (81u << 14) | (0x80u << 6) | 1u;
bus.receive_with_id(grouped_can_id, std::vector<uint8_t>{1, 0, 0, 1});
const auto *grouped = id(comfoair).get_raw_state(key81);
check(grouped != nullptr && grouped->identity.group == 0x80 &&
      grouped->identity.node == 1 && grouped->origin.can_id == grouped_can_id &&
      grouped->value.raw == 16777217 && grouped->commit_id > repeated_snapshot.commit_id,
      "entity-free real RX admits a non-bit0 group with exact provenance");

bus.receive(82, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff});
const auto *boundary_value = id(comfoair).get_raw_state({82, true, 0, 0});
check(boundary_value != nullptr && boundary_value->value.raw == 4294967295ULL &&
      !boundary_value->value.is_signed && boundary_value->encoded_length == 4 &&
      boundary_value->encoded[0] == 0xff && boundary_value->encoded[3] == 0xff,
      "entity-free all-ones application-boundary value is stored exactly as UINT32");
check(boundary_value != nullptr && boundary_value->commit_id > repeated_snapshot.commit_id,
      "entity-free cross-endpoint accepted commit identity continues monotonically");
check(id(comfoair).get_raw_state(key81) != nullptr &&
      id(comfoair).get_raw_state(key81)->value.raw == 16777217,
      "entity-free separate endpoint storage leaves endpoint 81 intact");
check(bus.sent.empty() && bus.requests.empty(),
      "entity-free telemetry creates no TX or solicitation");

std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
