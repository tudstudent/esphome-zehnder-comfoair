# Selected RMI Reported Reads

`zehnder_comfoair_read` is an optional client composed with the existing
`zehnder_comfoair_q` CAN transport. It has no default requests, polling,
discovery or writes. Existing controls and requested-setting entities remain
unchanged.

## Supported Read Architecture

Passive selected-PDO reception through `pdo_selection` is the sole PDO source
path. Existing selected PDO receive caching and optional `on_pdo` serving remain
available for all 46 existing bindings; passive reception, caching and exposure
never transmit frames. Active RMI reads are separate, explicit operations of the
optional `zehnder_comfoair_read` component: a caller invokes `request(group)` from
an automation or button, and no setup, loop, sensor publication or callback
starts a read implicitly. The component schedules only what the caller requests;
it has no autonomous poller, timer scheduler or retry loop.

The previous `request_ids` / `request_interval` / `request_delay` solicitation
configuration, its timer scheduler and its RTR sender are no longer accepted or
present. There is no compatibility alias, shadow scheduler or alternate sender.
That active RTR solicitation is not replaced by an invented RMI/RTR equivalence:
the firmware read contract does not authorize active RTR polling, so passive
selected reception plus explicit canonical RMI reads are the supported method.
Existing controls keep their established command payloads, order, fragmentation
and no-guard sequence behavior; they use the shared transport sender and the
shared sequence guard when the optional read component is active.

## Opt-In Existing Settings

When using local external components, load both component directories and include
`packages/reported-settings.yml`. The package uses the existing `comfoair` parent.
It adds explicitly named reported raw sensors, explicit GET buttons for the
filter lifetime, temperature setting and temperature profile mode, and separate
filter RANGE and STEP descriptor buttons. Pressing a button explicitly starts its
read; no read happens on setup or sensor publication. Existing requested controls
are not evidence that these reported values are current.

The package selects these groups, in configuration order:

| Group | Source | Operation | Retained result |
| --- | --- | --- | --- |
| 0 | filter unit `0x1c`, subunit 1, property 3 (UINT16) | ACTUAL GET | reported raw sensor |
| 1 | temperature unit `0x1d`, subunit 1, property 4 (UINT8) | ACTUAL GET | reported raw sensor |
| 2 | filter unit `0x1c`, subunit 1, property 3 | RANGE GET | selected minimum+maximum descriptor |
| 3 | filter unit `0x1c`, subunit 1, property 3 | STEP GET | selected step descriptor |
| 4 | temperature profile unit `0x1d`, subunit 1, property 8 | ACTUAL GET | raw uint8 reported sensor |

The filter/temperature number conversions remain raw/application presentation,
not proven physical units. Unit `0x1d` property 8 is the accepted selector-1
`CN_UINT8` width-1 value. It is exposed as a raw unsigned value: there is no BOOL
substitution, host inversion or three-state inference. The captured GET 0/1
behaviour and its relationship to the existing requested temperature-profile
setting retain runtime guard/order/producer, APPLIED, persistence and physical
unknowns; this client reports the raw byte and does not claim that relationship
is settled by a reported read.

The package also offers explicit, separate filter RANGE and STEP requests and
buttons that inspect each typed descriptor result with its presence flags; no
descriptor field replaces ACTUAL state. See
[typed read results](selected-read-results.md).

The numeric multi-GET permission of the filter/temperature pair is not
established, so they are not batched. The one accepted grouped TEXT pair is
documented below and is not a general multi-GET grant.

## Entity-Free Selection

```yaml
zehnder_comfoair_read:
  id: settings_reader
  zehnder_id: comfoair
  concurrency: 1
  groups:
    - peer: 1
      properties:
        - profile: comfoair
          unit: 0x1c
          subunit: 1
          property: 3
          cache: true
          expose: false
```

`id(settings_reader).request(0)` explicitly requests the first enabled group.
Group indices and selected property indices follow configuration order; disabled
groups are omitted. `request()` returns whether transmission started, not read
success. Another in-flight request for the same group is rejected; no request is
queued or retried. `cancel(group)` cancels an active read. `copy_outcome(group,
outcome)` copies the last completed read result, including explicit local/remote
error origin, cancellation, timeout or store rejection, separately from reported
source state. Each completed `RmiOutcome` exposes `completed_ms`, the local
uint32 uptime millisecond when the terminal outcome was decided/finalized, in
addition to `received_ms`, which retains the existing last matched reply-frame
receipt time (0 if no reply frame matched). Repeated copies do not advance
completion time.

`copy_reported(index, sample)` copies an exact reported sample or returns false
for absence. Samples retain the already decoded exact typed value, declared
representation, exact NUL-inclusive text or integer bytes, peer/unit/subunit/
property, reply CAN identifier and flags, bridge receipt time and a nonzero
accepted commit identity allocated by the shared persistent-source core.
Fixed-width representations have one declared width and signedness. `sample.fresh(now,
max_age)` uses the shared wrap-safe elapsed time; there is no automatic
expiration or zero-on-error policy. Bad replies preserve the last-good sample and
do not publish it again.

Retrieval, cache and serving are independent. `cache: false` validates a read
without retaining a sample. `expose: true` requires caching. Optional
`on_reported` callbacks fire only for selected sources with `expose: true` and
only after the corresponding store commit is accepted; a cache-only source
(`cache: true`, `expose: false`) retains its exact data and remains readable
through `copy_reported`, but a configured `on_reported` callback does not fire
for it. Each source in a multi-member group receives its own accepted commit
identity on a successful group commit. Cached ACTUAL members of one multi-member
group commit all-or-none through the shared store's bounded copy-and-swap
staging: if any cached member is rejected, the whole-group outcome is a local
store/identity error and no member is stored, published, called back or given a
serving token; retained/last-good state, receipt metadata and identity high-water
stay unchanged. `copy_for_serve(index, commit_id, sample)` is also
exposure-checked and rejects non-exposed sources and stale events. Samples are
copies, not borrowed pointers.
`serve_reported_numeric(reader, index, commit_id, sensor)` snapshots the source
before publication and refuses numeric float precision loss outside +/-2^24;
TEXT samples remain available through raw copies and are not published as
numbers. Standard sensor filters may process this output without modifying
source bytes.

TEXT selection requires an explicit local `text_capacity` (1..64 including NUL).
When the shared declaration gives a local decode capacity, the configured local
budget must not exceed it: the bound is `read_decode.max_bytes` when present,
otherwise `local_encoded_capacity_incl_nul` when present. These are caller-local
decode budgets, not universal OEM GET maxima and not the SET write bounds, which
remain separate `text.write_bound`/`set_facts.text_max_bytes` facts. NODE
`01/01/20`, NODE `01/08`, `01/0b`, `01/0c`, `01/0d` and HMI `0x1a/1/4` have
`capacity_source: "caller-local"`, null `oem_input_capacity_bytes` and null
`read_decode.max_bytes`; their retained local decode capacities including NUL
are NODE `01/01/20`=32, NODE `01/08`=32, `01/0b`=32, `01/0c`=32, `01/0d`=3 and
HMI `0x1a/1/4`=32 bytes. For NODE `01/01/20` and HMI `0x1a/1/4` a
configured `text_capacity` is capped at 32 (1..32 accepted; 33..64 rejected with
`local budget exceeds the accepted local decode capacity`). Rows whose
declaration has neither bound (for example NODE `01/01/04`, unit `0x16` property
3 and unit `0x20` property 3) use the configured 1..64 local budget as their
decode bound, subject to the other operation admission facts and scoped group
permission. The firmware reply writer is bounded by reply/assembly capacity (up
to the 256-byte protocol limit) and forces a final NUL/truncates longer source
text; that remote truncation is not a universal OEM GET maximum or a complete
source guarantee. The P5 host codec instead requires a terminating NUL within
the caller's NUL-inclusive local budget and rejects over-budget or unterminated
replies without truncation; exact accepted text remains available via the raw
copy API. The firmware's exact source-storage allocation maximum and NUL
guarantees beyond captured behaviour are not established here and remain an
explicit unknown of this local decode policy.

## Shared Codecs, Declarations And Store

The read component consumes the accepted shared P2 `representation.h`,
`rmi_codec.h`, `protocol_declarations.json` and `declaration_validation.py`
directly. It keeps no private representation, RMI codec or read-fact catalogue;
selection compiles against the validated shared declarations. Exact results are
retained through the accepted shared P3 `RawStateStore` core with P5 RMI source
and descriptor-partition identities. Generic configure atomicity, canonical
value/byte validation, accepted commit identity, exhaustion, receipt metadata,
age/staleness and owned snapshot lifetime come from the shared core.

GET replies are decoded by the shared P2 codec from the correlated request Type
and declared width, never from reply length. The canonical selected fields are:
ACTUAL `actual`; RANGE `minimum`+`maximum`; STEP `step`; combined masks are
wire-formable but not selected P5 operations. Presence is explicit
(`read_part`, `has_actual`, `has_range`, `has_step`) and unselected fields remain
default UNKNOWN values without encoded spans. Descriptor results never
manufacture an ACTUAL field or 4*width placeholder; they retain only their
selected fields and exact selected-field wire bytes. See
[typed read results](selected-read-results.md).

## Safety, Admission And Scoped Multi-GET

Admission is operation-scoped and fail-closed. Aggregate eligibility and the
declared `text.multi_get` formability metadata are not traffic permission. A
single GET requires a supported actual GET contract, `none-proven` side effects,
an established `none` gate (a null gate means no gate) and a supported presence
classification (`unconditional` or `conditional-actions`). Conditional or
unknown availability fails closed; this client does not fabricate a provider.
Review-only entries remain unavailable except for the explicit accepted NODE
`01/01/20` GET facts described below. Peer-query and read-constructor metadata
are retained separately and cannot be promoted by selecting them.

The same shared final operation admission is enforced at the public C++ runtime
boundary before session/sequence allocation or CAN transmission:
`ZehnderComfoAirRead::configure()` validates every `ReadSelection` and
`ReadGroup`, and the public `RmiEngine::start_get()`/`start_multi_get()` validate
direct calls. The component carries a generated read-only projection of the
accepted shared P2 declarations and P5 operation classification
(`read_admission_table.h`, rendered by `read_codegen.py` and byte-checked in
tests), not a caller-supplied permission flag; invalid hand-built selections,
mismatched representations, combined or non-established read parts, over-bound
text budgets, out-of-scope groups and target violations return failure with no
frame sent and no session or sequence reserved. The generated YAML path uses the
same checked admission.

GET is not automatically harmless. The shared declaration records RF unit
`0x1b` property 2 as `side_effects: lazy-state-initialization-possible` (GET is
not side-effect free). This client denies ordinary safe-read admission for that
property because no explicit operation-specific intent/admission prerequisite and
truthful uncertainty outcome contract are implemented here; it does not invent a
safe probe, mode gate or physical RF procedure, and `observe` is not a safety
grant. Other known mutating/reset-capable reads, such as the preheater
`device-reset-possible` GET, remain denied by their non-`none-proven` side-effect
fact. RANGE/STEP descriptor requests additionally require the property's
established range contract. Range capability follows the shared selector
metadata: selectors `0x01..0x08` and `0x0a` are range-capable and declare
`range+step`; selectors `0x00` BOOL, `0x09` TEXT and `0x0b` VERSION are not
range-capable and declare `not-rangeable`, so descriptor admission for those
selectors is denied. A combined RANGE+STEP request remains wire-formable but is
not an established selected operation.

The accepted NODE `01/01/20` row keeps aggregate `review-only` eligibility while
its GET facts are established: no mode or empty-text gate, NUL-only text results
valid, caller-local bounded capacity, and SET-only empty-first-byte rejection and
32-byte write bound are separate. P5 admits only that exact operation-scoped GET
through the review-only classification. Unit `0x1e` properties `0x0a` and
`0x11` have ungated control GET facts and are admitted for ACTUAL/RANGE/STEP;
their SET-only condition remains in `set_facts`. Unit `0x16` property 2, unit
`0x19` properties 4 and 5 and the other qualified rows carrying SET-only mode
facts (NODE `01/08`, `01/0b`, `01/0c` and `01/0d` below) keep their GET gates
`none` with `none-proven` GET side effects and SET-only mode conditions in
`set_facts`; those corrected GET facts are not an independent admission or
withholding rule. Because their aggregate eligibility remains `review-only`,
P5 still denies those rows as `review-only/unresolved read is unavailable`;
they remain unselectable under P5's review-only policy as P7 endpoint breadth,
not because of a misattributed GET gate or an unsafe/banned GET finding. Other
`review-only` rows without `set_facts` (for example qualified rows in SCHEDULE
unit `0x15` and units `0x20`, `0x25`, `0x27` and `0x2b`) remain denied by that
same aggregate policy when they otherwise pass the GET gate/side-effect
prerequisites; a `review-only` row with another concrete denial (for example
preheater `0x19` property 2 by `device-reset-possible`) keeps that separate
reason.

The two P5 installation-policy withholdings named below are not an exhaustive
list of every unselectable review-only row; other review-only rows that pass
the GET gate/side-effect prerequisites remain denied by the same aggregate
policy. Both families remain P7 endpoint breadth, not firmware GET bans or
unsafe-read findings. First, NODE `01/08`, `01/0b`, `01/0c` and `01/0d` have
pure, ungated GET getters (`gate.kind: none`, `none-proven` side effects) with
the SET-only mode condition recorded in `set_facts`; P5 retains their
withholding because their aggregate eligibility is `review-only` and this cut
does not expand that endpoint breadth. Second, SCHEDULE unit `0x15` subunits
1..10 property `0x01` has a read-only GET fact (no GET gate or side effect),
but P5 retains withholding of the schedule family as P7 endpoint breadth
because the unit family has mutating operation opcodes outside P5. These are
scoped host admission policy decisions; the remaining full-P capability is
still owed and is not excluded or claimed complete.

Multi-GET is limited to the accepted scoped TEXT pair NODE `01/01/20` plus HMI
unit `0x1a` subunit 1 property 4, either member order, and the existing
one-member HMI `0x1a/1/4` grouped form. Each member needs an explicit local
`text_capacity` and uses ACTUAL TEXT formability; general NODE rows, NODE
multi-GET without the HMI member, numeric batches and any extra member are
rejected even where declaration metadata marks `multi_get: true`. The pair
request encodes as two unit/subunit wire groups with exact per-source retained
NUL-inclusive text, exact byte offsets and independent accepted commit identities;
the outcome is a whole-group outcome with no invented per-member firmware status.
No automatic batching or per-member failure status is introduced. Multi-GET wire
bounds are the established group-count byte (`GroupCount` 0..255), 15 properties
per consecutive unit/subunit group and the 256-byte assembly limit; there is no
fixed 16-group protocol bound. Current scoped admission still caps the admitted
forms at one or two wire groups, with remaining endpoint/group breadth owed to
P7.

## Wire Shape, Errors And Resources

GET requests encode opcode/unit/subunit/type/property. Multi-GET encodes group
count and grouped unit/subunit/type-and-count/property lists. The established
responses are **untagged value bodies**, not echoed opcodes or selectors: reply
identity comes from the exact retained binding and CAN source/destination,
sequence and counter. No type is inferred from reply length. Request-flagged,
wrong peer/destination/counter/sequence, malformed, out-of-order, duplicate and
completed-session replies cannot become fresh reported values. Fragmented reads
are bounded by their selected reply budget and the 256-byte protocol limit.
Multi-GET requests also follow the group-count byte, 15-properties-per-group and
256-byte assembly bounds; read planning adds no fixed 16-group limit.
Timeout is exactly 1000 ms, without automatic retries.

Outcomes preserve explicit local versus remote origin. A received error frame
retains the raw remote error byte and known/unknown wire-code status; a received
`0x2d` byte is retained as an unknown remote code, never treated as a local
cancel or a wire-error-table code. Local timeout, cancel, malformed reply,
fragment-index, overflow, malformed error frame, transport-send and store
rejection causes use separate local cause values and never reuse the remote
wire-error table. A successful reply has no error origin or local cause.

Every completed `RmiOutcome` also carries `completed_ms`, the local uint32 uptime
millisecond at which the terminal outcome was decided or finalized, in the same
client uptime clock domain as request/feed/expire/cancel and `received_ms`.
`received_ms` remains the existing last matched reply-frame receipt time (0 when
no reply frame matched) and `completed_ms` is explicitly distinct from it: OK
and remote-error outcomes use the completing/error frame time (both fields carry
that frame time); engine-detected local malformed-error, malformed-reply,
fragment-index and overflow errors use the detecting frame time; timeout uses
the actual observed expiry call instant (not the nominal deadline); cancel uses
the cancel instant; transport-send and component-drain local
validation/store/identity rejections use the local failure/finalization instant
(a store/identity rejection after a completing reply keeps that reply frame receipt
time in `received_ms` while `completed_ms` records the later local rejection).
For example, a timeout after a partial fragment keeps the fragment receipt time
in `received_ms` while `completed_ms` is the later expiry instant, a timeout with
no frame keeps `received_ms` 0 while exposing the expiry instant in
`completed_ms`, and a cancel after a partial fragment keeps the fragment receipt
time in `received_ms` while `completed_ms` is the cancel instant.
`completed_ms` is uint32 uptime milliseconds with wrap-safe comparison
(`uint32_t(now - outcome.completed_ms)`); 0 is a legitimate timestamp.
Incomplete, ignored or mismatched frames do not create or overwrite an outcome;
repeated `copy_outcome` calls, loop polling and delayed serving keep the stored
completion time unchanged, and released or reused sessions do not leak old
timestamps. `completed_ms` is local outcome metadata only, not a CAN wire field,
inferred remote timestamp, traffic permission or HA feature. For multi-member
groups it is the whole-group terminal completion time while accepted stored
source samples keep their own receipt-frame time.

For a completed read session, releasing the session anchors its sequence lease
cooldown at that engine terminal decision instant carried by the session's
`completed_ms` (completing/error frame, observed timeout expiry, cancel instant
or local failure instant), independent of any later request, poll or `expire`
call. A successful direct `cancel` or `local_failure` therefore needs no prior
or additional `expire` clock refresh before its outcome is consumed and the
session released; failed cancellation or local-failure calls on missing,
already-completed or cause-`NONE` cases change no clock, outcome or lease. The
component's transport-send failure path passes its actual failure `millis()`
directly, so the same supplied terminal instant is propagated by the common
engine lifecycle without a wrapper-only extra `expire`.

```cpp
RmiOutcome outcome;
if (id(settings_reader).copy_outcome(0, outcome)) {
  const uint32_t elapsed_ms = uint32_t(esphome::millis() - outcome.completed_ms);
}
```

The optional client shares sequence leases with the existing control producer,
which always targets node 1. At destination 1 at most three read sequences can be
active, leaving one lane available for controls. Control payloads/order are
preserved when no read guard is installed; sequence choice can change to avoid
an active or cooling-down read. Active read leases, released read leases and
control reservations all hold their sequence for the 1000 ms cooldown anchored
at the engine terminal decision instant (`completed_ms`) for a released read
lease, not at an earlier request, poll or `expire` clock; if all four lanes are
active or cooling down, the reservation is refused, the control command is not
sent and the guard caller observes failure. No colliding fallback sequence is
fabricated. This protects late replies within that bounded protocol
window; the finite on-wire identifiers cannot identify arbitrarily old replayed
frames after identifier reuse. This is not a replay-resistant transport.

Session count is explicit `concurrency` (1..min(3, enabled groups)); an empty or
all-disabled selection requires 0. Destination capacity is the distinct selected
peers plus actual control destination 1, without a discovery roster. Batch,
request, reply, cached sample, local text and callback capacities derive from
selected requirements and configured consumers. A multi-member cached ACTUAL
group commit stages the shared `RawStateStore` state through a local
copy-and-swap temporary of that same shared-core store (same validation and
identity authority; no second persistent allocator or heap allocation). The
temporary's stack cost is bounded by the compiled cache capacity and sample byte
capacity
(`RawStateStore<ReadSource, cache, sample, ReadSourcePolicy>`, proportional to
the compiled `ZEHNDER_READ_CACHE_CAPACITY` and `ZEHNDER_READ_SAMPLE_CAPACITY`
values) and exists only for the duration of that group commit. Representative
host measurements (x86_64 g++ 15.2.0; target ABI size may differ) are 216 bytes
for the two-member TEXT pair (cache 2/sample 16), 424 bytes for the
selected-host cache 4/sample 16 configuration, 488 bytes for the reported
package cache 5/sample 2 configuration and 4,872 bytes for a 32-slot/sample 64
store; no heap allocation is used. A one-cached-member group uses the ordinary
single commit directly, and descriptor fields keep their separate fixed
positional stores. Descriptor results have
selected-only logical fields and retained/copied data: RANGE carries two fields
(minimum+maximum), STEP carries one field (step), and there is no manufactured
ACTUAL field, zero-filled received field or 4*width wire placeholder. The
bounded `DescriptorStore` implementation uses a fixed array of four positional
shared-core field stores instantiated and configured at the compiled descriptor
capacity/byte capacity: RANGE commits and reads positional stores 0/1 and STEP
commits and reads store 0, while the other positional stores remain uncommitted
for that part. Thus the emitted `descriptor`, `descriptor_bytes` and `value`
budgets, retained result fields and copied exact bytes are selected-only, while
the physical store storage is the fixed four-store positional template rather
than a dynamically one/two-store allocation. PDO-only components include no
read-engine or text types and allocate no read sessions, state, batches or
discovery.

The transport prerequisite reserves exactly one internal PDO receiver listener,
configured raw automations and, only when any read group is enabled, one optional
read-client listener. No-read, empty and all-disabled read configurations add no
read listener. All listeners register before connect; connect locks registration
even if the physical parent is missing. Null, duplicate, over-budget or late
listeners cannot grow the receive registry during dispatch. This updates the
existing raw-trigger caller; it does not introduce an RMI dependency into the
transport or PDO store.

Tests use the real pinned ESPHome host runtime with only the physical CAN bus
faked. The terminal shared-store identity boundary and all-or-none group
rejection are exercised on the real configured component by
`python -B tests/test_read_terminal_seam.py`, which opts in only through the
whole-target test-build guard `ZEHNDER_RAW_STATE_TEST_ACCESS` and the test-only
`tests/read_privileged_test_fixture.h` bridge over the accepted P3
`RawStateStorePrivilegedTestFixture`; no production setter or layout change is
introduced. `python -B tests/test_rmi_read.py` also runs a clock-lifecycle host
stage over the P5-owned test-only fake physical bus
`tests/components/test_read_clock_canbus` (only failed/delayed physical send and
frame capture are faked): it verifies the actual component transport-send
failure caller anchors lane cooldown at the delayed failure instant and the
component cancel lifecycle anchors at its cancel instant, using real host
`millis()` with literal lane expectations and no private engine/clock access.
Host/synthetic results are not live-device validation. Board-specific
RAM/flash and target validation remain distinct release checks.
