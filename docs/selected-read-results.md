# Typed Read Results And Descriptor Queries

The executor decodes each completed read once. It retains declared representation,
exact numeric bits/signedness or text length, and each validated member's encoded
offset/length. Storage receives those values and boundaries with the exact bytes,
source and receipt metadata. Commit checks selection/type/width/copy invariants;
it does not parse the bytes again. Byte/value consistency is the validated
executor caller's precondition. Numeric serving uses the retained typed value.
It copies a source snapshot before entering external publication callbacks.

Text bytes are retained once, in the encoded source buffer; the validated length
provides their boundary, including the terminating NUL. No additional persistent
text array is added to each typed value. PDO numeric cache entries are unchanged.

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
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair

zehnder_comfoair_read:
  id: settings_reader
  rmi_id: comfoair_rmi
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
Its actual manual requests and stored descriptor displays use source+read_part
identities, not package-position indices. `copy_descriptor(source, part, result)`
keeps RANGE and STEP distinct even when optional VERSION groups are merged before
or after the settings groups. `copy_reported(source, sample)` is ACTUAL-only.
Explicit group-index methods in the example remain valid intentional group APIs.

## Timing Contract

Only `timeout: 1000ms` is currently supported. Zero, other positive durations and
half-range-or-larger durations are rejected explicitly, never substituted silently.
The pure engine also marks an unsupported constructor timeout invalid and refuses
starts. A single named `READ_TIMEOUT_MS` constant supplies request expiration and
dependent resource retention; the allocator has no independent timeout override.
The component's configuration setter and schema enforce the same supported value.

This duration is a bounded protocol lifecycle assumption, not indefinite replay
protection or a physical-CAN policy. No autonomous retry is added. Timeout/error/
cancel/late-reply and runtime integration validation are distinct from source,
configuration, compile-only and structured-value unit checks.

Read value, descriptor, reply, text and callback capacities derive selected
requirements. An ACTUAL-only configuration allocates no descriptor slots; each
numeric descriptor reserves four decoded values and four declared-width encoded
values. No endpoint permissions, peer semantics or multi-member authorization
are promoted by this API extension.

The optional common RMI owner is declared once per root and referenced by canonical `rmi_id`; the read client no longer accepts `zehnder_id`. See [common execution ownership](common-rmi-owner.md), including empty/disabled configuration migration.
