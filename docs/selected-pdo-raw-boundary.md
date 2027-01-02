# Selected numeric PDO acquisition and optional serving

The component subscribes to the standard CAN transport directly. A valid selected
frame is decoded once through the accepted shared P2 representation codec
(`decode_representation()`), then atomically committed through the accepted
shared P3 persistent-source core (`RawStateStore<StateIdentity, Capacity, 8,
PdoStatePolicy>`). `StateIdentity` has four fields:
`{endpoint, any_node, node, group}` with defaults `{0, true, 0, 0}`. The selector
key uses `endpoint` (0..0x3FFF) plus `any_node`/`node` (0..0x3F); `group` is
actual sample provenance only and never participates in the key (configured
selectors use `group = 0`). `get_raw_state(StateIdentity{endpoint, any_node, node,
group})` reads the configured selector; the sample identity records its actual
`node` and `group`. `PdoStatePolicy` supplies the PDO validity, lookup, wildcard/
exact match and overlap rules to the shared core; the shared core itself defines
no PDO group/node policy. Missing returns nullptr. Raw acquisition and reads
require no entities or processing. `on_pdo` is a post-commit notification with
identities, timestamp and a nonzero exact uint64 commit_id by value. Timestamp is
provenance, never event identity.

The selected-PDO root is itself a `CanFrameListener`. Code generation computes
`listener_count = 1 + len(config.get(CONF_ON_FRAME, [])) + _read_listener_count(CORE.config)`
and emits a checked `configure_frame_listeners(listener_count)` before
constructing raw triggers. The optional read component adds one listener only
when a read group is enabled.
That configuration reserves the complete transport budget and registers the root
(self) before setup connects; a refused reservation or registration returns
false and marks the component failed. Code generation likewise marks the
component failed when `set_pdo_selection()` or `add_pdo_commit_callback()`
refuses the generated configuration. `setup()` only connects (and marks the
component failed, returning without scheduling requests, if the pre-connect root
registration is missing or the transport connect fails). There is one
root listener even with an empty selection, raw one diagnostic trigger adds one
more, and `on_pdo` callbacks or selections never add listeners. The generic
transport registry itself remains protocol-neutral; see
[generic listener lifecycle](generic-listener-lifecycle.md).

`pdo_selection` entries independently select receive scope (none/wildcard/exact),
cache and expose. Expose requires cache; cache requires reception. Empty selection
allocates no samples. Definitions allocate no histories. Selection, cache and
expose never generate polling or RTR solicitation traffic. Passive selected
reception is the sole PDO source path; the former `request_ids`/interval/delay
configuration, its timer scheduler and RTR sender are not accepted or present, and
no compatibility aliases or shadow polling authority remain. Active RMI reporting
reads are separate explicit `request(group)` calls of the optional
`zehnder_comfoair_read` component (no setup/loop/sensor automatic request, no
invented RMI/RTR equivalence); see [selected RMI reads](selected-rmi-reads.md).
Existing explicit controls remain separate with their established command
payloads/order/fragmentation and shared sequence guard; no implicit request,
discovery or pending state is added to the PDO pipeline.

`pdo_definitions.json` projects the complete 180-row PDO census across all five
profiles: 174 registered, 150 rows with a P4 receive role, 24 P7 input-admission
rows (`bridge_roles: ["input"]`: 11 fixed-ID RPDO-only rows 513–523 plus 13
conditional/group-dependent RPDO-only rows 784, 785, 801–803 and 1024–1031; the
13 are a subset of the 24, not an additional count), and six
bounded-absent/unregistered rows (PDO IDs 524, 1056 and 1124–1127) with
`not-applicable` safety/eligibility and no type, width, direction, unit, handler
or payload contract assigned. The 24 P7 rows are firmware-registered
receive-capable RPDOs with local consumers; P4 refusing to select them for
passive receive is P4/P7 input-admission allocation policy, not absence of a
firmware RPDO receive path. It is the single build-time projection of the
shared PDO declaration contract. Unknown/absent rows and P7 input-only rows are
rejected for P4 passive receive. Only selected definitions enter generated
C++; no full feature catalogue is loaded. Conditions and receive/input metadata
remain explicit in the row fields.

`selection_codegen.py` validates every registered row's selector, type name,
width, signedness and endianness against the accepted shared P2 declaration
authority (`declaration_validation.py` canonical representation table); there is
no second local representation table. The selected numeric PDO pipeline accepts
only adopted fixed-width numeric representations (`BOOL`, `UINT8`, `UINT16`,
`UINT32`, `UINT64`, `INT8`, `INT16`, `INT64`); TEXT, VERSION and unadopted
INT32/TIME reject the plan. Code generation emits the accepted shared
`zehnder_comfoair_q::Representation::<TYPE>` enumerator and `decode_representation`
is the one decode in `PdoPipeline::receive`.

### Passive Bridge Receive Semantics

Passive PDO receive is uniform for all 150 receive rows and group-independent:
the selected endpoint's declared type/width and explicit wildcard/exact node scope
are the admission contract. The received `group` byte and full CAN origin are
parsed and retained as exact actual-frame provenance in every stored sample and
callback/serving event; group is not a per-row declaration, filter, mask or store
key. This is the P4 passive bridge contract, distinct from the controller's
firmware-local registry receiver semantics (wire_id `(pdo_id<<14)|(group<<6)|node`,
runtime group byte = local node id, and firmware-local template group-bit
intersection). That device-side registry behavior remains controller behavior; P4
does not emulate registry routing and never imposes an observer group policy,
per-row group mask, all-bits mask or new group key. Group value `0` is a valid
received group for passive admission.

The 24 P7 input-admission rows are projected with bounded `condition_fact` metadata
and cannot be selected for P4 reception. These `condition_fact` strings record
established registration/consumer conditions and explicit unknowns; they are not
an exhaustive firmware execution contract.

- **ComfoCool 784/785/801–803** (5 conditional rows): device-dependent
  availability during startup connection; 784/801–803 are available only in one
  startup connection phase, while 785 is available in that phase and in a
  subsequent startup connection phase. The exact runtime device state,
  configuration and station conditions are unresolved; absence of traffic or
  availability in other startup phases does not prove ComfoCool absent; physical
  unit and runtime applicability remain unresolved.
- **CO2 per-group 1024–1031** (8 conditional rows, `conditional: true`): for
  row `0x400+k` (`k = 0..7`), availability is device-dependent and conditional
  on device group configuration and per-group peer population. The device group
  index is independent of row offset `k`: a qualifying device group can make
  row `k` available, and multiple device groups can make the same row ID
  available with independent per-group destinations. The per-group peer-count
  requirement increases with row offset `k`; the row uses the declared UINT16
  representation with 2-byte length. Runtime group set, multiplicity, per-group
  peer counts, peer identity and the exact meaning of device-side registration/
  availability conditions remain unresolved.
- **Fixed RPDO-only 513–523** (11 rows, `conditional: false`): registered fixed
  RPDO with no TPDO; device-side availability and consumer conditions are
  observed but their exact runtime conditions and semantic meaning remain
  unresolved (no operational meaning is assigned). These are direct fixed
  registration and consumer paths, distinct from the shared generic RPDO
  registration/consumer family, and are not gated by the shared generic RPDO
  software-state qualification; no claim of universal absence of indirect
  lifecycle influence beyond the established behavior. DLC must equal the
  registered declared width; the downstream consumer of the received data is
  untraced; device-side conditions are not P4 passive-admission filters.
  Observed predicate meanings remain unproven rather than assigned operational
  semantics.

**Shared generic RPDO qualification:** for the separate shared generic RPDO
registration/consumer family, availability additionally depends on device-side
software state whose exact meaning, conditions and operational semantics are
unresolved; no specific operational state, service meaning or refresh guard is
established. This generic qualification does not apply to the direct fixed
513–523 registration/consumer paths above.

**P7 RTR qualification:** no periodic outbound polling, re-arm or cadence is
proven. For RPDO-only entries, a conditional one-shot extended RTR request path
is possible only under device-side state conditions whose exact meaning is
unresolved; the one-shot request opportunity is consumed after a successful
enqueue. RTR receive writes no RPDO data. These are device-side facts for P7
input-admission metadata only: P4 adds no input, RTR request, receive expansion
or traffic.

The `conditional` boolean is receive-availability metadata only; it is not an
exact runtime-condition oracle. P7 owns input admission and execution; P4 adds
no input, RTR or poll traffic. Unit 0x29 logging availability is a later RMI
contract; this PDO cut adds no RMI unit/provider. No compiler role, fact row or
admission gate is broadened. PDO 212 keeps its registered RPDO CN protocol entry
metadata (`bridge_roles` includes `input`), but no application consumer or
target is currently established (not proof of absence); `bridge_roles`/`input_gate`
are review-only capability metadata and do not authorize input or make the
current binding anything other than read-only.

The separate optional pdo_serving.h reads only committed samples, enforces expose
and exact event commit identity plus timestamp, and never parses CAN. Each serving
helper copies the full accepted sample before publication. The existing 44 plus
optional 226/230 bindings retain their configured external filters/maps/moving
averages/on_value policies as **explicit application presentation**, not as
proven physical units, enum labels or bit meanings; those filters never replace
raw samples. The per-row summary of wire type, application presentation,
conditions and unresolved physical meaning is in
[existing PDO bindings](pdo-bindings.md). A few examples: PDO 117/118 are raw
unsigned bytes presented by the application as duty percentages; 119/120/192 are
unsigned UINT16; 121/122 are unsigned UINT16 presented in rpm and rounded to
tens; 274-278 are signed INT16 presented with a 0.1 scale; 290-294 are unsigned
UINT8 presented as percentages; 213/216 are unsigned UINT16 presented with a
0.001 scale and a kW label; and 81/82 preserve exact received bytes with a
0.5 s throttle on the raw float presentation. The `serve_pdo_sensor` float guard
rejects only UINT64/INT64 values outside the float-exact ±2^24 range; it does
not extend that guard to UINT32. PDO 81/82 UINT32 duration raw float presentation
is therefore lossy above 2^24 while the exact store/bytes and
`seconds_to_human_readable` formatted text remain exact. A duration invocation
owns its validated sample snapshot before either entity publication, so an
external callback that commits a replacement cannot change the original event's
raw or formatted output. Passive PDO serving, raw reads and adapter publication
never transmit controls and cannot manufacture control intent from telemetry.
The separate configured climate thermostat action (when the default `climate`
package is enabled) can select temperature profiles from PDO 274 telemetry; that
is an explicitly configured P6/application action preserved here, not passive
serving, and P6/application controls own its future migration/validation. See
[existing PDO bindings](pdo-bindings.md).

The entity-independent boundary and selection migration are one increment because
a standalone generic identity/callback framework would otherwise be unused. Store,
pipeline, component, optional serving and tooling have separate file ownership.

## Receive And Selection Acceptance Contract

The public receive entry is
`ZehnderComfoAirQ::receive_pdo(endpoint, encoded, can_id, extended, rtr)`,
reached through the component's single transport frame listener. It applies:

- **Frame class:** classic CAN payloads only (at most 8 bytes); the identifier
  must be a 29-bit extended identifier (`extended == true`, `can_id <= 0x0FFFFFFF`,
  bit 28 clear). Standard frames, identifiers with bit 28 set and RTR frames
  (`remote_transmission_request == true`) are rejected with `REJECTED_FRAME`.
- **Endpoint identity:** the fourteen-bit host-admitted endpoint
  `pdo_id = (can_id >> 14) & 0x3FFF` must equal the selected endpoint.
  `node = can_id & 0x3F` and `group = (can_id >> 6) & 0xFF` are parsed as
  actual frame identity and provenance.
- **Address and DLC match:** the selected endpoint and wildcard/exact node scope
  must match, and `encoded.size()` must exactly equal the registered declared
  width. There is no template/group-bit predicate: every group value `0..0xFF` is
  admitted for a selected endpoint/node with the declared DLC.
- **Node scope:** `wildcard` receive matches any source node and updates its single
  explicit aggregate selector slot; `exact` matches only the configured node
  0..0x3F and retains an independent slot per node. Group is actual provenance
  only and is never part of a read key or admission filter; the stored sample
  records the actual source node and group.
- **Decode and result:** the declared representation is decoded once through
  `decode_representation()` after frame class, address/DLC and scope admission;
  there is no shadow decoder or entity-side normalization. Only `STORED` from
  the shared store commit changes storage and notifies `on_pdo`; receive-only
  selections return `ADMITTED_NOT_CACHED` without a state slot or commit
  identity. Every rejection leaves the previous sample, origin, receipt time and
  `commit_id` unchanged and sends nothing.

Selection-compiler validation (`selection_codegen.py`) is fail-closed before
allocation:

- `receive` is one of `none`, `wildcard`, `exact`; `node` is a strict integer
  0..0x3F and must be 0 for `wildcard`/`none`. `cache` and `expose` are strict
  booleans; `expose` requires `cache`; `none` requires both false and is omitted
  from RX and cache allocation after validating the static endpoint identity.
- `wildcard` plus `exact`, identical duplicate scopes, and conflicting
  definitions for one endpoint are rejected; distinct exact nodes for one endpoint
  are valid. Unknown keys, unknown endpoints, unregistered rows, wildcard/exact
  reception of P7 input-admission rows (P4/P7 admission policy, not a claim that
  firmware cannot receive them), unknown/unadopted/non-numeric declared
  representations and inconsistent widths/endianness/signedness (checked against
  the shared P2 canonical representation table) all reject the whole plan.
- Selection cannot enable cache/expose implicitly and never creates polling, RTR
  solicitation or control traffic. No `request_ids` polling configuration,
  scheduler or RTR sender exists; active RMI reads are only the explicit opt-in
  `zehnder_comfoair_read` `request(group)` path. There is no per-row or
  per-selection group field; group is retained only as received-frame provenance.

## Commit Identity And Callback Lifetime

Each successful cached commit gets a shared-store-scoped, nonzero uint64
commit_id allocated by the accepted P3 checked allocator. It increases across
every cached endpoint and source, including equal values received in the same
millisecond. Reconfiguration validates before mutation and clears samples but
never resets the high-water mark; exhaustion rejects further commits without
replacing state. This is bridge metadata, not Zehnder wire data. Receive-only
and rejected frames do not allocate a commit identity. Millisecond wrap affects
age, not identity.

on_pdo arguments are endpoint, selection_any_node, selection_node, sample_node,
sample_group, received_ms and commit_id. All event metadata is passed by value.
During synchronous callback dispatch each accepted event owns a copied accepted
sample snapshot and event identity. A nested receive_pdo from a callback is
accepted, commits and notifies its own event, and advances the exact store; when
it returns, the outer dispatch restores its earlier event snapshot, so every
remaining outer callback and stored-only serving helper still observes the
original outer value, bytes, source, receipt time and commit_id. There is no
queue or retry. After dispatch, sample_for_serve resolves only the currently
retained exact event token.

## Pointer Lifetimes

`get_raw_state(selector)` returns a pointer borrowing the mutable store slot
(`const PdoStateSample *`, i.e. `RawStateSample<StateIdentity, 8>`). It is valid
until the next successful commit to that selector, a successful store reconfigure
(the component's `set_pdo_selection` is setup-only before `started_`), or
component destruction. It is not an asynchronous event snapshot; copy
`PdoStateSample` immediately for retained access.

`sample_for_serve(selector, received_ms, commit_id)` and every optional serving
helper require the exact nonzero commit identity and configured selector in this
component. A stale event cannot serve a replacement sample, even from the same
source with the same timestamp. The returned pointer has two distinct lifetimes:

- **During synchronous `on_pdo` callback dispatch** (including a nested
  `receive_pdo` dispatch), it points to the copied `PdoEventSnapshot` owned by the
  current `receive_pdo` stack frame. It is valid **only until that `receive_pdo`
  call returns**, even if no later commit occurs; nested dispatch restores the
  outer frame's snapshot for remaining outer callbacks. Copy `PdoStateSample`
  immediately before crossing dispatch or retaining the pointer.
- **Outside synchronous dispatch** (for example a delayed automation resolving the
  exact still-retained event token), it returns the mutable store-slot borrow from
  `get_raw_state(selector)` and is valid only until the next successful
  commit/configure/component destruction. Copy before callbacks or retention.

All optional serving helpers copy the full accepted sample before publication.
Delayed actions keep event value metadata and `commit_id` by value, never a sample
pointer. No timestamp fallback or old-signature adapter is provided.
