# Optional Common RMI Execution Owner

Selected read and command clients compose one optional `zehnder_comfoair_rmi` component. It owns
the RMI engine, sessions, local transaction identifiers, sequence/resource leases,
one CAN listener and transmission/completion lifecycle. The read client owns its
selection/admission, exact typed ACTUAL and descriptor stores, raw copy/event APIs
and optional stored-value serving. Physical CAN transport stays generic.

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair

zehnder_comfoair_read:
  id: settings_reader
  rmi_id: comfoair_rmi
  concurrency: 1
  groups:
    - peer: 1
      properties:
        - {profile: comfoair, unit: 0x1c, subunit: 1, property: 3,
           cache: true, expose: false}
```

The root `comfoair` and its normal CAN component are configured as before. Load
all three local external component modules when using the optional read package.
Declare the common owner exactly once. `packages/reported-settings.yml` contains
the new composition for its actual settings and separate range/step reads.

## Migration And Empty Selection

Replace the read client's `zehnder_id` key with `rmi_id` and add the common owner
block. The old read key is not an alias. There are no forwarding headers or duplicate
type/engine definitions: read-only protocol/value/timing primitives reside in
`components/zehnder_comfoair_rmi`; storage/serving remains in the read module.
Update custom includes to the actual new definitions.

An explicit owner without an enabled read or command selection is rejected. A configured
empty or all-disabled reader with `concurrency: 0` is supported without `rmi_id`
and without an owner block. Its ID, setup and public read APIs remain usable:
request/cancel return false, source/descriptor/outcome queries return absence,
and setup is not failed just because there is no parent.

```yaml
zehnder_comfoair_read:
  id: settings_reader
  concurrency: 0
  groups: []
```

Nonempty selections still require canonical `rmi_id` referencing an explicit,
used owner. Pure canonical headers are made available through ESPHome's standard
AUTO_LOAD module marker. The library-only load declares no owner ID, executes no
owner codegen and creates no runtime owner/session/text storage or RMI listener.
Only explicit active owner codegen enables its runtime class. This is not a hidden
default owner, copied type, forwarding header or old-key compatibility path.

Reader selection/cache/descriptor/route capacities are zero for selected-none.
Only its component/ID/lifecycle and actually configured callback bookkeeping
remain; standard zero-length arrays can have nonzero object-size bookkeeping.
No retained source sample, descriptor, execution session or text buffer is created.
Omitting both optional blocks also remains supported. Neither case adds a listener.

## Preserved Behavior And Resources

Public `request(group)`, `cancel(group)`, `copy_reported`, `copy_descriptor`,
`copy_for_serve` and `copy_outcome` keep their read-side meaning. ACTUAL/RANGE/STEP
permissions stay individually checked; combined requests, unavailable peers and
unestablished batches remain denied. No default request, polling, retry, write or
discovery is added. Property1d/1/8 remains Temperature Profile Mode without a
second client inversion. A read or request outcome is never applied command state.

The common owner derives session/destination/request/reply/batch/wire-group/text/
typed-value budgets from its actual read/command consumers and current fixed-program bursts. The reader separately derives
selected/cache/descriptor/sample/callback bounds. No default four-session pool,
unselected command slots or64-peer roster exists. Command-owned requested/pending/outcome and fixed-program credits are allocated for actual selected controls only. Supported
1000ms request/retention timing is unchanged. Current implementation assembly/frame
ceilings are local resource limits, not claims about a global OEM maximum.

The read client registers as the actual completion consumer before any start. It
arms group routing before the owner can transmit. Completion supplies the one
executor decode's typed values/member boundaries; the reader copies exact source
state before accepting consumption. An unconsumed completion stays allocated under
bounded backpressure. Borrowed completion pointers are synchronous only; raw public
access remains by-copy and serving snapshots before external publication.

The root counts its existing internal/raw producers plus ONE optional execution
owner, not an extra listener per client. All existing controls now use typed
command admission and the same owner. No unchecked sender, legacy guard/counter or
reserved lane remains. Timer policy is a separate reviewed project decision with
an actual server-check obligation, not a fabricated readiness observation.
Physical transport, PDO codec/facts/store and downstream processing are preserved.
The common outcome retains explicit LOCAL/REMOTE origin with its raw error/source
metadata; command SERVER_ERROR and PROTOCOL_ERROR do not infer origin from a code.

Normal native/configuration results do not constitute target SDK, hardware,
security certification or completion of any interrupted broader audit.

## Timer Migration

The used common owner now serves selected property SETs and reviewed timer actions
as well as reads. The last unchecked timer sender, legacy guard/counter and
reserved lane are removed. [Timer commands](timer-commands.md) documents exact
server obligations, fixed procedures and derived actual resource budgets. No
completion is APPLIED and no command alters reported source/descriptor stores.
