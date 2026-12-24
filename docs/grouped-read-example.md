# Grouped TEXT raw-API example

Status: maintained backend coverage and raw-API example for an existing
multi-GET operation. It is not a new engine, a product/HA package, a default
selection or a query policy. No unsolicited boot/polling, PDO/RTR, SET, retry or
feedback commands are added; the explicit caller GET is the only transmit.

## Established pair

One peer-1 `multi_get` operation contains two real TEXT members:

| Member | Profile | Unit | Subunit | Property | Local TEXT budget |
| --- | --- | --- | --- | --- | --- |
| NODE name | comfoair | 0x01 | 1 | 0x14 (20) | 32 bytes including NUL |
| HMI text | comfoair | 0x1A (26) | 1 | 0x04 (4) | 32 bytes including NUL |

Both members are `cache: true`, `expose: false` and retain their declared
multi-GET permission. The pair is cross-unit; the accepted multi-GET wire,
encoder and decoder contracts already establish multi-group operations. The 32
byte budgets are caller-local selection bounds, not a universal OEM maximum or a
promise of complete names. The host preserves the exact returned bytes; the
server may truncate its own text at reply capacity.

## Configuration

This is an example/test reader, not a package shipped by the project:

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair

zehnder_comfoair_read:
  id: pair_reader
  rmi_id: comfoair_rmi
  concurrency: 1
  groups:
    - peer: 1
      operation: multi_get
      properties:
        - {profile: comfoair, unit: 0x01, subunit: 1, property: 0x14, cache: true, expose: false, text_capacity: 32}
        - {profile: comfoair, unit: 0x1A, subunit: 1, property: 0x04, cache: true, expose: false, text_capacity: 32}
```

No device traffic occurs until an explicit caller requests the group. In the
pair-only reader the group index is zero. When the pair is merged with the
existing reported-settings/VERSION reader, derive the actual group index from
the configured group order; do not assume index zero across include orders.

## Request and reply

The shared owner/executor sends one real multi-GET transaction. The declared
10-byte request is:

```text
02 02 01 01 11 14 1A 01 11 04
```

It is split by the normal transport into:

```text
00 02 02 01 01 11 14 1A
81 01 11 04
```

The reply is the untagged concatenation of the two NUL-terminated TEXT values in
binding order: first unit 0x01/property 0x14, then unit 0x1A/property 0x04. There
is no per-member success tag or invented partial-success status. The whole group
outcome is read through `copy_outcome(group_index)`.

```cpp
ZehnderComfoAirRead::Sample first, second;
RmiOutcome outcome;
id(pair_reader).request(0);  // pair-only group index
if (id(pair_reader).copy_reported({1, 0x01, 1, 0x14}, first) &&
    id(pair_reader).copy_reported({1, 0x1A, 1, 0x04}, second) &&
    id(pair_reader).copy_outcome(0, outcome)) {
  // first/second: exact TEXT bytes, text_length, length, source identity,
  // receipt time and commit_id. outcome is the one whole-group result.
}
```

The normal positive cases include two distinct strings, a valid NUL-only empty
first value followed by a nonempty second value, and 31 characters plus NUL in
each member (a normal 64-byte reply, transported in fragments). Both returned
values are stored and copied independently with their own source identity and
commit/time; a copied value is not a mutable store alias. Absence, empty text and
numeric zero remain distinct.

Capacity is the derived pair plan `selection2/group1/reply64/request10/value2/
batch2/wire_group2/text32/cache2/sample32/session1`; composition with the existing
settings/VERSION packages is `selection12/group11/cache10/descriptor2/
descriptor_bytes8/sample32/text32/reply64/request10/batch2/wire_group2/value4/
session1/destination1` with one retained merged callback. No numeric member,
one-member stand-in, arbitrary peer query or new protocol mechanism is used.

## Limits

This coverage proves normal host execution/store/copy over the isolated mock bus,
not physical-device behavior, a universal text maximum, or full multi-member/P
completion. Rejection tests are limited to pure typed/static/config bounds; no
malformed/adversarial wire workflow is included.
