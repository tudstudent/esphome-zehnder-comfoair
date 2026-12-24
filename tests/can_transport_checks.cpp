// Host-only checks of the real CanTransport helper against the stub public
// Canbus API in tests/stubs. They cover raw frame metadata, fan-out, filtering
// and send/error behavior; they are not an ESPHome runtime or firmware test.

#include "can_transport.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
    namespace canbus = esphome::canbus;
    using zehnder_comfoair_q::CanFrameFilter;
    using zehnder_comfoair_q::CanFrameListener;
    using zehnder_comfoair_q::CanTransport;

    int failures = 0;

    void check(bool ok, const char *contract)
    {
        std::printf("%s: %s\n", ok ? "PASS" : "FAIL", contract);
        if (!ok)
            failures++;
    }

    struct RecordedFrame
    {
        uint32_t can_id;
        bool extended;
        bool remote_transmission_request;
        std::vector<uint8_t> data;
    };

    class RecordingListener : public CanFrameListener
    {
    public:
        explicit RecordingListener(std::vector<RecordedFrame> *sink,
                                   std::vector<const CanFrameListener *> *order = nullptr)
            : sink_(sink), order_(order)
        {
        }

        void on_can_frame(uint32_t can_id, bool extended, bool remote_transmission_request,
                          const std::vector<uint8_t> &data) override
        {
            if (this->order_ != nullptr)
                this->order_->push_back(this);
            // The payload is borrowed; copying it here is what a retainer must do.
            this->sink_->push_back(RecordedFrame{can_id, extended, remote_transmission_request, data});
        }

    protected:
        std::vector<RecordedFrame> *sink_;
        std::vector<const CanFrameListener *> *order_;
    };

    bool same_frame(const RecordedFrame &frame, const RecordedFrame &expected)
    {
        return frame.can_id == expected.can_id && frame.extended == expected.extended &&
               frame.remote_transmission_request == expected.remote_transmission_request && frame.data == expected.data;
    }

    void test_connect(canbus::Canbus &bus, CanTransport &transport)
    {
        transport.set_parent(&bus);
        check(transport.connect(), "connect succeeds with a canbus parent");
        check(transport.connect(), "repeated connect still succeeds");
        check(bus.callback_registrations == 1, "native receive callback is registered exactly once");

        CanTransport unbound;
        check(!unbound.connect(), "connect without a canbus parent reports failure");
        check(unbound.send_data(0x1234, true, false, {}) == canbus::ERROR_FAILINIT,
              "unbound transport rejects sends with ERROR_FAILINIT");
    }

    void test_receive(canbus::Canbus &bus, CanTransport &transport)
    {
        std::vector<RecordedFrame> first;
        std::vector<RecordedFrame> second;
        std::vector<const CanFrameListener *> order;
        RecordingListener first_listener(&first, &order);
        RecordingListener second_listener(&second, &order);
        check(transport.reserve_frame_listeners(2), "explicit two-producer listener budget");
        check(!transport.add_frame_listener(nullptr), "null listener does not consume capacity");
        check(transport.add_frame_listener(&first_listener), "first configured listener admitted");
        check(!transport.add_frame_listener(&first_listener), "duplicate listener does not consume capacity");
        check(transport.add_frame_listener(&second_listener), "second configured listener admitted");
        transport.set_parent(&bus);
        check(transport.connect(), "connect after explicit producer registration");
        check(!transport.reserve_frame_listeners(3) && !transport.add_frame_listener(&first_listener),
              "listener growth and registration locked before receive");

        const std::vector<uint8_t> empty;
        const std::vector<uint8_t> eight = {0x00, 0x01, 0xfe, 0xff, 0x7f, 0x80, 0x2a, 0xc3};
        bus.deliver(0x123, false, false, empty);
        bus.deliver(0x1abcdef, true, false, eight);
        bus.deliver(0x1abcdef, true, true, eight);

        check(first.size() == 3 && second.size() == 3, "every listener receives every frame");
        check(same_frame(first[0], {0x123, false, false, empty}),
              "standard empty frame metadata and bytes are exact");
        check(same_frame(first[1], {0x1abcdef, true, false, eight}),
              "extended eight-byte data frame metadata and bytes are exact");
        check(same_frame(first[2], {0x1abcdef, true, true, eight}), "RTR flag is preserved for the listener");
        check(same_frame(second[1], first[1]), "listeners observe the same borrowed payload");
        check(order.size() == 6 && order[0] == &first_listener && order[1] == &second_listener &&
                  order[2] == &first_listener && order[3] == &second_listener && order[4] == &first_listener &&
                  order[5] == &second_listener,
              "matching listeners run in registration order");
    }

    void test_filter()
    {
        const CanFrameFilter all_zero{0, 0, true, false, false};
        check(all_zero.matches(0, true, false), "zero identifier and mask match any extended frame");
        check(!all_zero.matches(0, false, false), "extended filter does not match a standard frame");

        const CanFrameFilter pdo{0x398040, 0x1fffffc0, true, true, false};
        check(pdo.matches(0x398041, true, false), "masked identifier matches a data frame");
        check(!pdo.matches(0x398041, true, true), "configured RTR false rejects an RTR frame");
        check(!pdo.matches(0x398080, true, false), "masked identifier rejects a non-matching PDO");
        check(!pdo.matches(0x398041, false, false), "extended filter rejects standard identifiers");

        const CanFrameFilter rtr{0x398040, 0x1fffffc0, true, true, true};
        check(rtr.matches(0x398040, true, true), "configured RTR true matches an RTR frame");
        check(!rtr.matches(0x398040, true, false), "configured RTR true rejects a data frame");

        const CanFrameFilter any_rtr{0x40, 0x1fffffc0, true, false, false};
        check(any_rtr.matches(0x40, true, false) && any_rtr.matches(0x40, true, true),
              "an unspecified RTR condition accepts either RTR state");
    }

    void test_send(canbus::Canbus &bus, CanTransport &transport)
    {
        bus.sent.clear();
        const std::vector<uint8_t> eight = {0x00, 0x01, 0xfe, 0xff, 0x7f, 0x80, 0x2a, 0xc3};
        check(transport.send_data(0x1abcde, true, false, eight) == canbus::ERROR_OK, "extended data send succeeds");
        check(transport.send_data(0x1abcde, true, true, {}) == canbus::ERROR_OK, "extended RTR send succeeds");
        check(transport.send_data(0x7ff, false, false, eight) == canbus::ERROR_OK, "standard send succeeds");
        check(bus.sent.size() == 3, "each send reaches the bus exactly once");
        if (bus.sent.size() == 3)
        {
            check(bus.sent[0].can_id == 0x1abcde && bus.sent[0].extended && !bus.sent[0].remote_transmission_request &&
                      bus.sent[0].data == eight,
                  "extended identifier, flags and all eight bytes are preserved");
            check(bus.sent[1].can_id == 0x1abcde && bus.sent[1].extended && bus.sent[1].remote_transmission_request &&
                      bus.sent[1].data.empty(),
                  "RTR send preserves identifier, flags and empty payload");
            check(bus.sent[2].can_id == 0x7ff && !bus.sent[2].extended && bus.sent[2].data == eight,
                  "standard 11-bit identifier and bytes are preserved");
        }

        bus.sent.clear();
        bus.send_result = canbus::ERROR_FAILTX;
        check(transport.send_data(0x1abcde, true, false, eight) == canbus::ERROR_FAILTX,
              "bus send error is returned unchanged");
        check(bus.sent.size() == 1, "a failed send is not retried or repeated");
        bus.send_result = canbus::ERROR_OK;
    }

    void test_invalid_send(canbus::Canbus &bus, CanTransport &transport)
    {
        bus.sent.clear();
        const std::vector<uint8_t> nine(9, 0x55);
        check(transport.send_data(0x1abcde, true, false, nine) == canbus::ERROR_FAIL,
              "more than eight data bytes are rejected");
        check(transport.send_data(0x800, false, false, {}) == canbus::ERROR_FAIL,
              "standard identifier above 0x7ff is rejected");
        check(transport.send_data(0x20000000, true, false, {}) == canbus::ERROR_FAIL,
              "extended identifier above 0x1fffffff is rejected");
        check(bus.sent.empty(), "invalid frames are rejected without transmitting");
        check(transport.send_data(0x7ff, false, false, {}) == canbus::ERROR_OK &&
                  transport.send_data(0x1fffffff, true, false, {}) == canbus::ERROR_OK,
              "identifier range boundaries remain sendable");
        check(bus.sent.size() == 2, "only the valid boundary frames reached the bus");
    }
}

int main()
{
    canbus::Canbus bus;
    CanTransport transport;

    test_receive(bus, transport);
    test_connect(bus, transport);
    test_filter();
    test_send(bus, transport);
    test_invalid_send(bus, transport);

    std::printf("%s: %d transport check(s) failed\n", failures ? "FAIL" : "PASS", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
