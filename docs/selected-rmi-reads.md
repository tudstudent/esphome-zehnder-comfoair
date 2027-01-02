# Selected RMI Reported Reads

`zehnder_comfoair_read` is an optional client composed with the existing
`zehnder_comfoair_q` CAN transport. It has no default requests, polling,
discovery or writes. Existing controls and requested-setting entities remain
unchanged.

## Existing Read Path Migration

The previous active PDO RTR solicitation path (`request_ids`,
`request_interval`, `request_delay`, its timer scheduler and `request_pdo` RTR
sender) has been retired. Passive selected-PDO reception through `pdo_selection`
remains the sole PDO source path; the shared read executor below is the sole
active read/request authority. No compatibility `request_ids` alias, second
scheduler or alternate sender remains. Existing controls keep their established
command payloads, order, fragmentation and no-guard sequence behavior; they use
the shared transport sender.

## Opt-In Existing Settings

When using local external components, load both component directories and include
`packages/reported-settings.yml`. The package uses the existing `comfoair` parent.
It adds explicitly named reported raw sensors, explicit GET buttons for the
filter lifetime and temperature setting, and separate filter RANGE and STEP
buttons. Pressing a button explicitly starts its read; no read happens on setup
or sensor publication. Existing requested controls are not evidence that these
reported values are current.

The package also offers explicit, separate filter RANGE and STEP requests and
buttons that inspect each typed descriptor result; no descriptor field replaces
ACTUAL state. See [typed read results](selected-read-results.md).

The currently selectable contracts in that package are filter unit `0x1c`,
subunit 1, property 3 (UINT16), and temperature unit `0x1d`, subunit 1, property
4 (UINT8). Their numeric multi-GET permission is not established, so they are
not batched. Unit `0x1d` property 8 is intentionally not selectable in this cut:
the selected reference facts conflict on its declared selector/representation
and requested-versus-reported object, and shared declaration reconciliation is
still required. No guessed type or blanket "established" claim is made for that
item. The filter/temperature number conversions remain raw/application
presentation, not proven physical units.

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
source state.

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
without retaining a sample. `expose: true` requires caching; optional
`on_reported` automations receive selected `index` and that source's accepted
`commit_id` by value only after the corresponding store commit is accepted.
Each source in a multi-member group receives its own accepted commit identity;
a rejected member is not committed and receives no callback. `copy_for_serve(index,
commit_id, sample)` rejects stale events. Samples are copies, not borrowed
pointers. `serve_reported_numeric(reader, index, commit_id, sensor)` snapshots
the source before publication and refuses numeric float precision loss outside
+/-2^24. Standard sensor filters may process this output without modifying source
bytes.

TEXT selection requires an explicit local `text_capacity` (1..64 including NUL,
and not above an accepted decode bound when one is declared). It is a client
resource budget, not an asserted device text maximum. Unterminated or over-budget
replies fail without truncation. Exact text remains available via the raw copy
API; the numeric adapter does not publish text or invent units.

## Shared Codecs, Declarations And Store

The read component consumes the accepted shared P2 `representation.h`,
`rmi_codec.h`, `protocol_declarations.json` and `declaration_validation.py`
directly. It keeps no private representation, RMI codec or read-fact catalogue;
selection compiles against the validated shared declarations. Exact results are
retained through the accepted shared P3 `RawStateStore` core with P5 RMI source
and descriptor-partition identities. Generic configure atomicity, canonical
value/byte validation, accepted commit identity, exhaustion, receipt metadata,
age/staleness and owned snapshot lifetime come from the shared core.

## Safety, Correlation And Resources

Only supported actual GETs with `none-proven` side effects, established
unconditional availability and no unresolved gate can be selected here. A
mutating SET for the same property does not change a separately established GET
contract. Conditional or unknown availability fails closed; this client does not
fabricate a provider. Review-only entries also remain unavailable. Peer-query and
read-constructor metadata are retained separately; unavailable peer/procedure
rows cannot be promoted by selecting them. Read procedure/action features are not
enabled by these property definitions.

GET is not automatically harmless. In this cut the known side-effecting unit
`0x1b` property 2 RF GET is explicitly denied in selection because no
operation-specific intent/admission prerequisite and truthful uncertainty
outcome contract is implemented; its shared declaration side-effect fact
correction through the retained P2 owner is still pending. Other known
mutating/reset-capable reads remain denied. Any future mutating read selected by
this client must bring its own explicit intent/admission prerequisites and
outcome contract before it can be admitted.

Multi-GET needs `operation: multi_get` (implicit for multiple properties), and
every member needs explicit multi-GET permission in addition to normal read
admission. Merely sharing a unit does not confer permission. The executor, shared
codec and P5 result store support grouped multi-member requests with exact
per-source typed/bytes/source/time identity and a whole-group outcome; there is
no invented per-member firmware status. Grouped wire requests can include
different units when all member contracts permit them. The currently admitted
multi-GET property is unit `0x1a`, subunit 1, property 4 bounded TEXT (including
the one-member grouped form). The required real grouped TEXT pair NODE
`01/01/20` plus unit `0x1a/1/4` is **not yet selectable** in this cut: the shared
P2 declarations still mark NODE `01/01/20` review-only with an unresolved gate
and stale capacity qualification, and still scope multi-GET permission more
broadly than the accepted pair. That shared P2 declaration correction is required
before the real two-member grouped retrieval can be configured end-to-end; P5
does not override those shared facts privately. General NODE text multi-GET,
numeric-pair batching and automatic batching are not authorized.

GET requests encode opcode/unit/subunit/type/property. Multi-GET encodes group
count and grouped unit/subunit/type-and-count/property lists. The established
responses are **untagged value bodies**, not echoed opcodes or selectors: reply
identity comes from the exact retained binding and CAN source/destination,
sequence and counter. No type is inferred from reply length. Request-flagged,
wrong peer/destination/counter/sequence, malformed, out-of-order, duplicate and
completed-session replies cannot become fresh reported values. Fragmented reads
are bounded by their selected reply budget and the 256-byte protocol limit.
Timeout is exactly 1000 ms, without automatic retries.

Outcomes preserve explicit local versus remote origin. A received error frame
retains the raw remote error byte and known/unknown wire-code status; a received
`0x2d` byte is retained as an unknown remote code, never treated as a local
cancel or a wire error-table code. Local timeout, cancel, malformed reply,
fragment-index, overflow, malformed error frame, transport-send and store
rejection causes use separate local cause values and never reuse the remote
wire-error table. A successful reply has no error origin or local cause.

The optional client shares sequence leases with the existing legacy command
producer. At destination 1 at most three read sequences can be active, leaving
one lane available for controls. Legacy payloads/order are preserved when no
read guard is installed; sequence choice can change to avoid an active or
cooling-down read. Active read leases, released read leases and legacy
reservations all hold their sequence for the 1000 ms cooldown; if all four lanes
are active or cooling down, the reservation is refused, the legacy command is
not sent and the guard caller observes failure. No colliding fallback sequence
is fabricated. This protects late replies within that bounded protocol window;
the finite on-wire identifiers cannot identify arbitrarily old replayed frames
after identifier reuse. This is not a replay-resistant transport.

Session count is explicit `concurrency` (1..min(3, enabled groups)); an empty or
all-disabled selection requires 0. Destination capacity is the distinct selected
peers plus actual legacy destination 1, without a discovery roster. Batch,
request, reply, cached sample, local text and callback capacities derive from
selected requirements and configured consumers. PDO-only components include no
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
faked. Host/synthetic results are not live-device validation. Board-specific
RAM/flash and target validation remain distinct release checks.
