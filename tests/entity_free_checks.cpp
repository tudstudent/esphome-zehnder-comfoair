// Compiled as an on_boot lambda in a real ESPHome host configuration that has
// no sensor, binary_sensor or text_sensor components. Only raw component access
// and the host-only CAN fake are used.
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
check(bus.sent.empty() && bus.requests.empty(),
      "entity-free setup sends no CAN frames or requests");
bus.sent.clear();
bus.requests.clear();

check(id(comfoair).get_raw_state(81) == nullptr && id(comfoair).get_raw_state(82) == nullptr,
      "entity-free raw store is absent before real RX");
check(id(comfoair).get_raw_state(80) == nullptr,
      "unselected endpoint is absent from the entity-free raw store");

auto same_raw_sample = [](const zehnder_comfoair_q::DurationRawStateSample &left,
                          const zehnder_comfoair_q::DurationRawStateSample &right) {
  if (left.identity != right.identity || left.representation != right.representation ||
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

// A real frame through the component transport trigger and production-mask
// receive automation reaches the entity-free decode/store/read path.
bus.receive(81, std::vector<uint8_t>{1, 0, 0, 1});
const auto *first_ptr = id(comfoair).get_raw_state(81);
check(first_ptr != nullptr && first_ptr->identity == 81 &&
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
const zehnder_comfoair_q::DurationRawStateSample first_snapshot = *first_ptr;

bus.receive(81, std::vector<uint8_t>{1, 0, 0, 1});
const auto *repeated = id(comfoair).get_raw_state(81);
check(repeated != nullptr && repeated->value.raw == first_snapshot.value.raw &&
      repeated->commit_id == first_snapshot.commit_id + 1,
      "entity-free repeated identical real RX gets the next commit identity");
check(first_snapshot.commit_id != 0 && first_snapshot.value.raw == 16777217 &&
      first_snapshot.encoded[0] == 1 && first_snapshot.encoded[3] == 1,
      "entity-free copied snapshot retains its original identity and exact bytes");
const zehnder_comfoair_q::DurationRawStateSample repeated_snapshot = *repeated;

bus.receive(81, std::vector<uint8_t>{1, 2, 3});
const auto *after_reject = id(comfoair).get_raw_state(81);
check(after_reject != nullptr && same_raw_sample(repeated_snapshot, *after_reject),
      "entity-free malformed width preserves sample, metadata and commit identity");

check(id(comfoair).receive_duration_state(std::vector<uint8_t>{1, 2, 3}, 81,
                                           (81u << 14) | 0x41, true, false) ==
          zehnder_comfoair_q::RawStateCommit::WIDTH_MISMATCH,
      "entity-free receive returns explicit decode width rejection");
check(id(comfoair).receive_duration_state(std::vector<uint8_t>{1, 0, 0, 0}, 80,
                                           (80u << 14) | 0x41, true, false) ==
          zehnder_comfoair_q::RawStateCommit::UNSELECTED,
      "entity-free receive rejects an unselected endpoint without state");
check(id(comfoair).get_raw_state(80) == nullptr,
      "unselected direct receive remains absent");

bus.receive(82, std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff});
const auto *sentinel = id(comfoair).get_raw_state(82);
check(sentinel != nullptr && sentinel->value.raw == 4294967295ULL && !sentinel->value.is_signed &&
      sentinel->encoded_length == 4 && sentinel->encoded[0] == 0xff &&
      sentinel->encoded[3] == 0xff,
      "entity-free sentinel is stored exactly as UINT32");
check(sentinel != nullptr && sentinel->commit_id > repeated_snapshot.commit_id,
      "entity-free cross-endpoint accepted commit identity continues monotonically");
check(id(comfoair).get_raw_state(81) != nullptr &&
      id(comfoair).get_raw_state(81)->value.raw == 16777217,
      "entity-free separate endpoint storage leaves endpoint 81 intact");
check(bus.sent.empty() && bus.requests.empty(),
      "entity-free telemetry creates no TX or solicitation");

std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
