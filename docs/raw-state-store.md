> Historical foundation API description. The current selected numeric API is
> documented in [selected PDO raw access](selected-pdo-raw-boundary.md).

# Raw state store (P3, first vertical slice)

This is the bounded raw-state layer for the refactor. It stores exact,
entity-independent device state for explicitly selected endpoints and proves it
on one already-supported telemetry path: the PDO 81/82 duration values.

It is **not** the full catalogue, a general PDO pipeline, an RMI/multi-GET
executor or a control surface. Those remain later work and are not implied by
this slice.

## Data flow

```text
existing CAN receive automation
  -> selected-PDO pipeline definition lookup / explicit selection
  -> existing exact PdoType/PdoValue decode (once)
  -> RawStateStore<2>.commit(endpoint, type, decoded, encoded bytes, origin, receipt ms)
  -> result-gated serving entity adapter reads the stored sample
```

For the two duration sources the store is authoritative: the serving adapter
publishes what the store returned, not a separate local decode result. There is
no shadow decode, dual path or publish-direct fallback. The catalogue/selection
and receive/serve split is described in
[docs/pdo-pipeline-foundation.md](pdo-pipeline-foundation.md).

## What a sample keeps

`RawStateSample` retains:

- `endpoint_id` and the explicitly declared `PdoType`;
- the exact decoded integer `PdoValue` (raw bits plus signedness);
- the original encoded wire payload in order, up to 8 classic CAN bytes, and its
  length;
- the bridge-monotonic receive time in uint32 milliseconds;
- opaque origin metadata: full CAN id plus extended and RTR flags.

No physical units, side assignment or device timestamp is guessed. The store
does not interpret CAN ids, send requests or apply conversions.

## Selection and bounds

`RawStateStore<Capacity>` is constructed from a fixed `std::array` of
`{endpoint_id, declared PdoType}` selections. This PR selects exactly
`{81, UINT32}` and `{82, UINT32}`. There is no auto-registration by received id,
no per-frame allocation and no YAML selection framework. An empty selection and
an unselected endpoint are valid and simply absent.

Invalid definitions fail closed: a declared type with no replay width (for
example `NONE`) is not selectable, and a repeated endpoint id does not create a
second slot (the first valid definition wins).

## Update contract

`commit()` accepts an **already decoded**, explicitly typed sample. Caller
preconditions: the decoded value is the exact decode of the supplied encoded
bytes for the same declared type and width. The store does not re-decode or
silently repair inputs. It validates, in order:

1. the endpoint is selected;
2. the type equals the selected declared type;
3. the encoded length equals the declared width and is at most 8;
4. the encoded pointer is non-null;
5. the value is canonical for the type: matching signedness, no stray high bits,
   proper sign extension.

A rejected update is atomic: value, encoded bytes, origin and last-good receipt
time are unchanged. That includes malformed frames, which leave the previous
valid sample intact. A valid repeated value is still committed and therefore
refreshes reception metadata.

## Missing, stale, invalid and zero

These are distinct:

- **absent** - the endpoint is unselected or no valid sample has arrived;
- **present** - a sample exists and its age is within a caller-supplied maximum;
- **stale** - a sample exists but is older than the caller's maximum;
- **invalid** - a `commit()` rejection; it is not stored state;
- **zero** - a normal present sample with numeric value `0`.

`get_raw_state(endpoint_id)` returns `nullptr` for absence and a const sample
pointer otherwise. `get_age_ms()` and `status()` use wrap-safe uint32
subtraction. There is no default expiry interval and no autonomous
stale-triggered entity change; the caller owns the policy.

The `0xffffffff` duration sentinel is a valid `UINT32` and is stored exactly. Its
"no scheduled change" `n/a` presentation stays in the serving adapter; it is not
encoded as zero or filtered out of the store.

## Duration serving path

`ZehnderComfoAirQ::receive_pdo()` is the component-owned receive entry: it
enforces the established PDO frame class, captures `millis()` and the actual
frame origin, and calls the selected-PDO pipeline, which decodes the declared
`UINT32` once and commits to the store. Only a `STORED` commit result lets the
YAML route call `ZehnderComfoAirQ::serve_duration_state()`. That adapter takes
only the two entity pointers plus the endpoint id and reads the stored sample; it
never sees frame bytes. The raw float sensor keeps its existing behavior and
filters; the text sensor keeps `seconds_to_human_readable` (including `n/a`). The
store stays exact even where the existing HA float cannot represent values above
2^24 exactly.

Existing entity ids, names, units, filters, request schedule, command bytes and
control paths are unchanged. Receive, store and serve are read-only; they never
transmit control commands.

## Tests

- `tests/raw_state_checks.cpp`, compiled by `tests/test_raw_state.py` with
  `g++ -std=c++20 -Wall -Wextra -Werror` and no ESPHome headers: absence versus
  zero, empty/invalid selections, endpoint separation, exact `UINT32`/`INT64`/
  narrower/`BOOL` bits, retained encoded bytes and origin, atomic rejections,
  same-value refresh, wrap-safe ages, caller staleness and no heap allocation per
  commit.
- `tests/startup_checks.cpp` proves the real ESPHome host path: empty store before
  telemetry, exact stored duration samples and metadata after a real receive, and
  that every wrong classic CAN width preserves the cache, timestamps and both
  entities without transmitting commands.
- `tests/test_can_transport.py` checks the generated duration call still carries
  the endpoint identity and origin metadata on the production binding.
