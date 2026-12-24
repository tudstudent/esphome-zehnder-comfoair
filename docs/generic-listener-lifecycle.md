# Generic Listener Lifecycle

`components/zehnder_comfoair_q/can_transport.h` and `can_transport.cpp` own a
bounded raw-frame listener registry behind the P1 CAN transport boundary. The
registry admits raw consumers before the first connect, fans out every received
frame in registration order and freezes once connect is attempted. It knows
nothing about PDO/RMI identities, wire types, storage, entities, request
scheduling or protocol filtering beyond raw identifier/mask/flags metadata.

## Scope And Sources

| File | Responsibility |
| --- | --- |
| `components/zehnder_comfoair_q/can_transport.h/.cpp` | `CanFrameListener`, `CanFrameFilter`, one native `Canbus` callback, bounded reservation/admission/freeze, ordered fan-out and exact send/error forwarding. |
| `components/zehnder_comfoair_q/can_frame_trigger.h` | Raw `on_frame` automation trigger. Constructor registration converts a missing parent or refused registration into ESPHome's failed component state. |
| `components/zehnder_comfoair_q/zehnder_comfoair_q.h` | Protocol-neutral root reserve seam `configure_frame_listeners(count)`; the root itself registers no listener. |
| `components/zehnder_comfoair_q/__init__.py` | Counts exactly the merged `zehnder_comfoair_q.on_frame` entries, emits the reservation/failure check and constructs the raw triggers. |
| `packages/canbus.yml`, `packages/airflow_constraints.yml`, `packages/modulated_fan_speed.yml` | Real production raw receive bindings; the two optional diagnostic packages each add one entry to the base two. |

## Registry Contract

`CanTransport` exposes two checked operations in addition to `connect()` and
`send_data()`:

```cpp
bool reserve_frame_listeners(std::size_t capacity);
bool add_frame_listener(CanFrameListener *listener);
```

### Reservation And Admission

- `reserve_frame_listeners(capacity)` sets the configured listener budget before
  registration. A zero budget is valid. Before the first `connect()`, a repeated
  equal capacity and a larger capacity succeed; a smaller capacity is refused
  without changing the existing budget. The method reserves the backing storage
  for the accepted capacity.
- `add_frame_listener(listener)` admits one pointer only when the registry is
  unlocked, the pointer is non-null, a reserved budget has a free slot
  (`listeners_.size() < listener_capacity_`) and the same pointer is not already
  registered. An admitted listener is appended once, preserving registration
  order.
- Null, duplicate, unreserved, over-budget and post-connect registration attempts
  return `false`. They leave the admitted listener list, order and reserved
  budget unchanged; they do not consume a slot.
- Listener objects are borrowed and must outlive the transport. There is no
  dynamic unsubscribe or destruction framework; later lifecycle changes require
  a separate contract.

### Registration Freeze And Connect

- The first `connect()` call sets the registration lock before checking the
  existing connection or the canbus parent. Registration is therefore refused
  after any connect attempt, including a failed unbound attempt.
- A successful connection registers the native `Canbus::add_callback` exactly
  once. Repeated `connect()` calls after success return `true` without adding
  another native callback.
- When no parent is configured, `connect()` returns `false` and leaves the
  transport unconnected while keeping registration locked. A later call can
  connect if a parent is supplied afterwards, but the registry cannot grow or
  accept new listeners after the first attempt.
- Every received frame is delivered to all admitted listeners in registration
  order with the exact identifier, extended flag, RTR flag and borrowed payload
  bytes. Listeners must not register or reserve from a receive callback; the
  connect lock refuses such attempts.

### Payload Lifetime

`CanFrameListener::on_can_frame` receives the payload as a borrowed
`const std::vector<uint8_t> &` that is valid only for the duration of the call.
A listener that keeps the payload must copy it into its own storage. The
transport never retains a pointer or reference to a frame payload after the
callback returns.

## Root Configuration And Raw Trigger Callers

`ZehnderComfoAirQ::configure_frame_listeners(std::size_t capacity)` forwards
directly to `transport_.reserve_frame_listeners(capacity)`. It is a
protocol-neutral configuration seam; the root component does not inherit
`CanFrameListener` and contributes no internal listener slot. P1 accounts only
for its real generic raw trigger consumers.

During code generation, `components/zehnder_comfoair_q/__init__.py` computes:

```python
listener_count = len(config.get(CONF_ON_FRAME, []))
```

and emits the checked reservation before constructing any trigger:

```cpp
if (!comfoair->configure_frame_listeners(listener_count)) comfoair->mark_failed();
```

The merged configuration supplies the exact count: zero when no `on_frame`
entry exists, two from the base canbus package, and one additional entry for
each included optional diagnostic package. There is no unconditional internal
listener increment.

`CanFrameTrigger` performs its transport registration in its constructor, before
ESPHome setup calls `ZehnderComfoAirQ::setup()` and connects the transport. If
its parent pointer is null or `add_frame_listener(this)` returns `false`, the
constructor calls `mark_failed()`. The component then has ESPHome's failed state
rather than appearing as a working trigger with no subscription. The replaced
setup-time registration method is removed, so each trigger has one registration
path. Filter fields are set immediately after construction and before setup; the
raw matching rules, automation arguments (`x`, `can_id`,
`remote_transmission_request`) and payload lifetime stay unchanged.

## Usage

Production YAML uses the component transport, not `canbus.on_frame`:

```yaml
canbus:
  - platform: esp32_can
    id: comfoair_canbus
    tx_pin: GPIO2
    rx_pin: GPIO1
    bit_rate: 50kbps

zehnder_comfoair_q:
  id: comfoair
  canbus_id: comfoair_canbus
  on_frame:
    - can_id: 0x398040
      can_id_mask: 0x1FFFFFC0
      use_extended_id: true
      remote_transmission_request: false
      then:
        - lambda: |-
            // x is the borrowed payload, can_id and remote_transmission_request are raw metadata.
            // Copy x if it must survive this lambda.
```

The generated code reserves one slot for this entry and constructs the trigger
before setup connects the transport. Optional packages add their own
`zehnder_comfoair_q.on_frame` entry and are counted automatically. A
configuration with no raw consumers reserves zero slots and remains valid.

A direct transport owner that adds its own listener follows the same order:

```cpp
#include <cstdint>
#include <vector>

#include "can_transport.h"

class ExampleListener : public zehnder_comfoair_q::CanFrameListener {
 public:
  void on_can_frame(uint32_t can_id, bool extended, bool remote_transmission_request,
                    const std::vector<uint8_t> &data) override {
    this->retained_ = data;  // data is borrowed only for this call.
  }

  std::vector<uint8_t> retained_;
};

// Given a configured esphome::canbus::Canbus *canbus:
ExampleListener listener;
zehnder_comfoair_q::CanTransport transport;
transport.reserve_frame_listeners(1);
if (!transport.add_frame_listener(&listener)) {
  // Handle the refused configuration before connecting.
}
transport.set_parent(canbus);
if (!transport.connect()) {
  // Handle the unbound/failed connection; registration stays locked.
}
```

## Edge Cases And Failure Modes

| Trigger | Observable behavior | Caller or configuration response | Verification |
| --- | --- | --- | --- |
| No `on_frame` entries configured | Codegen emits `configure_frame_listeners(0)`; setup succeeds; native receive dispatch has no listeners and controls still transmit. | Valid production/component configuration; no dummy listener is added. | `tests/test_can_transport.py`, `tests/test_startup.py` zero-listener host config. |
| Multiple raw consumers, including optional packages | Codegen reserves the exact merged count; all triggers register in construction order before connect. | Every configured entry keeps its filter/automation behavior. | `tests/test_can_transport.py` generated bindings, `tests/test_startup.py` four-trigger merged config. |
| `add_frame_listener(nullptr)` | Returns `false`; no slot consumed, registry unchanged. | Treat as configuration failure. | `tests/can_transport_checks.cpp`. |
| Duplicate listener pointer | Second add returns `false`; original position and capacity remain intact. | Do not register one pointer twice. | `tests/can_transport_checks.cpp`. |
| Add without or beyond reserved budget | Returns `false`; no mutation; exact-capacity fills are accepted. | Reserve the exact configured budget first. | `tests/can_transport_checks.cpp`. |
| Shrinking reservation before connect | Returns `false`; previous larger budget remains active. | Reserve the final budget without later shrinking. | `tests/can_transport_checks.cpp`. |
| Reserve/add after successful connect | Returns `false`; listeners admitted before connect still receive. | Register only during configuration/construction. | `tests/can_transport_checks.cpp`, host startup checks. |
| Connect without a parent, then reserve/add | First `connect()` returns `false` and locks registration; later reserve/add return `false`. Settling a parent later can still connect but cannot reopen registration. | Fix the parent before the first connect when listeners are needed. | `tests/can_transport_checks.cpp`. |
| Repeated connect after success | Returns `true`; native callback registration count stays one. | Safe idempotent connect. | `tests/can_transport_checks.cpp`. |
| Trigger constructed with null parent or refused registration | Constructor calls `mark_failed()`; component reports failed state and receives no subscription. | Correct configuration; root reservation happens before trigger construction. | Host startup checks in `tests/test_startup.py`. |
| Listener keeps payload after callback | Borrowed vector lifetime has ended; retained data must be a copy. | Copy `data` inside `on_can_frame`. | `tests/can_transport_checks.cpp` retained-copy checks. |

## Out Of Scope

- PDO/RMI decoding, declared types, endpoint identity, stores, entities,
  request scheduling, correlation/sequence state or protocol node roles.
- Read-group configuration or any protocol-specific listener count contribution.
- Dynamic unsubscription, listener destruction management or per-frame
  registration/allocation.
- Hidden retry/reordering, arbitrary raw user TX APIs or new traffic.

## Verification

The registry uses `tests/can_transport_checks.cpp` compiled against the narrow
host canbus stub by `python -B tests/test_can_transport.py`, including
reservation, zero/exact/overflow, null/duplicate, successful and failed connect
locks, repeat connect, retained payload lifetime and registration attempts
during dispatch. The same script generates real production configurations and
checks the emitted reservation count, failure check and raw trigger bindings,
including zero raw consumers.

`python -B tests/test_listener_source_contract.py` is a supplementary source
check for the same generic boundary. `ESPHOME_VERSION=2026.10.1 make test` runs
the real ESPHome host startup/control/feedback/restart regressions for the
four-trigger merged configuration and a zero-listener configuration; the
sanitized and bounds variants are run with `ESPHOME_TEST_SANITIZE=1` and
`ESPHOME_TEST_BOUNDS=1`. See `tests/README.md` for the complete command list.
