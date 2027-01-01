# Typed protocol foundation (P2)

This foundation provides one shared exact representation contract, one declared
RMI/read catalogue with validation, and pure RMI wire codecs. Existing callers
use the shared representation and identifier codecs; replaced private
implementations are removed. It does **not** create a raw store, read executor,
selection/admission framework, outcome state, serving adapter or command engine.

## Context and authority

The original numeric PDO decoder covered only a narrow slice and duplicated part
of the protocol representation knowledge later needed by RMI reads. The shared
contract now follows the established R1.10.0 selector, identifier, GET,
multi-GET and wire-error definitions. Public source of truth in this branch:

- `components/zehnder_comfoair_q/representation.h` — shared representation
  selectors, widths, canonical numeric values and decode.
- `components/zehnder_comfoair_q/rmi_codec.h` — pure RMI identifier, GET,
  multi-GET and wire-error codecs.
- `components/zehnder_comfoair_q/protocol_declarations.json` — retained declared
  RMI unit/property facts with explicit unknowns.
- `components/zehnder_comfoair_q/declaration_validation.py` — declaration
  validation against the canonical representation contract.
- `docs/rmi-wire-codecs.md` and `docs/protocol-declarations.md` — detailed
  contracts, edge cases and examples.

The selected firmware reference evidence remains private outside this repository;
this public documentation states the resulting wire contracts and their limits.

## Shared representation contract

One selector table declares type, width, signedness, byte order and failure
rules. Payload length never determines a type.

| Selector | Adopted name | Width | Decode semantics |
| --- | --- | --- | --- |
| `0x00` | `BOOL` | 1 | `00` -> canonical unsigned 0; every non-zero octet -> canonical unsigned 1; input bytes unchanged |
| `0x01` | `UINT8` | 1 | exact unsigned bits |
| `0x02` | `UINT16` | 2 | little-endian exact unsigned bits |
| `0x03` | `UINT32` | 4 | little-endian exact unsigned bits |
| `0x04` | `UINT64` | 8 | little-endian exact unsigned bits; bit 63 preserved |
| `0x05` | `INT8` | 1 | two's complement, sign-extended to 64 bits |
| `0x06` | `INT16` | 2 | little-endian two's complement, sign-extended |
| `0x07` | `INT32` | 4 | established width-4 little-endian signed selector, not adopted by this cut |
| `0x08` | `INT64` | 8 | full 64-bit two's complement |
| `0x09` | `TEXT` | variable | NUL-terminated bounded text; caller supplies NUL-inclusive capacity |
| `0x0A` | `TIME` | 4 | established width-4 little-endian unsigned raw layout, not adopted by this cut; no TIME decoding or semantic time feature |
| `0x0B` | `VERSION` | 4 | established and adopted raw little-endian unsigned value; no semantic version display |

- There is exactly one BOOL rule for PDO and RMI contexts: non-zero normalizes to
  canonical unsigned `1`. The earlier context-dependent strict PDO variant is
  removed. Original wire bytes stay exact in the caller's input and through the
  borrowed view in `RepresentationValue::encoded`.
- `decode_representation()` rejects unknown selectors, unsupported INT32/TIME
  selectors, wrong fixed widths, and malformed text. Failures never modify the
  output value.
- TEXT requires an explicit NUL-inclusive `text_capacity > 0`. A NUL must occur
  before both the payload length and the capacity. The firmware text reader may
  truncate and drain; this host codec rejects over-budget or unterminated text
  instead of guessing a boundary. No fixed 64-byte universal maximum is
  compiled. `encoded_length` includes the terminating NUL, `text_length`
  excludes it, and bytes after the first NUL remain for the caller's member
  boundary handling.
- `representation_value_fits()` validates canonical fixed-width numeric values
  (matching signedness, width and sign extension) without repairing them.
- Decoded `RepresentationValue::encoded` is a borrowed pointer into the decode
  input. Copy bytes before the input buffer is released or reused.
- Canonical value-to-wire encoding and typed-value sending are not adopted here:
  there is no real typed-value outbound caller in this cut. This foundation grants
  no write permission or bus traffic.

The shared persistent-source store consumes this representation contract
directly: it retains canonical `WireValue`/`RepresentationValue` values and
copies exact encoded bytes for fixed-width and bounded `TEXT` results; see
`docs/raw-state-store.md`.

`ZehnderComfoAirQ::receive_duration_state()` (PDO 81/82) previously lived in a
private four-byte little-endian byte loop inside the serving function. It now
calls `decode_representation(Representation::UINT32, ...)` once, then commits the
decoded `RepresentationValue`, original encoded bytes, origin and receipt time to
the shared raw state store. It returns the store outcome and requires no entity
or processing component.

`ZehnderComfoAirQ::publish_duration_state()` is the optional serving wrapper used
by the production duration entities when `sensor` and `text_sensor` components
are compiled. It calls `receive_duration_state()` and publishes from the accepted
stored sample; a rejected frame falls through to no publication. Observable
behavior is unchanged:

- only four-byte payloads are accepted; every other width is ignored;
- the raw `sensor` still receives the decoded seconds as a float;
- the formatted `text_sensor` still receives the existing human-readable text;
- `0xffffffff` still means "no scheduled change" (`n/a`).

Every duration event has exactly one authoritative decoder; there is no shadow or
old/new dual decode. The raw decoder value is exact, but the published raw sensor
is an ESPHome `float`, so values above 2^24 can round. This slice does not claim
the entity is a raw datastore or that HA floats retain `UINT32` precision. The
raw-state store slice keeps the exact integer, encoded frame and accepted
commit identity independently of the entity; see `docs/raw-state-store.md`.

## Declared protocol catalogue

`protocol_declarations.json` retains the shared RMI/read knowledge independent
of installation selection: 27 units, 169 property declarations, 96 peer-query
records and 21 read-constructor records. Those counts are knowledge accounting,
not supported-operation counts or validated permissions. Declared identities,
selectors, widths, layouts, conditions, operation-specific GET/SET
qualifications, side effects and unknowns are preserved, including the explicit
unit 32 property 13 non-granting eligibility exception and the RF-state lazy
GET side effect. Range capability is declared only for selectors
`0x01..0x08`/`0x0A`; BOOL, TEXT and VERSION are non-rangeable metadata.
GET gates, SET-only guards/conditions and TEXT provenance are operation-specific:
caller-local decode budgets are distinct from unknown OEM GET maxima and from
SET `write_bound`/`set_facts` budgets, and the remote reply writer's forced-NUL
truncation is not presented as host permission to accept truncated input. No
row allocates storage, exposes entities, requests data or authorizes control,
and `multi_get`/capacity metadata is not operation permission. See
[docs/protocol-declarations.md](protocol-declarations.md).

## Pure RMI wire codecs

`rmi_codec.h` declares pure wire shapes only:

- `RmiIdentifier` with validated field encoding and parsing; invalid fields are
  refused instead of silently masked.
- Closed read opcodes `0x01` GET and `0x02` MULTI_GET, GET type flags,
  five-byte GET request shape, independent Type-selected GET reply fields
  (ACTUAL, MIN+MAX, STEP with all seven subsets and explicit presence),
  group-count-first multi-GET request and untagged ordered multi-GET reply
  member boundaries.
- The fourteen established received wire error-table codes; unknown raw codes
  stay caller-owned and decode reports `UNKNOWN_CODE`. `0x2D` is a
  client-internal cancel/result value, not a wire error code.
- Explicit caller capacities and 256-byte protocol assembly bound; no selected
  batch/wire-group capacity macros, no fixed sixteen-group protocol limit and no
  per-member firmware status fields.

See [docs/rmi-wire-codecs.md](rmi-wire-codecs.md) for the complete API contract.
Read execution, session/counter/sequence allocation, matching, assembly,
timeouts, cancellation, error origin, storage, results and serving remain with
the later shared read layer.

## Migrated production callers and removed code

1. **Duration decode** (`ZehnderComfoAirQ::publish_duration_state()`, PDO 81/82)
   now calls `decode_representation(Representation::UINT32, ...)` through its
   message bytes. Observable behavior is unchanged: only four-byte payloads
   publish; the raw sensor still publishes seconds as a float; the formatted text
   still keeps its existing human-readable mapping and `0xffffffff` remains
   `n/a`. Entity floats do not become the exact source authority.
2. **Command identifier construction** (`ZehnderComfoAirQ::send_command()`) now
   fills `RmiIdentifier` and calls `make_rmi_identifier()`. The replaced private
   `get_command_can_id_()` declaration and implementation are removed; there is
   no forwarding wrapper or duplicate packer. `get_command_next_sequence_number_()`
   still supplies sequence values, and command payloads, order, fragmentation,
   RTR/data flags and sequence behavior are preserved.

The legacy generic `publish_state(size, is_unsigned)` and
`comfoair_on_frame_case` PDO paths still infer width from payload length and
retain their old bindings. They are not silently claimed migrated: per-PDO
declarations and the selected PDO pipeline belong to the later P4 increment.

## Failure behavior and limits

- Unknown selectors, unsupported INT32/TIME selectors, wrong fixed widths,
  GET reply bodies whose field count does not match the correlated Type,
  null/truncated input, malformed text and multi-GET trailing bytes fail closed
  and leave caller output/reply/result objects unchanged. Unselected GET reply
  fields remain absent default values rather than received zero data.
- `decode_rmi_get()` decodes the established five-byte GET prefix; longer
  payloads keep the same prefix because firmware consumes four bytes after the
  opcode and outer framing owns frame length.
- Multi-GET TEXT has no wire length tag; its explicit capacity is required for
  boundary parsing. Unknown or caller-local capacities are not treated as OEM
  maxima, local decode budgets and SET write bounds are not interchangeable,
  and multi-GET descriptor/range/step members are not an established operation
  in this cut. The firmware reply writer may force a terminating NUL and
  truncate a long source; host bounded TEXT decoding instead rejects
  over-budget or unterminated input rather than accepting a fabricated NUL.
- Multi-GET reply decoding is all-or-nothing. It reports exact consumed offsets
  and borrowed values, not invented per-member firmware status; the whole-group
  outcome remains executor state.
- No session, transaction, polling, storage, outcome, entity, serving or control
  behavior is introduced; no codec call sends traffic or enables a request.

## Verification

From a POSIX checkout (the project runtime is WSL2/Ubuntu):

```bash
python -B tests/test_pdo_decode.py
python -B tests/test_protocol_declarations.py
python -B tests/test_protocol_source_contract.py
```

The first script compiles and runs `tests/pdo_decode_checks.cpp` and
`tests/rmi_codec_checks.cpp` with `g++ -std=c++20 -Wall -Wextra -Werror`
without ESPHome. The declaration script validates the catalogue and negative
mutations. The source-contract script is supplementary structural evidence only,
not runtime proof. The normal, ASan/UBSan and bounds ESPHome host suites plus
configuration/current-dashboard and representative ESP32-S3 SDK checks are
covered by the project verification workflow; CI runs the pure checks alongside
them.

## Credits

The numeric/BOOL foundation and assertions continue the owner's earlier
typed-decoder work from commit `6e2c268e314929ddee826a8e3c306fbbf0f3c712` and
PR #107. RMI selector, error and framing knowledge follows the established
Zehnder protocol contracts and the referenced aiocomfoconnect protocol
documentation.
