# Shared RMI wire codec contract

`components/zehnder_comfoair_q/rmi_codec.h` is the pure P2 wire contract for
RMI identifiers, read request/reply payloads and received wire error codes. It
is standard C++ only and depends only on `representation.h`; it has no ESPHome,
store, executor, entity or clock dependency.

## Ownership boundary

Owned here:

- Identifier layout, field validation, exact encode/parse and the real command
  sender migration.
- Closed read opcodes, GET type flags, request shape, reply layout, multi-GET
  binding order/grouping and untagged reply member boundaries.
- Established wire error code values and byte decoding.
- Explicit status/failure behavior and protocol size bounds.

Not adopted here: encoded-ID correlation-mask helpers
(`rmi_ids_correlate`/response-expectation construction) have no production
caller in the selected cuts; active reply acceptance and correlation remain with
the shared read executor. Including them as test-only helpers would be unused
scaffolding.

Not owned here:

- Session/transaction identity, sequence or counter allocation, active reply
  matching, fragmentation assembly, timeouts, cancellation and local-versus-
  remote error origin.
- Installation selection, permission/admission policy, request scheduling,
  storage, result retention, callbacks or serving.
- SET, multi-SET, arbitrary raw opcodes, multi-GET descriptor operations or any
  typed-value write path.

A codec call never transmits a frame, allocates a session or authorizes an
operation.

## Identifier

Wire layout of the 29-bit extended identifier (RTR clear):

| Bits | Field |
| --- | --- |
| 28..24 | `0x1F` base (`RMI_ID_BASE = 0x1F000000`) |
| 23..19 | zero |
| 18..17 | sequence `0..3` |
| 16 | request (`1` request, `0` response) |
| 15 | error |
| 14 | multi-frame |
| 13..12 | counter `0..3` |
| 11..6 | destination node `0..0x3F` |
| 5..0 | source node `0..0x3F` |

`RmiIdentifier` carries those fields. `rmi_identifier_fields_valid()` checks
`source`/`destination <= 0x3F` and `sequence`/`counter <= 3`.
`make_rmi_identifier(identifier, can_id)` returns `false` without modifying
`can_id` if any field is invalid; it never masks out excess bits.
`parse_rmi_identifier(can_id, extended, rtr, identifier)` returns `false` for
non-extended or RTR input, a base mismatch or nonzero reserved bits, and does
not modify `identifier` on failure.

`ZehnderComfoAirQ::send_command()` uses this codec for its outbound command
identifier. `get_command_next_sequence_number_()` still owns the legacy
sequence state; it is passed into the codec. The former private
`get_command_can_id_()` packer is removed.

## Wire error codes

The received wire error byte is carried in a DLC-1 error reply with identifier
bit 15 set. `decode_rmi_wire_error(code, error)` returns
`RmiWireErrorStatus::OK` and the matching `RmiWireError` for exactly these
values:

| Code | Enum | Meaning |
| --- | --- | --- |
| `0x0B` | `UNKNOWN_OPCODE` | unknown command/opcode for a known unit |
| `0x0C` | `UNKNOWN_UNIT` | unknown/unregistered unit |
| `0x0D` | `UNKNOWN_SUBUNIT` | unknown/disabled subunit |
| `0x0E` | `UNKNOWN_PROPERTY` | unknown property |
| `0x0F` | `NO_RANGE` | representation cannot provide range/step |
| `0x11` | `UNIT_INDEX_UNAVAILABLE` | unit-local index unavailable / module not ready |
| `0x1E` | `OUT_OF_RANGE` | value out of range |
| `0x1F` | `PERMISSION_DENIED` | gate/permission denied |
| `0x20` | `NOT_ACCESSIBLE` | not gettable / not settable |
| `0x28` | `REPLY_OVERFLOW` | reply buffer too small / assembly overflow |
| `0x29` | `MALFORMED` | payload too short / malformed |
| `0x34` | `BUSY` | busy / pending |
| `0x38` | `FRAGMENT_INDEX` | multi-frame index/duplicate mismatch in response assembly |
| `0x39` | `NO_SESSION` | no free RMI session for an incoming request |

Any other byte returns `RmiWireErrorStatus::UNKNOWN_CODE` and leaves `error`
unchanged; the caller keeps the raw byte truthfully. `0x2D` is explicitly not a
wire error-table code: it is a client-internal cancel/result value and belongs to
executor outcome state, not this enum. Whether a failure was local or received
cannot be inferred from a numeric code alone.

## GET request and type flags

GET flags are `0x10` actual, `0x20` range and `0x40` step. They are not
representation selectors and are OR-able in the wire byte. `rmi_get_type_valid()`
accepts a non-zero subset of `0x70`; formability does not authorize a combined
selected operation.

Request payload:

```text
01 Unit SubUnit Type Property
```

`encode_rmi_get(request, output, capacity, written)` writes exactly five bytes.
It returns `INVALID` for null output or invalid flags, `TOO_LARGE` for capacity
below five, and writes nothing on failure.

`decode_rmi_get(payload, length, request)` decodes the established five-byte
prefix. The firmware consumes four bytes after the opcode and does not reject
trailing bytes at this layer; outer framing owns frame length, so a longer
payload decodes the same first five bytes. Payloads shorter than five bytes,
wrong opcodes or invalid flags return `INVALID` without modifying `request`.
Payloads above `RMI_MAX_PAYLOAD` (256 bytes) return `TOO_LARGE`.

## GET reply body

`decode_rmi_get_reply(request, representation, text_capacity, payload, length,
reply)` decodes one successful GET reply body for the declared representation
and the caller-supplied, correlated `request.type`. Type bits are independent
and select fields in this exact wire order at the descriptor selector width:

| Type | Selected fields in order | Fields | Selector 1 body bytes | Presence flags |
| ---: | --- | ---: | ---: | --- |
| `0x10` | actual | 1 | 1 | `has_actual` |
| `0x20` | minimum, maximum | 2 | 2 | `has_range` |
| `0x30` | actual, minimum, maximum | 3 | 3 | `has_actual`, `has_range` |
| `0x40` | step | 1 | 1 | `has_step` |
| `0x50` | actual, step | 2 | 2 | `has_actual`, `has_step` |
| `0x60` | minimum, maximum, step (no actual) | 3 | 3 | `has_range`, `has_step` |
| `0x70` | actual, minimum, maximum, step | 4 | 4 | `has_actual`, `has_range`, `has_step` |

- The expected fixed-width body length is `selected_field_count * width`; an
  equal-length body is distinguished by `request.type`, never inferred from
  payload length. There are no reply tags. `0x60` never manufactures ACTUAL or
  fills an unrequested field, and `0x40` never manufactures ACTUAL or range.
- `read_part` carries the selected `request.type` mask. `has_actual`,
  `has_range` and `has_step` state which fields were received; `has_range` is
  true only when both `minimum` and `maximum` are present. Only selected
  fields are populated. Unselected `RepresentationValue` fields remain default
  `RepresentationValue{}` values (`representation == UNKNOWN`, null `encoded`,
  zero lengths) and must not be treated as received zero or default data; check
  the presence flags/mask before reading a field.
- TEXT is supported only when `Type` selects ACTUAL alone (`0x10`). It consumes
  its NUL-terminated bytes within `text_capacity`; the consumed length must
  equal the complete payload length, so bytes after the terminating NUL are
  rejected as trailing body data. Any TEXT request with range or step bits
  returns `UNSUPPORTED`.
- A success body must contain exactly the selected fields and no trailing or
  appended status/error byte. Success versus error is classified by identifier
  bit 15 and execution context before this success-body decoder is called:
  error-only DLC-1 payloads use `decode_rmi_wire_error`, and a successful value
  byte such as `0x0C` is data, not an error body.

`RepresentationValue::encoded` inside each populated reply field is borrowed
from `payload`; `encoded_length` is the exact declared width (or NUL-inclusive
length for TEXT). Copy the bytes before the payload buffer is released or
reused. `length > RMI_MAX_PAYLOAD` returns `TOO_LARGE`. Unsupported selectors
(INT32/TIME) return `UNSUPPORTED`; unknown selectors, invalid Type flags,
wrong selected-field counts, wrong widths, truncated/trailing bodies and
malformed text return `INVALID`. Every failure leaves `reply` unchanged.

Formability is not admission: the read planner/executor decides which selected
request parts are allowed. Combined range+step is not automatically an admitted
selection.

## Multi-GET

### Binding and request

A binding is an ordered caller-owned array of `RmiMultiGetBindingItem` plus a
count. The P2 codec allocates no item/group arrays and imports no selected
capacity macros.

Request payload:

```text
02 GroupCount { Unit SubUnit TypeAndCount Property[count] } * GroupCount
```

- `GroupCount` is one byte. An empty binding (`count == 0`) encodes the
  wire-valid `{0x02, 0x00}` payload; the non-empty selection policy belongs to
  the caller/planner.
- Consecutive items with the same unit, subunit and type flags form one wire
  group. `TypeAndCount` has type flags in the high nibble and property count
  `0..15` in the low nibble.
- This foundation's established multi-GET operation is actual-value
  (`type_flags == 0x10`). Descriptor/range/step members return `UNSUPPORTED`;
  no unestablished reply boundary is guessed.
- TEXT items require an explicit positive caller `text_capacity`; without it the
  binding is invalid because an untagged reply cannot establish member
  boundaries.
- A consecutive group with more than 15 items returns `UNSUPPORTED`; the caller
  must present a binding that fits the wire field. No fixed sixteen-group
  protocol limit is imposed.
- The encoder applies the protocol 256-byte assembly limit and the caller's
  output capacity; exceeding either returns `TOO_LARGE`. Validation and sizing
  complete before any output byte is written, so failure leaves `output`
  unchanged.

### Reply

The response is the untagged concatenation of values in binding order. There
are no reply tags, so `decode_rmi_multi_get_reply(binding, payload, length,
result)` uses the binding's declared identities and representations:

- Every member must decode and the complete payload must be consumed. TEXT
  consumes through its first NUL within its declared capacity and the next
  member begins immediately after; fixed-width values consume their declared
  width.
- The caller supplies result storage through `RmiMultiGetResult::items` and
  `capacity`. Result entries receive the binding identity, representation,
  borrowed `RepresentationValue` and exact `encoded_offset`.
- There is no partial success and no invented per-member firmware status field.
  Any malformed, truncated, over-budget or trailing data returns `INVALID` and
  leaves `result` and its existing entries unchanged. Insufficient result
  capacity returns `TOO_LARGE`.
- Whole-group outcome, matching, timeout and error-origin handling remain read
  executor responsibilities.

## Status values and bounds

`RmiCodecStatus` values: `OK`, `INVALID` (malformed input/state), `UNSUPPORTED`
(established concept not adopted here or unsupported member form), `TOO_LARGE`
(caller buffer/result capacity or protocol assembly bound exceeded). Failure
functions set `written` to zero where present.

`RMI_MAX_PAYLOAD` is the established 256-byte assembly cap. TEXT has no compiled
global maximum; capacity is always an explicit caller parameter and is never an
OEM protocol maximum.

## Usage

```cpp
#include <cstddef>
#include <cstdint>
#include "components/zehnder_comfoair_q/rmi_codec.h"

using namespace zehnder_comfoair_q;

void encode_and_decode_get() {
  RmiGetRequest request;
  request.unit = 0x1c;
  request.subunit = 1;
  request.property = 3;
  request.type = static_cast<uint8_t>(RmiGetType::ACTUAL);

  uint8_t message[8] = {};
  std::size_t written = 0;
  if (encode_rmi_get(request, message, sizeof(message), written) != RmiCodecStatus::OK)
    return;

  const uint8_t reply_bytes[] = {0xfe, 0xff};
  RmiGetReply reply;
  if (decode_rmi_get_reply(request, Representation::UINT16, 0, reply_bytes,
                           sizeof(reply_bytes), reply) == RmiCodecStatus::OK &&
      reply.read_part == 0x10 && reply.has_actual && !reply.has_range &&
      !reply.has_step) {
    const uint16_t exact_value = static_cast<uint16_t>(reply.actual.numeric.raw);
    (void)exact_value;  // reply.actual.encoded remains borrowed from reply_bytes;
                        // unselected fields remain absent, not received zeros
  }
}

void decode_range_step_get() {
  RmiGetRequest request;
  request.unit = 0x1d;
  request.subunit = 1;
  request.property = 8;
  request.type = 0x60;  // minimum, maximum, step; no actual

  const uint8_t reply_bytes[] = {0x00, 0x01, 0x01};
  RmiGetReply reply;
  if (decode_rmi_get_reply(request, Representation::UINT8, 0, reply_bytes,
                           sizeof(reply_bytes), reply) == RmiCodecStatus::OK &&
      reply.has_range && reply.has_step && !reply.has_actual) {
    const uint8_t minimum = static_cast<uint8_t>(reply.minimum.numeric.raw);
    const uint8_t maximum = static_cast<uint8_t>(reply.maximum.numeric.raw);
    const uint8_t step = static_cast<uint8_t>(reply.step.numeric.raw);
    (void)minimum;
    (void)maximum;
    (void)step;  // each encoded span remains borrowed from reply_bytes
    // reply.actual is absent; do not read it as a received zero value.
  }
}
```

```cpp
#include <cstddef>
#include <cstdint>
#include "components/zehnder_comfoair_q/rmi_codec.h"

using namespace zehnder_comfoair_q;

void encode_and_decode_multi_get() {
  RmiMultiGetBindingItem items[2] = {
      {29, 1, 4, Representation::UINT8, 0x10, 0},
      {28, 1, 8, Representation::UINT8, 0x10, 0},
  };
  RmiMultiGetBinding binding{items, 2};

  uint8_t request_payload[16] = {};
  std::size_t request_length = 0;
  if (encode_rmi_multi_get(binding, request_payload, sizeof(request_payload),
                           request_length) != RmiCodecStatus::OK)
    return;

  const uint8_t reply_payload[] = {2, 1};
  RmiMultiGetItemResult results[2] = {};
  RmiMultiGetResult result{results, 2, 0};
  if (decode_rmi_multi_get_reply(binding, reply_payload, sizeof(reply_payload), result) ==
      RmiCodecStatus::OK) {
    const uint8_t first = static_cast<uint8_t>(result.items[0].value.numeric.raw);
    (void)first;  // result.items[].value.encoded remains borrowed from reply_payload
  }
}
```

## Edge cases

| Trigger | Behavior |
| --- | --- |
| Identifier field exceeds its wire width | Encode returns `false`; output unchanged; no masking |
| Standard/RTR/non-RMI frame passed to parser | Returns `false`; identifier unchanged |
| Error byte `0x2D` or unknown code | `UNKNOWN_CODE`; output enum unchanged; caller retains raw byte |
| GET request with trailing frame bytes | First five bytes decode; outer framing owns extra bytes |
| GET ACTUAL reply with trailing bytes beyond fixed width or TEXT NUL | `INVALID`; reply unchanged |
| GET reply body count does not match selected `Type` fields | `INVALID`; reply unchanged |
| GET unrequested four-value body for `0x10`/`0x20`/`0x30`/`0x40`/`0x50`/`0x60` | `INVALID`; reply unchanged |
| GET equal-length `Type` selections (`0x10`/`0x40`, `0x20`/`0x50`, `0x30`/`0x60`) | Correlated `request.type` selects fields; no length inference |
| GET range/step with TEXT | `UNSUPPORTED` |
| GET unselected fields after a successful decode | Remain default `UNKNOWN` `RepresentationValue{}`; not received zeros |
| Multi-GET binding with >15 same-group items | `UNSUPPORTED`; output unchanged |
| Multi-GET with 20 separate wire groups | Accepted if within caller capacity and 256-byte assembly cap |
| Multi-GET TEXT member with zero capacity | `INVALID` binding |
| Multi-GET numeric member with a non-zero text capacity | `INVALID` binding |
| Multi-GET reply short, long, unterminated text or over capacity | `INVALID`; result unchanged |

## Verification

`tests/rmi_codec_checks.cpp` provides literal wire expectations for every
identifier field, all 14 wire errors and unknown bytes, GET request/reply
shapes and flag negatives, all seven independent Type-selected reply subsets,
equal-length Type discrimination, signed/unsigned multi-byte widths, presence
and absent-field sentinels, TEXT boundaries, multi-GET grouping/order/offsets,
20-group acceptance, 256-byte refusal, atomic failures and binding negatives.
Run it through `python -B tests/test_pdo_decode.py`. The real sender identifier
migration is checked in the ESPHome host suite by `tests/startup_checks.cpp`.
