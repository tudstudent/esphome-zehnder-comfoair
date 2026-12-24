// Compiled as an on_boot lambda inside the real generated ESPHome host firmware
// for a configuration with zero raw on_frame triggers; the internal selected-PDO
// root listener still contributes and registers its one slot.
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
check(!id(comfoair).is_failed(), "zero configured raw triggers complete setup with the internal root listener");
check(bus.sent.empty(), "zero raw trigger startup must not write ventilation settings");
check(!id(comfoair).get_transport()->reserve_frame_listeners(1),
      "configured root listener budget cannot grow after setup connect");
check(!id(comfoair).configure_frame_listeners(1),
      "root listener configuration is refused after setup connect");
{
  zehnder_comfoair_q::CanFrameTrigger late(id(comfoair).get_transport(), 0, 0, true);
  check(late.is_failed(), "raw trigger construction reports refused locked registration with zero raw triggers");
}

// The real control send path and native receive callback remain operational
// with only the internal selected-PDO root listener registered.
bus.sent.clear();
const std::vector<uint8_t> command = {0x03, 0x1c, 0x01, 0x03, 0x2c, 0x01};
id(comfoair).send_command(command);
check(bus.sent.size() == 1 && bus.sent[0].can_id == 0x1F03006A && bus.sent[0].use_extended_id &&
          !bus.sent[0].remote_transmission_request &&
          std::vector<uint8_t>(bus.sent[0].data, bus.sent[0].data + bus.sent[0].can_data_length_code) == command,
      "zero raw listener configuration preserves the exact extended control frame");
bus.sent.clear();
bus.receive(65, 1);
check(bus.sent.empty(), "native receive through the root-only listener registry sends nothing");
bus.sent.clear();
