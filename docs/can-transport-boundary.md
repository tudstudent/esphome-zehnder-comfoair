# CAN Transport Boundary

The `zehnder_comfoair_q` component owns one small transport boundary between the
physical ESPHome CAN component and raw frame consumers. It moves frame
send/receive out of per-endpoint YAML dispatch without changing the decoder,
entities, units, polling, request scheduling or command builders.

## What It Owns

- `components/zehnder_comfoair_q/can_transport.h/.cpp`: one `CanTransport` with
  the single native `Canbus::add_callback` registration, a bounded ordered
  raw-frame fan-out and a raw send adapter. It carries only a classic CAN
  identifier, extended flag, RTR flag and payload bytes. It applies no PDO, type,
  unit, entity or smoothing knowledge.
- `components/zehnder_comfoair_q/can_frame_trigger.h`: a thin automation trigger
  that registers during construction, applies raw identifier/RTR filters and
  forwards matching frames to ESPHome actions with the same arguments as
  `canbus.on_frame`: `x`, `can_id` and `remote_transmission_request`.
- `components/zehnder_comfoair_q/__init__.py`: wires the transport to the
  configured `canbus_id`, reserves the internal selected-PDO root slot plus the
  configured raw trigger count, generates the `on_frame` automations and emits
  the selected-PDO plan/callback bindings.
- `packages/canbus.yml`: the physical CAN bus stays configured under `canbus:`
  and the component's `on_frame` entry is retained only as a diagnostic dump.
  Production PDO receive/serving now uses `pdo_selection`/`on_pdo` through the
  component's CAN frame listener; see
  [selected PDO raw access](selected-pdo-raw-boundary.md).

The bounded registry and registration-freeze contract is detailed in
[generic-listener-lifecycle.md](generic-listener-lifecycle.md).

## Receive Contract

- Listener capacity is explicit and reserved before registration. Code
  generation calls `configure_frame_listeners(listener_count)` with the
  internal selected-PDO root's unconditional one slot plus each merged
  `zehnder_comfoair_q.on_frame` entry, including zero raw entries (root only),
  plus one when the optional read component has any enabled read group. The
  root registers itself before connect; a refused reservation or registration
  marks the component failed. A null, duplicate, unreserved,
  over-budget or post-connect `add_frame_listener()` returns false without
  changing the registry or listener order.
- Each `CanFrameTrigger` registers with the transport during construction, before
  component setup connects the transport. A missing parent or refused
  registration marks the trigger component failed instead of leaving an
  inactive-looking automation.
- The backend `Canbus` callback is registered at most once. Repeated `connect()`
  calls after a successful connection return true without adding another native
  callback. The first `connect()` call locks listener registration, including a
  failed unbound attempt; later reserve/add calls return false.
- A delivered frame carries the identifier, extended flag, RTR flag and the
  payload bytes exactly as ESPHome received them.
- The payload vector is borrowed for the duration of the callback. Listeners
  that keep bytes copy them; nothing retains a pointer to that vector.
- All listeners run in registration order and every matching listener receives
  the frame. The `CanFrameFilter` used by the trigger matches a masked
  identifier and the extended flag, plus the RTR flag only when the YAML entry
  configured one.
- RTR frames are forwarded with their metadata and whatever payload ESPHome
  reports; the transport does not synthesize a requested length.

## Send Contract

`CanTransport::send_data()` forwards to the public
`Canbus::send_data(id, extended, remote_transmission_request, data)` and returns
the real `canbus::Error`. Every Zehnder command is an extended frame, so the
component passes `extended = true` explicitly instead of relying on the bus
component's global identifier mode. Identifier, RTR flag, bytes and command
order are preserved.

- An unbound transport returns `canbus::ERROR_FAILINIT` without sending.
- Frames the classic CAN format cannot carry are rejected with
  `canbus::ERROR_FAIL` without transmitting: more than eight data bytes, a
  standard identifier above `0x7ff` or an extended identifier above
  `0x1fffffff`. This avoids ESPHome truncating a payload. These are standard
  frame limits, not PDO rules.
- A bus error is reported by the caller; no retry is attempted.

## Configuration Migration

Historical before-state only: the old raw bus lambda used a removed helper that
no longer exists on the component:

```yaml
# HISTORICAL before-state; does not compile against the current component.
canbus:
  - platform: esp32_can
    id: comfoair_canbus
    # ...
    on_frame:
      - can_id: 0b00000000000000000000001000000
        can_id_mask: 0b11111000000000011111111000000
        use_extended_id: true
        remote_transmission_request: false
        then:
          - lambda: |-
              auto pdo_id = id(comfoair)->get_pdo_id_from_can_id(can_id);
              # ...
```

After, the raw diagnostic filter and lambda live on the component transport while
the physical bus keeps its pins and bit rate. The current helper is the
namespace-scope `zehnder_comfoair_q::pdo_id_from_can_id(can_id)`:

```yaml
canbus:
  - platform: esp32_can
    id: comfoair_canbus
    # ...

zehnder_comfoair_q:
  on_frame:
    - can_id: 0b00000000000000000000001000000
      can_id_mask: 0b11111000000000011111111000000
      use_extended_id: true
      remote_transmission_request: false
      then:
        - lambda: |-
            auto pdo_id = zehnder_comfoair_q::pdo_id_from_can_id(can_id);
            # Diagnostic raw dump only; typed PDO state uses pdo_selection/on_pdo.
```

`x`, `can_id` and `remote_transmission_request` keep the same meaning. Optional
diagnostic packages no longer add their own `zehnder_comfoair_q.on_frame` entries
and do not extend the physical canbus; P4 migrates their bindings to
`pdo_selection` and `on_pdo` stored-only serving. Do not keep the old
`canbus.on_frame` binding for the same frame: each consumer has exactly one
dispatch handler. Normal typed PDO receive/serving is configured through
`pdo_selection` and `on_pdo` as described in
[selected PDO raw access](selected-pdo-raw-boundary.md); the `on_frame` route is a
diagnostic raw-frame dump only. A configuration with no `on_frame` entries still
reserves and registers the one internal selected-PDO root listener and keeps the
native receive callback and send path operational.

## Selected-PDO Receive Route

The cumulative P4 component implements `CanFrameListener` and registers itself
through `configure_frame_listeners()` before setup connects `CanTransport`;
`on_can_frame()` passes the frame to `receive_pdo()`, which enforces the declared
frame class and selection scope, decodes once through the shared P2
`decode_representation()`, commits to the shared P3 exact store and notifies
post-commit callbacks only on `STORED`. The component `on_frame` automation in
`packages/canbus.yml` is only the diagnostic frame dump. The exact frame class,
endpoint/node/DLC admission, group-independent scope and selection rejection
contract is in
[selected PDO raw access](selected-pdo-raw-boundary.md#receive-and-selection-acceptance-contract).
See [selected PDO raw access](selected-pdo-raw-boundary.md) and
[raw state store](raw-state-store.md).

## What Stays Unchanged

- Physical CAN configuration (`platform`, pins, `bit_rate`, `can_id`).
- Entity identities, names, defaults, units, scaling, filters and startup guards.
- Passive selected reception through `pdo_selection` is the sole PDO source path;
  the former `request_ids` request delay/interval configuration, timer scheduler
  and RTR sender are not accepted or present, with no compatibility alias or
  shadow scheduling authority. Active RMI reads are separate explicit
  `request(group)` calls in the optional `zehnder_comfoair_read` component (see
  [selected RMI reads](selected-rmi-reads.md)); no setup/loop/sensor starts them
  and no RMI/RTR equivalence is invented. Existing command builders, fragmentation
  and sequence handling are preserved, with bounded shared sequence lease/cooldown
  coexistence when the optional read component is active.
- No new requests or controls are implied by passive selection, cache or expose;
  passive selected-PDO receive/serving remains read-only and transmits nothing.
  Explicitly configured application actions stay distinct (for example the
  default climate thermostat's PDO 274/mode profile action, owned by
  P6/application controls; see [existing PDO bindings](pdo-bindings.md)).

## Validation Limits

Host checks compile the real `CanTransport`/filter code against a narrow fake of
the public Canbus API and verify the C++ generated from the production YAML,
including exact listener budget reservation (root + raw entries), rejection/lock
branches and both optional production diagnostic packages. The Linux ESPHome host
suite runs the complete startup/feedback/command regressions with the merged
composition (one internal root listener, one raw diagnostic trigger, all46
selections and three on_pdo callbacks) and a zero raw-trigger configuration
(root listener only); the firmware cross-build compiles the real ESPHome APIs. No
hardware, live bus or protocol mapping validation is part of this boundary.
