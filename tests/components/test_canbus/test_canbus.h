#pragma once

#include "esphome/components/canbus/canbus.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <deque>
#include "esphome/core/hal.h"

namespace esphome::test_canbus {

// Fake only the physical bus, not callbacks, entities, restore or automations.
class TestCanbus : public canbus::Canbus {
 public:
  std::vector<canbus::CanFrame> sent;
  std::vector<canbus::CanFrame> requests;
  canbus::Error send_result = canbus::ERROR_OK;
  std::size_t fail_at_send = std::size_t(-1);
  std::vector<uint32_t> sent_ms;
  std::vector<bool> sent_ok;

  void receive_frame(uint32_t can_id, const std::vector<uint8_t> &data, bool extended = true, bool rtr = false) {
    if (data.size() > 8) std::abort();
    canbus::CanFrame frame{};
    frame.can_id = can_id;
    frame.use_extended_id = extended;
    frame.remote_transmission_request = rtr;
    frame.can_data_length_code = data.size();
    std::copy(data.begin(), data.end(), frame.data);
    incoming_.push_back(frame);
    this->loop();
  }

  void receive(uint16_t pdo, uint8_t value) { receive(pdo, std::vector<uint8_t>{value}); }

  void receive(uint16_t pdo, const std::vector<uint8_t> &data) {
    canbus::CanFrame frame{};
    frame.use_extended_id = true;
    frame.can_id = (uint32_t(pdo) << 14) | 0x41;
    frame.can_data_length_code = data.size();
    std::copy(data.begin(), data.end(), frame.data);
    incoming_.push_back(frame);
    this->loop();
  }

 protected:
  bool setup_internal() override { return true; }
  canbus::Error send_message(canbus::CanFrame *frame) override {
    const auto result = !frame->remote_transmission_request && sent.size() == fail_at_send ? canbus::ERROR_FAIL : send_result;
    if (!frame->remote_transmission_request) {
      sent.push_back(*frame);
      sent_ms.push_back(esphome::millis());
      sent_ok.push_back(result == canbus::ERROR_OK);
    } else
      requests.push_back(*frame);
    return result;
  }
  canbus::Error read_message(canbus::CanFrame *frame) override {
    if (incoming_.empty())
      return canbus::ERROR_NOMSG;
    *frame = incoming_.front();
    incoming_.pop_front();
    return canbus::ERROR_OK;
  }
  std::deque<canbus::CanFrame> incoming_;
};

inline int failures = 0;
inline void check(bool ok, const char *contract) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", contract);
  if (!ok)
    failures++;
}

}  // namespace esphome::test_canbus
