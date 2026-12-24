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
  configured `canbus_id`, reserves the exact configured raw trigger count and
  generates the `on_frame` automations.
- `packages/canbus.yml`, `packages/airflow_constraints.yml` and
  `packages/modulated_fan_speed.yml`: the production receive bindings now live
  under `zehnder_comfoair_q.on_frame`. The physical CAN bus stays configured
  under `canbus:`.

The bounded registry and registration-freeze contract is detailed in
[generic-listener-lifecycle.md](generic-listener-lifecycle.md).

## Receive Contract

- Listener capacity is explicit and reserved before registration. Code
  generation calls `configure_frame_listeners(count)` with exactly the number of
  merged `zehnder_comfoair_q.on_frame` entries, including zero. A null, duplicate,
  unreserved, over-budget or post-connect `add_frame_listener()` returns false
  without changing the registry or listener order.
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

Before, the decoder lived on the physical bus:

```yaml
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

After, the same filters and lambda live on the component transport while the
physical bus keeps its pins and bit rate:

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
            auto pdo_id = id(comfoair)->get_pdo_id_from_can_id (can_id);
            # ...
```

`x`, `can_id` and `remote_transmission_request` keep the same meaning. Optional
diagnostic packages add their own `zehnder_comfoair_q.on_frame` entries and do
not extend the physical canbus; the generated listener budget counts the merged
entries. Do not keep the old `canbus.on_frame` binding for the same frame: each
consumer has exactly one dispatch handler. A configuration with no `on_frame`
entries reserves zero listeners and keeps the native receive callback and send
path operational.

## What Stays Unchanged

- Physical CAN configuration (`platform`, pins, `bit_rate`, `can_id`).
- Entity identities, names, defaults, units, scaling, filters and startup guards.
- The historical inference decoder and the PDO switch in `packages/canbus.yml`.
- Request lists, request delay/interval, command builders, fragmentation and
  sequence handling, including all existing request and command frames.
- No new requests, filters, endpoints, units or controls.

## Validation Limits

Host checks compile the real `CanTransport`/filter code against a narrow fake of
the public Canbus API and verify the C++ generated from the production YAML,
including exact listener budget reservation, rejection/lock branches and both
optional production diagnostic bindings. The Linux ESPHome host suite runs the
complete startup/feedback/command regressions with the four-trigger merged
configuration and a zero-listener configuration; the firmware cross-build
compiles the real ESPHome APIs. No hardware, live bus or protocol mapping
validation is part of this boundary.
