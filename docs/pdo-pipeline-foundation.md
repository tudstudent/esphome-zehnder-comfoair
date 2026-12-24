> Historical P4 first-increment API description, superseded by the generic
> selected numeric API documented in [selected PDO raw access](selected-pdo-raw-boundary.md).
> Its endpoint-only duration wrappers, `PdoType`/`PdoValue`/`decode_pdo_value`
> and `RawStateStore<M>` API text below are historical and no longer present in
> the current source; see the accepted shared P2 representation codec and P3
> persistent-source core through [shared persistent source store](raw-state-store.md).

# Selected PDO pipeline foundation (P4, first increment)

This is the first bounded increment of the selected-PDO pipeline. It connects the
existing filtered receive route to the existing exact decoder and raw-state store,
then serves the existing duration entities only from a newly stored sample.

It is **not** the full catalogue or a completed PDO migration. Production
definitions and selection remain exactly today's PDO 81/82 `UINT32` durations.
No current mapping is revalidated, no new endpoint is enabled and no numeric or
bitmask path is migrated here.

## Data flow

```text
existing filtered PDO receive lambda
  -> ZehnderComfoAirQ::receive_pdo(endpoint, encoded payload, can_id, extended, rtr)
  -> PdoPipeline definition lookup / explicit selection
  -> existing P2 decode_pdo_value() exactly once
  -> existing P3 RawStateStore commit (value, encoded bytes, receipt ms, origin)
  -> explicit PdoReceiveResult
  -> result-gated ZehnderComfoAirQ::serve_duration_state(raw, text, endpoint)
  -> stored sample only; no frame bytes in the serving adapter
  -> existing raw float sensor + formatted text sensor
```

The filtered YAML route calls `receive_pdo` once at the start of its switch and
passes the result to the 81/82 cases. Only `PdoReceiveResult::STORED` is allowed
to call the serving adapter. A malformed, unknown or otherwise rejected frame
therefore cannot republish the previous value or refresh entity filters.

## Definition catalogue and selection

`components/zehnder_comfoair_q/pdo_pipeline.h` is standard C++ only. It holds:

- an immutable bounded `std::array<PdoDefinition, N>` catalogue of
  `{endpoint_id, declared PdoType}` entries;
- a separate bounded `std::array<uint16_t, M>` selected endpoint-id set;
- the existing bounded `RawStateStore<M>` whose selection is derived from those
  two inputs.

Selection resolves the declaration type; it is not a second hand-maintained type
map. Catalogue capacity does not allocate sample slots: the store capacity is the
selected-id array size, so a declared-but-unselected endpoint is never stored,
exposed, polled or auto-enabled.

Resolution is deterministic and fails closed:

- an endpoint outside the selection returns `IGNORED_UNSELECTED`;
- a selected id without one declaration returns `REJECTED_UNKNOWN_DEFINITION`;
- duplicate or conflicting declarations for that id return
  `REJECTED_DUPLICATE_DEFINITION` (even when the duplicate types match);
- a declaration whose type has no replay width returns
  `REJECTED_INVALID_DEFINITION`;
- a selected id that appears more than once returns
  `REJECTED_DUPLICATE_SELECTION`;
- a frame whose width/encoding does not match the declared type returns
  `REJECTED_FRAME` from the one shared decoder.

Empty definition and selection arrays are valid. There is no received-id
auto-registration, no inference from payload width and no per-frame heap
allocation. The component receive entry also enforces the established PDO
filter/extended/data frame class for direct callers, and requires the supplied
endpoint to agree with the CAN frame identity.

## Store and serving contract

The P2 decoder and P3 store are reused without modification. A stored sample
keeps the exact declared type, integer bits/sign, original encoded bytes,
bridge-monotonic receipt milliseconds and full CAN id/extended/RTR origin.
Rejections leave the previous sample, including its metadata, untouched. A valid
repeated value refreshes reception metadata. The `0xffffffff` value is stored
exactly; only the serving adapter's application presentation maps it to `n/a`
(physical time unit/sentinel meaning is not established; see
[pdo-bindings.md](pdo-bindings.md)).

`ZehnderComfoAirQ::get_raw_state(endpoint_id)` is the real read-through-store API.
`serve_duration_state(raw, formatted, endpoint_id)` accepts only the two entity
pointers and the endpoint id. It reads the stored `UINT32`, publishes the existing
raw float and `seconds_to_human_readable` text, and never decodes or receives CAN
bytes. Existing entity ids, names, units, filters, request schedule, command bytes
and control paths are unchanged.

## Tests

- `tests/pdo_pipeline_checks.cpp`, compiled by `tests/test_pdo_pipeline.py` with
  `g++ -std=c++20 -Wall -Wextra -Werror` and no ESPHome headers: empty, missing,
  unknown, duplicate/conflicting definition and duplicate selection cases;
  declared-but-unselected allocation/update rejection; exact synthetic
  `UINT32`/signed/64-bit/`BOOL` fixtures; every wrong width and invalid `BOOL`
  atomicity; endpoint/source separation; repeated metadata refresh; wrap-safe
  ages; independent definition/selection sets; no heap allocation per receive.
- `tests/startup_checks.cpp` exercises the real ESPHome host path, including
  publish-callback counters that prove malformed and wrong-width frames do not
  republish either duration entity, and direct-call frame-class rejection.
- `tests/test_can_transport.py` checks the generated production binding: exactly
  one selected receive call, result-gated serving without frame bytes, unchanged
  raw filters/other endpoint bindings, and no old mixed receive/publish adapter.

## Limits

This foundation reuses only the existing two duration declarations. It does not
import the 157-row table, add YAML selection configuration, migrate numeric or
bitmask endpoints, add RMI/multi-GET, controls, polling changes, units or new
endpoints. A future endpoint using an existing type still needs a catalogue
definition, a selection entry and an appropriate serving binding; it does not
need another decoder or application wire parser. Broader research-backed library
expansion is a separate later increment.
