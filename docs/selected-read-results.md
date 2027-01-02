# Typed Read Results And Descriptor Queries

The executor decodes each completed read once through the shared P2 codecs. It
retains declared representation, exact numeric bits/signedness or text length,
and each validated member's encoded offset/length. Storage receives those values
and boundaries as canonical P2 borrowed views with the exact bytes, source and
receipt metadata before the session is released. The accepted shared P3
`RawStateStore` core validates selection/type/width/canonical/TEXT-shape
invariants and copies exact bytes; stores do not parse the wire again. Numeric
serving uses the retained typed value and copies a source snapshot before
entering external publication callbacks.

Text bytes are retained once, in the stored encoded source buffer. The canonical
P2 `RepresentationValue` is a borrowed view (`encoded` pointer, encoded length,
text length) and contains no inline text array; the P5 retained result DTO holds
only executor-buffer offsets and lengths, and the P5 public sample copy owns the
exact encoded bytes. No additional persistent text array is added. PDO numeric
cache entries are unchanged.

## Shared Store Adoption

P5 ACTUAL results use `RawStateStore<ReadSource, Capacity, Bytes, ...>` directly,
and descriptor results use a fixed array of four positional shared field stores
keyed by the P5 descriptor identity (`source` plus individually established
`RANGE` or `STEP` part). All four positional stores are instantiated and
configured at the compiled descriptor capacity/byte capacity; selected-only
commits and copies use positional store 0/1 for RANGE (minimum and maximum) and
store 0 for STEP (step), leaving the other positional stores uncommitted for
that part. The primary selected-field store is written for every accepted
descriptor result, so its shared-core accepted commit identity is unique and
monotonic across descriptor parts; later selected-field stores validate and
commit the remaining fields without manufacturing an ACTUAL field or placeholder.
The shared core owns bounded selected slots, atomic configure/reconfigure
(clearing samples without resetting the accepted-ID high-water mark), rejection
atomicity and last-good retention, per-store monotonic accepted commit identity
with terminal `IDENTITY_EXHAUSTED`, receipt/origin metadata, wrap-safe
age/staleness and owned snapshots. P5 adds only the RMI source/descriptor
identity policies, selected-field descriptor schema/prevalidation and copy-only
public access. There is no second generic commit/identity allocator in the read
component.

Each accepted source commit gets its own nonzero commit identity from its store;
members of one multi-GET group never share one group token as source/event
identity. Cached ACTUAL members of one multi-member group commit all-or-none:
P5 stages the member commits on a bounded copy of the shared P3 store state and
publishes them only if every cached member is accepted. A rejected member (for
example the terminal shared-store `IDENTITY_EXHAUSTED` boundary or a validation
rejection) produces the whole-group local persistence error outcome
(`STORE_REJECTED` or `IDENTITY_EXHAUSTED`) with no member stored, published,
called back or given a serving token; retained and last-good samples, receipt/
origin metadata and the shared identity high-water remain unchanged. Absence,
present zero and stale are distinct; a rejection consumes no accepted identity,
and the valid members receive distinct nonzero ids only when the group commits.

## Explicit Read Parts

Each selected property may specify `read_part: actual` (default), `range` or
`step`. These are the individually established operations. A combined
`range_step` request is not an established selected operation: the lower wire type
byte is OR-able, but wire formability does not grant a request contract, so the
compiler and the public C++ selection and runtime admission reject it. There is
no alias, fallback or metadata promotion. Non-ACTUAL choices require the
property's separately established RANGE or STEP contract from the corrected
shared selector facts: selectors `0x01..0x08` and `0x0a` are range-capable and
declare `range+step`; selectors `0x00` BOOL, `0x09` TEXT and `0x0b` VERSION are
not range-capable and declare `not-rangeable`. Descriptor admission also requires
normal effect/eligibility/availability admission and the same public runtime
validation as ACTUAL; ACTUAL support alone does not grant descriptor permission.
Text descriptor requests and non-ACTUAL multi-GET are explicitly unsupported,
not inferred from response length.

```yaml
zehnder_comfoair_read:
  id: settings_reader
  zehnder_id: comfoair
  concurrency: 1
  timeout: 1000ms
  groups:
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x1c, subunit: 1, property: 3,
           read_part: range, cache: true}
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x1c, subunit: 1, property: 3,
           read_part: step, cache: true}
```

Explicit `request(0)` and `request(1)` select those configured descriptor
operations. RANGE and STEP have distinct selection and result identities even for
the same endpoint. The canonical shared P2 GET reply has independent
request-Type-selected fields: RANGE returns minimum+maximum only (no actual and
no step), STEP returns step only (no actual and no range), and combined masks are
wire-formable but not selected operations here. `copy_descriptor(index, result)`
copies the selected typed values, source, requested part, explicit presence
(`read_part`, `has_actual`, `has_range`, `has_step`), exact selected-field encoded
bytes and receipt metadata. Unselected fields keep their default placeholder and
must be ignored when their `has_*` flag is false; a default zero is never a
received value. A UINT16 RANGE result therefore holds 4 exact encoded bytes
(minimum then maximum) and a STEP result holds 2 encoded bytes, never an 8-byte
four-field placeholder.

`copy_reported(index, sample)` is ACTUAL-only. No descriptor manufactures an
ACTUAL field, and a RANGE or STEP result never replaces ACTUAL state. ACTUAL and
descriptor selections of the same endpoint have distinct result identities and
independently derived storage. Missing results return false, not zero. An error
preserves last-good state; transaction outcome remains separate.

Descriptor selections may cache results without HA entities; `expose: true` is
not supported for descriptor results. `cache: false` retains no descriptor sample.
The opt-in reported-settings package includes separate explicit buttons to request
the filter RANGE and STEP descriptors and inspect each stored typed result using
its presence flags. It performs no startup read, automatic polling, processing
feedback or control writes.

## Timing Contract

Only exactly `timeout: 1000ms` is supported. Zero and every other duration
(including positive values above or below 1000 ms, negative and boolean values)
are rejected explicitly by the configuration and pure engine rather than
substituted or truncated. A single named `READ_TIMEOUT_MS` constant supplies
request expiration and dependent lease cooldown; the allocator has no independent
timeout override. The component's configuration setter and schema enforce the
same supported value. A released read lease anchors its 1000 ms cooldown at the
engine terminal decision instant (`completed_ms`: completing/error frame,
observed timeout expiry, cancel instant or local failure instant), including
direct `cancel` and `local_failure` calls without any prior `expire` refresh;
the cooldown never uses a stale earlier request, poll or expiry clock.

This duration is a bounded protocol lifecycle assumption, not indefinite replay
protection or a physical-CAN policy. No autonomous retry is added. Timeout/error/
cancel/late-reply and runtime integration validation are distinct from source,
configuration, compile-only and structured-value unit checks.

Completed read outcomes also retain `completed_ms`, the local uint32 uptime
millisecond at which the terminal outcome was decided/finalized (completing or
error frame time, observed timeout expiry instant, cancel instant, or local
transport/store/identity/malformed failure instant). It is distinct from
`received_ms`, which keeps the existing last matched reply-frame receipt time
(0 when no frame matched) and from stored sample `received_ms`/freshness
metadata, which remain source receipt-frame metadata. `completed_ms` uses
wrap-safe uint32 uptime arithmetic (`uint32_t(now - outcome.completed_ms)`); 0 is
legitimate and incomplete/repeated polls do not create or advance it. See
[selected RMI reads](selected-rmi-reads.md#wire-shape-errors-and-resources) for
the complete local/remote, path, absence and example semantics.

Local TEXT budgets and caller-local decode capacities are policy bounds distinct
from the firmware reply writer's reply/assembly capacity with forced NUL or
truncation and from SET write bounds; see
[selected RMI reads](selected-rmi-reads.md#safety-admission-and-scoped-multi-get).

Read value, descriptor, reply, text and callback capacities derive selected
requirements. An ACTUAL-only configuration compiles descriptor capacity/bytes to
zero and selects no descriptor slots; each numeric RANGE descriptor commits,
retains and copies two selected fields and exact selected-field encoded bytes
(minimum then maximum, 2*width), while STEP commits, retains and copies one
field and exact bytes (width). The `DescriptorStore` implementation still
physically instantiates a fixed array of four positional shared field stores at
the compiled descriptor slot/byte capacities: RANGE uses stores 0/1 and STEP
uses store 0, while the other stores receive no commit or copy for that part. It
never manufactures an ACTUAL field, received zero/placeholder field or 4*width
wire body. No endpoint permissions, peer semantics or multi-member authorization
are promoted by this API extension.
