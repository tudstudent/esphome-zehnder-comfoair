# Explicit LOG Count And Record Retrieval

Two optional `common` profile operations on unit 0x29/subunit 1 are available in
the existing reader. Neither is passive: traversal may zero malformed record
markers and invoke a storage write. Every call must explicitly acknowledge this
possibility. The backend geometry, physical medium, runtime marker state and
persistence are unestablished. This is not a journal backup or raw storage reader.

| Selection | Request Bytes | Successful Result |
| --- | --- | --- |
| `log_count` | `80 29 01 00` | Exact little-endian uint32 count |
| `log_record` | `81 29 01 00 <index:u16le>` | uint32le + uint16le + uint8 + NUL text |

The mandatory selector is fixed0, not a configurable readiness indicator. A
record index is explicitly uint16; no meaning or installation availability is
inferred from its width. Count has no index argument. Record fields are named
`field0`, `field4`, `field6` because their physical/semantic meanings are unknown;
they are not an identifier, payload length, timestamp or severity by assumption.

```yaml
zehnder_comfoair_read:
  id: reported
  rmi_id: comfoair_rmi
  concurrency: 2
  groups:
    - operation: log_count
      profile: common
      peer: 1
      cache: true
      expose: false
    - operation: log_record
      profile: common
      peer: 1
      index: 0
      text_capacity: 32
      cache: true
      expose: false
```

Use the existing common RMI owner, not a second connection. Merge these groups
into an already configured reader. Selection allocates only selected execution/
cache resources and sends nothing. Cache/expose/acquisition remain independent;
`expose: true` requires cache, but raw committed-sample callbacks do not require
exposure. No default, boot, polling, readiness-probe or feedback request is added.

`text_capacity` is a mandatory local record text budget in 1..249 **including**
the terminating NUL. The seven-byte header plus this budget must fit the current
256-byte local assembly boundary. This is not an OEM maximum. The server's
eight-byte precheck is a minimum total reply, not an eight-byte text maximum.
The shared server writer guarantees a NUL within its reply capacity; text may
already have been truncated there. A NUL at the local budget's end is accepted,
not labelled malformed or assumed complete. Replies beyond the selected local
budget fail rather than being silently truncated. Host success does not prove
the text's original completeness. Returned bytes after a first NUL, if present
within the bounded reply, remain exact raw bytes and acquire no extra meaning.

Invoke only from a deliberate operator/application action:

```cpp
using namespace zehnder_comfoair_q;
const LogTarget target{1, LogOperation::RECORD, 0};
bool started = id(reported).request_log(
    target, LogTraversalIntent::ACKNOWLEDGE_POSSIBLE_MARKER_WRITE);
```

Generic group/selection/tagged property entry points cannot bypass this intent.
Use `LogOperation::COUNT` with index0 for count. Ordinary group and property APIs
retain their previous meaning; LOG is a separate tagged target, not a fake
property. Each target includes peer, operation and record index; count and record0
cannot alias, nor can different peers or record indices.

`copy_log(target, sample)` copies a cached last successful result. `present`,
receive time/CAN source, nonzero commit identity and exact `encoded[0..length)`
are retained. `sample.field0` is uint32 count for COUNT; for RECORD all three
numeric fields have exactly the declared widths, and `text_length` identifies
the text bytes beginning at `encoded[7]`, before its first NUL. No float, text
conversion, physical unit or application parser is needed. The authoritative
wire decode occurs once in the common executor. `fresh(now, max_age)` is a caller
age check, not current server presence or readiness.

The normal `on_reported(index, commit_id)` callback can resolve the selected
target with `copy_selection`, then copy its raw sample. Serving uses
`copy_log_for_serve(index, commit_id, sample)`, which checks exposure and the
exact committed event. Returned copies do not borrow buffers from callbacks.
Uncached retrieval has an outcome but no hidden persistent sample or raw event.

`copy_operation_outcome(ReadTarget::for_log(target), outcome)` retains actual
status, origin/error code, attempted state and SERVER_LOOKUP_REQUIRED. LOG is
conditionally registered; an earlier success never latches presence. Ordinary
remote absence/helper errors preserve prior successful data/time instead of
fabricating zero. Known operation errors include count0x1F, record helper status1,
selector0x1E and width/capacity0x29/0x28; central dispatch errors remain possible.
Zero count and empty-text record are legitimate **present** successful results.

The existing shared 1000ms deadline, credits, fragmentation, correlation and
cooldown apply; there is no retry or automatic confirmation. `cancel_log(target)`
cancels local waiting only, not a remote write. Attempted error/cancel/timeout is
not proof that no marker was modified. A false request return alone is likewise
not a no-mutation guarantee after a transport attempt; inspect the retained
outcome. No source value is synthesized from an ACK or failed request.

Run `python -B tests/test_log_traversal.py` in the pinned offline environment;
`SCOPE_TEST_MODE=asan` and `bounds` select instrumented host checks. Tests exercise
actual generated reader/owner/result paths with ordinary valid replies, not a
physical device or a complete storage/journal acquisition.
