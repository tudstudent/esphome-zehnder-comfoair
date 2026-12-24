# Selected RMI Reported Reads

`zehnder_comfoair_read` is an optional client of the common
`zehnder_comfoair_rmi` owner, composed with the existing root CAN transport.
It has no default requests, polling,
discovery or writes. Existing controls and requested-setting entities remain
unchanged. There was no implemented settings-readback path to migrate.

## Opt-In Existing Settings

When using local external components, load the root, common RMI and read modules and include
`packages/reported-settings.yml`. The package uses the existing `comfoair` parent.
It adds explicitly named reported raw sensors and three separate GET buttons:
filter lifetime, temperature setting and temperature profile mode setting.
Pressing a button explicitly starts its read; no read happens on setup or sensor
publication. Existing requested controls are not evidence that these reported
values are current.

The package also offers explicit, separate filter RANGE and STEP requests and
buttons that inspect each typed descriptor result; no descriptor field replaces
ACTUAL state. See [typed read results](selected-read-results.md).

The selected contracts are filter unit `0x1c`, subunit 1, property 3 (UINT16),
and temperature and temperature profile mode unit `0x1d`, subunit 1, properties 4
and 8 (UINT8). Their numeric multi-GET permission is not established, so they are
not batched. The property 8 response is stored without inversion: its getter
already performs the established device-side inversion. It is the reported raw
value for the same property used by the existing Requested Temperature Profile
Mode setting; no additional mode mapping, vendor semantics or physical units are
inferred beyond those already established facts.

## Composable Identity Access

Optional `version_readouts.yml` and `reported-settings.yml` share the existing
`reported_settings` reader/owner, in either include order. Their manual actions
use `request(ReadSource, read_part)`; raw ACTUAL access uses
`copy_reported(ReadSource, sample)` and descriptor access uses
`copy_descriptor(ReadSource, read_part, descriptor)`. Identity outcome queries also
require source/read_part. A request/outcome identity resolves only one selected
SINGLE group, never implicit grouped members. Missing/disabled/not-single identities
refuse normally without transmission. The explicit group-index API remains a real
operation for intentional grouped selections, not a deprecated alias.

Callbacks still carry selected index+commit. Composable numeric serving also checks
expected source and representation; VERSION serving snapshots and checks source,
VERSION and commit before eight-digit decoded-value hex publication. No numeric
settings can receive a different package's VERSION result. See
[raw VERSION readouts](version-readouts.md); no semantic version/TIME claim follows.

## Entity-Free Selection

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
outcome)` copies the last completed read result, including errors, cancellation
or timeout, separately from reported source state.

`copy_reported(index, sample)` copies an exact reported sample or returns false
for absence. Samples retain the already decoded exact typed value, declared representation,
exact NUL-inclusive text
or integer bytes, peer/unit/subunit/property, reply CAN identifier, bridge receipt
time and a nonzero commit identity. Fixed-width representations have one declared
width and signedness. `sample.fresh(now, max_age)` uses wrap-safe elapsed time;
there is no automatic expiration or zero-on-error policy. Bad replies preserve
the last-good sample and do not publish it again.

Retrieval, cache and serving are independent. `cache: false` validates a read
without retaining a sample. `expose: true` requires caching; optional
`on_reported` automations receive selected `index` and `commit_id` by value only
after the whole valid batch is committed. `copy_for_serve(index, commit_id,
sample)` rejects stale events. Samples are copies, not borrowed pointers.
`serve_reported_numeric(reader, index, commit_id, sensor)` snapshots the source
before publication and refuses numeric float precision loss outside +/-2^24.
Standard sensor filters may process this output without modifying source bytes.

TEXT selection requires an explicit local `text_capacity` (1..64, including NUL).
It is a client resource budget, not an asserted device text maximum. Unterminated
or over-budget replies fail without truncation. Exact text remains available via
the raw copy API; the numeric adapter does not publish text or invent units.

## Safety, Correlation And Resources

The shipped build-time read definitions retain all known property read contracts
independently of enabled selections. The selection compiler resolves their exact
types and subunits; it does not depend on the mixed command/action catalogue.
Only supported, `none-proven` actual GETs with established unconditional
availability and no unresolved gate can be selected here. A mutating SET for the
same property does not change the separately established GET contract. Conditional
or unknown availability fails closed; this client does not fabricate a provider.
Review-only entries also remain unavailable. Peer-query and read-constructor
metadata are retained separately; unavailable peer/procedure rows cannot be
promoted by selecting them. Read procedure/action features are not enabled by
these property definitions.

Multi-GET needs `operation: multi_get` (implicit for multiple properties), and
every member needs explicit multi-GET permission in addition to normal read
admission. Merely sharing a unit does not confer permission. Grouped wire requests
can include different units when all member contracts permit them; the compiler
does not impose a blanket cross-unit restriction. The currently admitted property
text contract at unit `0x1a`, subunit 1, property 4 supports a selected bounded-text
multi-GET, including the one-member grouped form. Five other text property rows
remain review-only; numeric settings and the unavailable peer-query rows are not
silently promoted to create a multi-member production example. Shared codec tests
with synthetic grouped members are mechanism tests, not endpoint authorization.

GET requests encode opcode/unit/subunit/type/property. Multi-GET encodes group
count and grouped unit/subunit/type-and-count/property lists. The established
responses are **untagged value bodies**, not echoed opcodes or selectors: reply
identity comes from the exact retained binding and CAN source/destination,
sequence and counter. No type is inferred from reply length. Request-flagged,
wrong peer/destination/counter/sequence, malformed, out-of-order, duplicate and
completed-session replies cannot become fresh reported values. Fragmented reads
are bounded by their selected reply budget and the current local 256-byte assembly ceiling.
Timeout is 1000 ms, without automatic retries.

The common owner coordinates actual read/command leases in one shared namespace.
No legacy sender, guard or reserved lane remains. Combined selected concurrency
and concrete current program/fan bursts are validated explicitly; read concurrency
is not silently reduced. Completed leases retain the supported1000ms cooldown.
Finite wire identifiers are not indefinite replay protection; normal feature
checks do not constitute a protocol security certification.

Session count is explicit `concurrency` (1..min(3, enabled groups)). Empty and
all-disabled readers use `concurrency: 0`, omit `rmi_id` and the owner block,
and keep their ID/API with zero selected source/execution storage. A genuinely
unused explicit owner remains rejected.
Destination capacity is the distinct selected
peers plus actual legacy destination 1, without a discovery roster. Batch, request,
reply, cached sample, local text and callback capacities derive from selected
requirements and configured consumers. PDO-only components include no read-engine
or text types and allocate no read sessions, state, batches or discovery.

The used transport prerequisite reserves exactly one internal receiver plus
configured raw automations and one enabled optional common RMI owner. All listeners
register before connect; connect locks registration even if the physical parent
is missing. Null, duplicate, over-budget or late listeners cannot grow the receive
registry during dispatch. This also updates the existing raw-trigger caller; it
does not introduce an RMI dependency into the transport or PDO store.

Tests use the real pinned ESPHome host runtime with only the physical CAN bus
faked. Host/synthetic results are not live-device validation. Board-specific
RAM/flash and target validation remain distinct release checks.

The optional common RMI owner is declared once per root and referenced by canonical `rmi_id`; the read client no longer accepts `zehnder_id`. See [common execution ownership](common-rmi-owner.md), including empty/disabled configuration migration.
