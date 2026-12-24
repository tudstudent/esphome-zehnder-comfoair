> Historical foundation API description. The current selected numeric API is
> documented in [selected PDO raw access](selected-pdo-raw-boundary.md).

# Typed decoder foundation (P2, first slice)

This is the first, deliberately bounded slice of the typed-protocol milestone. It
adds a generic exact wire decoder and proves it on one real, already-typed
production path. It does **not** complete the catalogue/typed-data migration.

## What this slice adds

- `components/zehnder_comfoair_q/pdo_decode.h` is a pure header (standard C++
  only, no ESPHome/entity/CAN/logging dependency) reused byte-identically from
  the owner's earlier typed-decoder work, commit
  `6e2c268e314929ddee826a8e3c306fbbf0f3c712` on `pr/strict-pdo-types`.
- The declared type set is explicit and fixed:

  | `PdoType` | Wire width | Notes |
  | --- | --- | --- |
  | `BOOL` | 1 | only `0`/`1` accepted |
  | `UINT8` | 1 | exact unsigned bits |
  | `UINT16` | 2 | exact unsigned bits, little-endian |
  | `UINT32` | 4 | exact unsigned bits, little-endian |
  | `INT8` | 1 | sign-extended to 64 bits |
  | `INT16` | 2 | sign-extended to 64 bits |
  | `INT64` | 8 | full 64-bit two's complement |
  | `NONE` | 0 | always rejected |

- `decode_pdo_value()` rejects a type with no declared width, any payload whose
  length differs from the declared width, and a `BOOL` byte other than `0`/`1`.
  A rejected decode never modifies the caller's output value. `INT64_MIN` and
  sign extension are handled without out-of-range casts.

## The one migrated production path

The PDO 81/82 duration path previously kept a private four-byte little-endian
byte loop. It now decodes through
`decode_pdo_value(PdoType::UINT32, ...)`; the selected-PDO pipeline owns that one
decode and the store/serving split. Observable behavior is unchanged:

- only four-byte payloads publish; every other width is ignored;
- the raw `sensor` still receives the decoded seconds as a float;
- the formatted `text_sensor` still receives the existing human-readable text;
- `0xffffffff` still means "no scheduled change" (`n/a`).

Every duration event has exactly one authoritative decoder; there is no shadow or
old/new dual decode. The raw decoder value is exact, but the published raw sensor
is an ESPHome `float`, so values above 2^24 can round. This slice does not claim
the entity is a raw datastore or that HA floats retain `UINT32` precision. The
later raw-state store slice keeps the exact integer and encoded frame independently
of the entity; see `docs/raw-state-store.md`.

## Deliberately not implemented

- The general numeric `publish_state(size, is_unsigned)` path, the CAN
  `comfoair_on_frame_case` macro and `modulated_fan_speed` are untouched.
- The airflow bitmask parser is untouched until its exact raw representation is
  designed and approved.
- No per-PDO type table is compiled or imported. The earlier 157-row reference
  table stays preserved at the immutable commit above; its unvalidated endpoint
  declarations are not copied into this branch.
- This P2 slice itself adds no raw state store, moving-average/derived values,
  serving adapters, RMI or multi-GET executor, polling change or control
  capability. The later P3/P4 slices add the exact selected raw-state store and
  the definition/selection/serving split; see
  [docs/raw-state-store.md](raw-state-store.md) and
  [docs/pdo-pipeline-foundation.md](pdo-pipeline-foundation.md).

## Mapping gate for the next slice

Migrating the remaining numeric and bitmask bindings needs accepted, per-endpoint
declarations: type, signedness, width, layout and direction for that exact
firmware. Payload width is not evidence of signedness, and a reference table is a
reusable asset rather than final type evidence. Until those declarations are
accepted, the untouched paths keep their existing behavior.

## Tests

- `tests/pdo_decode_checks.cpp` compiled with `g++ -std=c++20 -Wall -Wextra
  -Werror` by `tests/test_pdo_decode.py`, without ESPHome. It covers every
  declared type, every wrong width (0–9 where applicable), unknown enum values,
  `NONE`, invalid `BOOL` values, signed/unsigned boundaries, `INT64_MIN`/`INT64_MAX`
  and failure atomicity against literal expected values.
- `tests/startup_checks.cpp` adds narrow duration-path assertions to the real
  ESPHome host suite: the `UINT32` boundary, adjacent-sentinel and sentinel text,
  and that wrong-width payloads preserve both the raw and formatted state without
  emitting control commands.
- `.github/workflows/ci.yml` runs the pure decoder test as a separate narrow step.

## Credits

The decoder and its assertions are adapted from the owner's typed-decoder work in
commit `6e2c268e314929ddee826a8e3c306fbbf0f3c712`. Protocol type numbering follows
the referenced aiocomfoconnect PDO documentation.
