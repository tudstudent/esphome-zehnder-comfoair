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
and descriptor results use four shared field stores keyed by the P5 descriptor
identity (`source` plus individually established `RANGE` or `STEP` part). The
shared core owns bounded selected slots, atomic configure/reconfigure (clearing
samples without resetting the accepted-ID high-water mark), rejection atomicity
and last-good retention, per-store monotonic accepted commit identity with
terminal `IDENTITY_EXHAUSTED`, receipt/origin metadata, wrap-safe age/staleness
and owned snapshots. P5 adds only the RMI source/descriptor identity policies,
four-field descriptor schema/prevalidation and copy-only public access. There is
no second generic commit/identity allocator in the read component.

Each accepted source commit gets its own nonzero commit identity from its store;
members of one multi-GET group never share one group token as source/event
identity. Cached results commit independently and a rejected commit produces a
local persistence error outcome (`STORE_REJECTED` or `IDENTITY_EXHAUSTED`) without
a callback for the rejected source. Absence, present zero and stale are distinct;
a rejection preserves last-good state and consumes no accepted identity.

## Explicit Read Parts

Each selected property may specify `read_part: actual` (default), `range` or
`step`. These are the individually established operations. A combined
`range_step` request is not an established selected operation: the lower wire type
byte is OR-able, but wire formability does not grant a request contract, so the
compiler and the public C++ selection admission reject it. There is no alias,
fallback or metadata promotion. Non-ACTUAL choices require the property's
separately established RANGE or STEP contract (`range+step` or its established
asymmetric form), in addition to normal effect/eligibility/availability admission.
ACTUAL support alone does not grant descriptor permission. Text descriptor
requests and non-ACTUAL multi-GET are explicitly unsupported, not inferred from
response length.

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
the same endpoint. The accepted numeric descriptor contract contains
actual-as-descriptor, minimum, maximum and step in that order.
`copy_descriptor(index, result)` copies these exact typed values, source, requested
part, encoded bytes, receipt metadata and presence. `copy_reported(index, sample)`
is ACTUAL-only. Neither descriptor's actual field is a new ACTUAL sample; a RANGE
or STEP result never replaces ACTUAL state. ACTUAL and descriptor selections of
the same endpoint have distinct result identities and independently derived
storage. Missing results return false, not zero. An error preserves last-good
state; transaction outcome remains separate.

Descriptor selections may cache results without HA entities; `expose: true` is
not supported for descriptor results. `cache: false` retains no descriptor sample.
The opt-in reported-settings package includes separate explicit buttons to request
the filter RANGE and STEP descriptors and inspect each stored typed result. It
performs no startup read, automatic polling, processing feedback or control writes.

## Timing Contract

Only exactly `timeout: 1000ms` is supported. Zero and every other duration
(including positive values above or below 1000 ms, negative and boolean values)
are rejected explicitly by the configuration and pure engine rather than
substituted or truncated. A single named `READ_TIMEOUT_MS` constant supplies
request expiration and dependent lease cooldown; the allocator has no independent
timeout override. The component's configuration setter and schema enforce the
same supported value.

This duration is a bounded protocol lifecycle assumption, not indefinite replay
protection or a physical-CAN policy. No autonomous retry is added. Timeout/error/
cancel/late-reply and runtime integration validation are distinct from source,
configuration, compile-only and structured-value unit checks.

Read value, descriptor, reply, text and callback capacities derive selected
requirements. An ACTUAL-only configuration allocates no descriptor slots; each
numeric descriptor reserves four decoded values and four declared-width encoded
values. No endpoint permissions, peer semantics or multi-member authorization
are promoted by this API extension.
