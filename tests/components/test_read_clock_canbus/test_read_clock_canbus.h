#pragma once

#include "esphome/components/canbus/canbus.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <thread>
#include <vector>

namespace esphome::test_read_clock_canbus {

// Fake only the physical bus, not callbacks, entities, restore, automations or
// the ESPHome clock. Default sends succeed and record like TestCanbus; a test
// can request counted failures, a synchronous send delay and attempted frames.
class TestReadClockCanbus : public canbus::Canbus {
 public:
  std::vector<canbus::CanFrame> sent;
  std::vector<canbus::CanFrame> requests;
  std::vector<canbus::CanFrame> attempted;
  unsigned fail_next_send = 0;
  canbus::Error fail_error = canbus::ERROR_FAIL;
  uint32_t send_delay_ms = 0;

  void receive_frame(uint32_t can_id, const std::vector<uint8_t> &data, bool extended = true, bool rtr = false) {
    if (data.size() > 8) std::abort();
    canbus::CanFrame frame{};
    frame.can_id = can_id;
    frame.use_extended_id = extended;
    frame.remote_transmission_request = rtr;
    frame.can_data_length_code = static_cast<uint8_t>(data.size());
    std::copy(data.begin(), data.end(), frame.data);
    incoming_.push_back(frame);
    this->loop();
  }

 protected:
  bool setup_internal() override { return true; }
  canbus::Error send_message(canbus::CanFrame *frame) override {
    attempted.push_back(*frame);
    if (send_delay_ms != 0)
      std::this_thread::sleep_for(std::chrono::milliseconds(send_delay_ms));
    if (fail_next_send != 0) {
      --fail_next_send;
      return fail_error;
    }
    if (!frame->remote_transmission_request)
      sent.push_back(*frame);
    else
      requests.push_back(*frame);
    return canbus::ERROR_OK;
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

}  // namespace esphome::test_read_clock_canbus
