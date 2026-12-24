# NODE ACTUAL entity-free backend example

Status: maintained backend coverage and raw-API example. The generic read client
and common RMI owner already support these rows; this is not a new protocol
capability, a shipped product package or an application/HA feature. No default,
boot, polling, PDO, RTR or SET request is added.

## Established single ACTUAL rows

All six rows are established by the unchanged read facts/codegen after the
source-grounded GET metadata correction:

| Peer | Unit | Subunit | Property | Declared type | Example budget |
| --- | --- | --- | --- | --- | --- |
| 1 | 0x01 | 1 | 1 | UINT8 | — |
| 1 | 0x01 | 1 | 2 | UINT8 | — |
| 1 | 0x01 | 1 | 3 | UINT8 | — |
| 1 | 0x01 | 1 | 4 | TEXT | 32 bytes including NUL |
| 1 | 0x01 | 1 | 5 | UINT8 | — |
| 1 | 0x01 | 1 | 0x14 (20) | TEXT | 32 bytes including NUL |

Property 0x14 GET is a supported ungated read-only ACTUAL GET. The empty-text
rejection is SET-only; a NUL-only GET result is valid empty text, not absence.
The actual GET has no mode/presence check. The local 32-byte NUL-inclusive budget
is a host selection bound, not a proven universal GET/OEM maximum. The firmware
text writer may truncate its underlying name at reply capacity; the host retains
the exact returned bytes and rejects its own over-budget result rather than
truncating or inventing a 33-byte capacity. No universal full-name completeness
is promised.

These remain independent single GET groups. No multi-GET/multi-member permission,
product meaning, unit, side, availability or active operation is inferred.

## Ordinary raw-API example

The following component block is an example to add to a configuration, not a
package shipped by this project. It selects the six cached sources without
exposing HA entities. The buttons are manual operators; no boot or polling read
is performed.

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair

zehnder_comfoair_read:
  id: reported_node
  rmi_id: comfoair_rmi
  concurrency: 1
  groups:
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 1, cache: true, expose: false}
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 2, cache: true, expose: false}
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 3, cache: true, expose: false}
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 4, cache: true, expose: false, text_capacity: 32}
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 5, cache: true, expose: false}
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 0x14, cache: true, expose: false, text_capacity: 32}

button:
  - platform: template
    name: "Read NODE ACTUAL 1"
    on_press:
      - lambda: id(reported_node).request({1, 0x01, 1, 1}, zehnder_comfoair_q::RmiGetType::ACTUAL);
  # Repeat the manual button for properties 2, 3, 4, 5 and 0x14, or call request()
  # from an existing explicit user action. Do not add a boot/poll read.
```

Copies are by source identity and by value, never a borrowed store pointer:

```cpp
zehnder_comfoair_q::ZehnderComfoAirRead::Sample sample;
if (id(reported_node).copy_reported({1, 0x01, 1, 4}, sample)) {
  // sample.value, sample.encoded, sample.text_length, sample.source,
  // sample.received_ms, sample.commit_id and sample.can_id are exact.
}
```

The example performs no reply parsing, no entity-as-source read and no feedback
write. Numeric `reported_numeric()` formatting is presentation only; the exact
UINT8/TEXT bytes remain authoritative.

## Canonical capacities and denials

The actual read-codegen plan for the six single groups is:

| Selection | Groups | Read session | Reply | Sample | Cache | TEXT | Request | Value | Batch/wire groups |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 6 | 6 | 1 | 32 | 32 | 6 | 32 | 5 | 1 | 0 |

`reply` is the per-transaction maximum (the TEXT budget), not a sum of independent
single-group replies. The store keeps four 1-byte numeric samples and two
32-byte TEXT samples (properties 4 and 0x14).

Configuration is rejected when either TEXT row omits `text_capacity`, and a known
review-only/gated NODE row (property 8) is rejected. Property 0x14 is no longer a
denial example; its GET is the corrected positive row. The example is a
single-GET selection only; grouping these rows or adding PDO/request IDs is not
authorized.

## Existing composition

The same reader composes with the existing opt-in `reported-settings.yml` and
`version_readouts.yml` in both include orders. The established reported ACTUAL
and VERSION samples and their publication actions remain intact; the combined
read callback capacity is one merged automation body, an existing behavior.
Exact NODE samples stay independent of those sources. The composed plan is
selection/group 16, cache 14, sample/reply/text 32, request 5, value 4,
descriptor 2, descriptor bytes 8 and callback 1. This is backend coverage, not
full P, product-semantic, device or release completion.

NUL-only GET is stored as valid empty text (`length == 1`, `text_length == 0`),
while a nonempty bounded value preserves its exact returned bytes and source
identity. A host over-budget result is rejected and leaves the prior sample
unchanged; the host never truncates or appends a guessed 33rd byte. Absence,
empty text and numeric zero are distinct outcomes.

## Limits

No new executor/codec/provider/grant, multi-GET permission, active RTR, PDO
request, SET, polling, default HA entity or application package is added. The
properties' units and product semantics are unlabelled. Physical/device
validation, independent source review and final target/config/resource gates
remain separate.
