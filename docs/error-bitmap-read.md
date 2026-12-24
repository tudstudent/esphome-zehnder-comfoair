# Shared typed ERROR bitmap read

Status: maintained backend/API coverage and usage example for the established
Q unit 3 / subunit 1 / opcode 0x80 error bitmap read. This is not a product
package, a new engine or a polling policy.

## Established operation

One explicit client peer is selected per read. The request is exactly three
bytes:

```text
80 03 01
```

The reply is exactly 32 bytes: four consecutive little-endian UINT64 words at
offsets 0/8/16/24. Bit N of the bitmap is error ID N. The four words are opaque
bit maps, not a scalar UINT64 property, not signed telemetry and not four
properties.

The read is non-clearing and non-acknowledging. It has no producer
clear/reset/acknowledge callback and performs no application-state write.
Opcode 0x82 clear is not selectable and no clear/reset/ACK API exists. There is
no automatic request, polling, OEM cadence, peer recreation, retry or direct-send
path.

Both catalogue caller labels (`client:unit03-sync-getactiveerrors` and
`client:unit03-getactiveerrors-direct`) describe this one operation, not two wire
operations or two send paths.

## Configuration

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair

zehnder_comfoair_read:
  id: q_errors
  rmi_id: comfoair_rmi
  concurrency: 2
  groups:
    - peer: 1
      profile: comfoair
      operation: error_bitmap
      cache: true
      expose: false
    - peer: 2
      profile: comfoair
      operation: error_bitmap
      cache: false
      expose: false
```

`peer` must be explicit 1..63 and `profile` must be `comfoair`. No unit/subunit,
property, opcode, read part or text capacity is accepted for this operation.
Multiple peers are distinct selected operations; a duplicate peer is rejected
even if its cache/expose flags differ. `expose: true` requires `cache: true`.

The two peers above still need the 32-byte reply, four-value and three-byte
request capacity for execution, but only peer 1 allocates a cached result slot
(`bitmap=1`, `bitmap_bytes=32`). A `cache:false`/`expose:false` peer executes
normally and reports an outcome without a persistent sample.

## Request, copy and outcome

```cpp
using namespace zehnder_comfoair_q;

ZehnderComfoAirRead &reader = ...;

// Explicit typed peers only. No zero-argument or first-bitmap helper exists.
reader.request_error_bitmap({1});
reader.request(ReadTarget::for_error_bitmap(2));
reader.request_selection(0);  // validated single-member selection index

ZehnderComfoAirRead::Bitmap bitmap;
RmiOutcome outcome;
if (reader.copy_error_bitmap({1}, bitmap)) {
  // bitmap.words[0..3]: four exact UINT64 words
  // bitmap.encoded[0..31]: exact returned bytes
  // bitmap.target, length, received_ms, can_id, commit_id, present
}
reader.copy_error_bitmap({1}, commit_id, bitmap);       // exact accepted commit
reader.copy_error_bitmap_outcome({1}, outcome);         // whole-operation result
reader.copy_outcome(ReadTarget::for_error_bitmap(1), outcome);
```

`copy_error_bitmap` requires a cached, present sample for the exact peer and
never falls back to another peer, a property, a descriptor or a first bitmap.
The commit overload additionally requires a nonzero matching commit id. The
property-only overloads (`request(group_index)`, `copy_reported`,
`copy_for_serve`, `copy_descriptor`, `copy_outcome(group_index)`) reject bitmap
groups/selections; a bitmap cannot be reached through a property, a property 0
sentinel or an opcode-shaped property.

A successful cached bitmap commit notifies registered raw consumers through the
existing `on_reported` callback with the bitmap selection index and commit id,
independently of `expose`. `expose` only enables serving:
`copy_error_bitmap_for_serve` requires the selected cache/expose state and the exact commit. Raw cached
copy never requires expose. `cache:false`, error, timeout, cancel and
uncommitted results publish no raw notification. Exactly one notification is
made per committed cached bitmap, and a callback that copies the just-committed
sample sees the complete value (no partial publication).

## Shape and failure behavior

The four values must be UINT64 with offsets 0/8/16/24, width 8, no text tag and
fits-within-UINT64. The 32 retained bytes are the exact returned bytes; they are
not reinterpreted as physical units, floats or a second decoder. Rejected shape
coverage is maintained through pure decoder/typed-value/store/configuration and
static checks (31/33-byte, wrong count, wrong offset/width, non-UINT64 or text
tag); it never overwrites a prior valid sample. The maintained suite never feeds
a malformed bitmap reply into the engine. Timeout, cancel, transport error and an
ordinary remote error keep the shared outcome/origin semantics and commit nothing.

## Capacities

Capacities are derived from the declared operation and the actual selected
peers:

- `selection` and `group` count every selected bitmap peer once.
- `bitmap` is the number of cached bitmap peers; `bitmap_bytes` is 32 when
  `bitmap > 0`, otherwise 0. Exactly one sample exists per cached bitmap peer.
  There is no per-error array and no all-catalogue/all-row allocation.
- `reply`, `value` and `request` are at least the operation's 32 bytes, 4 values
  and 3 request bytes whenever any bitmap peer is selected.
- `cache`, `sample`, `descriptor`, `descriptor_bytes`, `batch`, `wire_group` and
  `text` remain the existing property/descriptor-derived counts.

With zero selected groups, no bitmap slot, request capacity or traffic exists and
every bitmap request/copy/outcome API returns false.

## Limits

This documents normal host execution/store/copy over the common owner, engine,
one decoder and canonical reported-result store. It does not claim physical
device behavior, error-label/severity meaning, OEM peer identity, OEM cadence,
a universal full bit-name list, P completion or release acceptance. Rejection
coverage is pure typed/static/config and ordinary timeout/cancel; no
malformed/adversarial/replay workflow is included.
