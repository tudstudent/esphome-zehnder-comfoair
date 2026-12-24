# Selected numeric PDO acquisition and optional serving

The component subscribes to the standard CAN transport directly. A valid selected
frame is decoded once using the existing typed codec, then atomically committed
to numeric-only bounded storage. `get_raw_state(StateIdentity{endpoint, any_node,
node})` reads the configured selector; the sample identity records its actual
node and group. Group never participates in the key. Missing returns nullptr.
Raw acquisition and reads require no entities or processing. `on_pdo` is a
post-commit notification with identities, timestamp and a nonzero exact uint64
commit_id by value. Timestamp is provenance, never event identity.

`pdo_selection` entries independently select receive scope (none/wildcard/exact),
cache and expose. Expose requires cache; cache requires reception. Empty selection
allocates no samples. Definitions allocate no histories. `request_ids` remains
the sole polling authority and is not inferred from selection. It is an ordered
list of established solicitation operations, not a generic request allowlist:
known registration, TPDO receive role, declared type/width, availability
condition and the explicit operation fact are checked before any RTR frame.
Address fit, passive receipt and catalogue membership alone do not grant a
request. See `pdo-request-admission.md`. No new RMI engine, discovery or pending
state is introduced.

`pdo_definitions.json` contains the complete 180-row PDO census across all five
profiles: 174 registered, 150 receivable, 24 input-only, six unknown/unregistered.
It is the single build-time fact authority. Unknown or input-only reception is
rejected. Only selected receive definitions enter the generated receive pipeline;
the separate request contract projects the full 180-row operation status into the
generated table so every runtime request can fail closed precisely. Conditions and
receive/input metadata remain explicit.

The five conditional ComfoCool rows 784/785/801/802/803 are input-only and
cannot be selected for reception. Their unresolved automatic availability limits
future input/action admission, not the current 150 receive contracts or all46
bindings. Unit 0x29 logging availability is a later RMI contract; this PDO cut
adds no RMI unit/provider. No compiler role, fact row or admission gate is broadened.

The separate optional pdo_serving.h reads only committed samples, enforces expose
and exact event commit identity plus timestamp, and never parses CAN. The existing 44 plus optional 226/230
bindings retain external filters/maps/moving averages; those never replace raw
samples. Wide integer numeric publication rejects unsafe float values; text/raw
remain exact. Existing UINT32 duration float rendering is presentation, not source
authority. Each duration invocation copies its validated value into a local scalar
before either entity publication, so an external callback that commits a
replacement cannot change the original event's raw or formatted output. No
telemetry, read or adapter operation transmits controls.

The entity-independent boundary and selection migration are one increment because
a standalone generic identity/callback framework would otherwise be unused. Store,
pipeline, component, optional serving and tooling have separate file ownership.

## Commit Identity And Callback Lifetime

Each successful cached commit gets a component/store-scoped, nonzero uint64
commit_id. It increases across every cached endpoint and source, including equal
values received in the same millisecond. Reconfiguration clears samples but never
resets the counter; exhaustion rejects further commits without replacing state.
This is bridge metadata, not Zehnder wire data. Receive-only and rejected frames
do not allocate a commit identity. Millisecond wrap affects age, not identity.

on_pdo arguments are endpoint, selection_any_node, selection_node, sample_node,
sample_group, received_ms and commit_id. All event metadata is passed by value.
During synchronous callback dispatch a nested receive_pdo returns
REJECTED_REENTRANT before decode/store/notification. There is no queue or retry.
All callbacks for the original event therefore observe its unchanged sample.

Raw sample pointers are borrowed until the next successful commit or component
destruction; they are not asynchronous event snapshots. Delayed actions keep value
metadata, not sample pointers. sample_for_serve(selector, received_ms, commit_id)
and every optional serving helper require the exact nonzero commit identity and
configured selector in this component. A stale event cannot serve a replacement
sample, even from the same source with the same timestamp. No timestamp fallback
or old-signature adapter is provided.
