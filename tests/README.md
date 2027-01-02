# Host C++ regression tests

Protocol framing, sequence cooldown and existing control coexistence are also
covered. Passive selected PDO reception is the sole PDO source path; active RMI
reporting reads are explicit `request(group)` calls in the opt-in read component
(no automatic GET/polling). See `test-audit.md` for the contract inventory. Run
`ESPHOME_TEST_SANITIZE=1 make test`
for ASan/UBSan and `ESPHOME_TEST_BOUNDS=1 make test` for iterator bounds; the
existing CI test job runs normal, sanitized and bounds configurations.

Run `make test` with uv and a C++ compiler installed. ESPHome is pinned by
`requirements.txt`; PlatformIO's native target builds and runs the actual C++
component, ESPHome entities, and production YAML automations. No ESP32 or unit
is needed. Only the physical CAN transport is fake: it supplies PDO frames and
records transmitted command frames. Generated files stay in `tests/.esphome`.

The host suite runs the merged production composition (the internal selected-PDO
root listener plus the one diagnostic raw trigger; all46 selections and three
`on_pdo` callbacks add no listeners) and a zero raw-trigger component
configuration (internal root listener only), each on a fresh boot and a saved-
preference restart. The zero-raw-trigger fixture also proves the real control
send path, native receive callback and refusal of later reservation/registration.

## Generic listener lifecycle checks

`python -B tests/test_listener_source_contract.py` is a supplementary source/API
check for the generic listener boundary together with the cumulative P4 root
and P5 read consumer composition: bounded reservation, checked registration,
construction-time raw trigger failure propagation, pre-connect root/read
registration, codegen count `1 + on_frame + enabled read listener`, robust
no-read/empty/all-disabled/enabled count handling, read configure failure and
retirement of the legacy active polling/sequence-fallback authority. Runtime
and emitted-code proof live in the CAN transport, read host and startup checks;
this script is not a runtime test.

## Pure representation and RMI wire codec checks

`python -B tests/test_pdo_decode.py` compiles `tests/pdo_decode_checks.cpp` and
`tests/rmi_codec_checks.cpp` with `g++ -std=c++20 -Wall -Wextra -Werror` and runs
them without ESPHome.

- The representation checks cover one BOOL authority for all 256 one-byte values
  normalized to canonical unsigned 0/1 with input bytes unchanged (including the
  named `02`/`ff` wire cases), exact numeric widths and literal byte order
  (including unsigned `UINT64` bit 63), signed sign-extension and `INT64` limits,
  raw `VERSION`, bounded TEXT capacity/NUL/consumption rules, unknown and
  unadopted INT32/TIME rejection, canonical-value fitting and atomic failures.
- The RMI codec checks cover validated identifier encode/parse and literal
  sender bits, the fourteen established wire error codes plus unknown/`0x2D`
  retention, GET request/reply and flag failures, TEXT boundaries, group-count-
  first multi-GET request/reply ordering and offsets, no fixed sixteen-group
  protocol limit, the 256-byte assembly bound and atomic failures.
- `python -B tests/test_protocol_declarations.py` validates the shared protocol
  declarations catalogue and negative mutations without ESPHome.
- `python -B tests/test_protocol_source_contract.py` is supplementary structural
  evidence for removed legacy code and decoder/executor separation, not runtime
  proof.

The production duration and command-sender migrations are exercised by
`test_startup.py`; the host suite also checks the exact command identifier bits.

## Pure raw-state store checks

`python tests/test_raw_state.py` compiles `tests/raw_state_checks.cpp` the same
way and without ESPHome. It checks the shared persistent-source core: absent
versus zero, unconfigured/empty/invalid/duplicate/overlapping selections and
atomic configure/reconfigure lifecycle (clearing samples without identity
reuse), endpoint and partition separation, exact `UINT32`/`INT64`/narrower/`BOOL`
bits and original bytes with canonical BOOL normalization/rejection, retained
encoded bytes and origin, atomic rejection of wrong type/width/value/unselected
updates, same-value receipt refresh, accepted commit identity distinct from
timestamp (same-time repeats, rejection retention/no consumption, copied
snapshots, borrowed-slot replacement and exhaustion boundary), wrap-safe uint32
ages with caller-owned staleness, exact nine-byte/full-capacity `TEXT` retention
with explicit capacity and caller-buffer mutation, malformed/over-bound `TEXT`
rejection, rejected cross-partition isolation, custom identity-policy
validity/lookup/match/overlap behavior, migrated P4 `PdoStatePolicy`
wildcard/exact node isolation, group-provenance/equality, PDO reconfigure
high-water and invalid/overlap rejection, and no heap allocation per numeric or
TEXT commit. See `docs/raw-state-store.md`; the real selected PDO
receive/store/serve path stays in `test_startup.py`.

## Privileged raw-state test fixture seam

`python -B tests/test_raw_state_seam.py` checks the explicitly opted-in,
test-build-only fixture access to `RawStateStore`'s existing accepted-commit
high-water mark. The guard is `ZEHNDER_RAW_STATE_TEST_ACCESS`, defined for the
whole test target before header inclusion; it is absent by default, absent from
production/SDK configurations, and `HOST` alone does not opt in. The fixture
support definition is `tests/raw_state_test_fixture.h`, never runtime component
code.

- The default/non-opt-in compile of `tests/raw_state_seam_default_probe.cpp`
  must fail specifically with the private `last_commit_id_` access error.
- The opted-in compile of `tests/raw_state_seam_checks.cpp` plus
  `tests/raw_state_seam_peer.cpp` uses the same guard in both translation units
  and exercises the real store: default zero/first identity one; seeding
  `UINT64_MAX - 2`, `UINT64_MAX - 1` and `UINT64_MAX` on fresh configured
  fixtures; exact-fit then terminal rejection without identity reuse or
  mutation; prior-last-good, absent and rejection invariance; copy
  construction/assignment carrying high-water and owned values independently;
  configure/reconfigure preserving high-water; no heap allocation from seeding.
- `tests/raw_state_layout_probe.cpp` is compiled in two separate consistent
  builds (default and opted-in) and must report identical `sizeof`/`alignof`/type
  traits; mixed default/opted-in translation units in one executable are an ODR
  violation and are never used. Keep test executables separate from production
  and SDK builds. See `docs/raw-state-store.md` for the fixture contract, usage
  constraints and the rule later layer test bridges must follow.

## Privileged P5 read fixture bridge and terminal regression

`python -B tests/test_read_terminal_seam.py` checks the P5-owned,
test-build-only bridge from the configured `ZehnderComfoAirRead` component and
its `ReportedStore` to their wrapped shared P3 `RawStateStore`. It uses the same
whole-target `ZEHNDER_RAW_STATE_TEST_ACCESS` guard, defined before header
inclusion for every translation unit of an opted-in test executable; the guard
is absent by default and from production/SDK configurations, and `HOST` alone
does not opt in. `tests/read_privileged_test_fixture.h` is test support only and
delegates seed/observe to the accepted `RawStateStorePrivilegedTestFixture` in
`tests/raw_state_test_fixture.h`; `tests/support/raw_state_store.h` is a host
include shim only. The guarded P5 friend declarations add no public production
setter or mutable store getter, second counter, state/layout/vtable/heap change
or runtime branch.

- `tests/read_bridge_default_probe.cpp` must fail without the guard with the
  private P5 `ReportedStore::store_` access error. An unguarded real host
  terminal fixture must fail with the private component
  `ZehnderComfoAirRead::store_` access error and produce no executable.
- Opted-in `tests/read_bridge_checks.cpp` plus `tests/read_bridge_peer.cpp`
  compile two consistent translation units, exercise real `ReportedStore`
  commits/copies at `UINT64_MAX - 2`/`UINT64_MAX - 1`/`UINT64_MAX`, and verify
  cross-translation-unit fixture agreement. Separate default and opted-in
  `tests/read_bridge_layout_probe.cpp` builds must report identical layout,
  alignment and type traits.
- Real host terminal stages use only public component/request/receive/copy/loop
  paths with canonical segmented RMI replies for both admitted binding orders
  (NODE `01/01/20` + HMI `0x1a/1/4`, NODE-first and HMI-first). Starting at
  `UINT64_MAX - 2` gets distinct `UINT64_MAX - 1`/`UINT64_MAX` ids once, high-water
  `UINT64_MAX`, and subsequent as well as immediate `UINT64_MAX` refusals with
  no state, callback, token or id reuse. Groups with only one cached member
  consume one identity. Rejection at `UINT64_MAX - 1` with two cached members,
  for both prior-last-good and initially-absent fixtures, produces the
  whole-group local `IDENTITY_EXHAUSTED` outcome with zero new callbacks or
  serving tokens and unchanged complete snapshots, presence, source, value,
  exact bytes, ids, receipt/origin metadata and high-water; old serving tokens
  remain valid. `received_ms`/`completed_ms` assertions accept equal instants
  and bound the actual receipt/completion timeline without fabricating time.
- Every successful host fixture records the whole-target guard flag in every
  compile command. `SCOPE_TEST_MODE=asan` and `SCOPE_TEST_MODE=bounds` use the
  same instrumented flag sets as `test_rmi_read.py`. Mixed default/opted-in
  translation units in one executable remain an ODR violation and are never
  used.

## Entity-free raw-state host checks

`python tests/test_entity_free.py` generates a real host configuration with only
the component, CAN transport and selected `pdo_selection` cache entries; no
sensor, binary_sensor or text_sensor component is configured. It compiles the
firmware, verifies those entity defines and optional serving includes are absent,
then runs `tests/entity_free_checks.cpp` to exercise real PDO 81/82 RX through the
component listener, exact raw reads, source/selector identity, commit identities,
malformed/unselected rejection and no TX/solicitation. The same environment
variables as `test_startup.py` select ASan/UBSan or iterator bounds builds.

## Pure selected-PDO pipeline checks

`python tests/test_pdo_pipeline.py` compiles `tests/pdo_pipeline_checks.cpp` the
same way and without ESPHome. It checks the real bounded pipeline: independent
definition and selection sets, empty/missing/unknown/duplicate/conflicting
resolutions, declared-but-unselected endpoints, exact synthetic `UINT32`/
signed/64-bit/`BOOL` fixtures with literal bits, all 19 BOOL receive items with
the 17 named wire cases and synthetic `02`/`ff`/`00` normalization,
group-independent admission across all 256 group octets and all 150 declared
receive rows with exact provenance, atomic malformed-width/class/scope rejection,
endpoint/source separation, receipt/origin refresh, wrap-safe ages and no heap
allocation per receive. A directly supplied noncanonical `RepresentationValue` is
still rejected by the memory-domain store (see the raw-state store checks). The
current selected-PDO contract is documented in
`docs/selected-pdo-raw-boundary.md`; the historical foundation document is
retained as history. The production receive/store/serve path stays in
`test_startup.py`.

The final selected API is documented in
`docs/selected-pdo-raw-boundary.md`; the foundation document is retained as
history.

## CAN transport checks

`python tests/test_can_transport.py` compiles the real `CanTransport` helper and
raw frame filter against the host-only fake of the public ESPHome canbus API in
`tests/stubs`, then generates the production firmware configurations and checks
the emitted `CanFrameTrigger` bindings, filters and exact listener reservation/
failure check. The host helper checks cover zero/exact/overflow budgets,
reserve-before-add, null/duplicate rejection, successful and failed connect
lockout, repeat connect, retained payload copies and registration attempts during
dispatch. Generated configurations are also checked for the root+raw reservation
in zero raw triggers (internal root listener only), one raw diagnostic, multiple
raw entries, and the merged all46/three-callback host. It needs `g++` and a `tests/firmware/secrets.yaml`
copy (CI copies `secrets.yaml.example`). It is complementary to `test_startup.py`:
it verifies the transport code and the actual generated receive bindings, not a
full ESPHome host runtime.

## Dashboard fixtures

`esphome config tests/dashboard_current_config.yml` validates the current
checkout's Device Builder package composition with an explicit local component
source. `esphome config tests/dashboard_config.yml` mirrors an adopted device and
fetches both the package and its components from one immutable upstream ref; the
CI dashboard job runs both.

The same checks run with and without climate, on a fresh boot and a second boot
with saved ESPHome preferences. They protect read-only startup/PDO feedback and
verify that explicit select, switch, and fan controls still transmit commands.
This deliberately tests the owning boundary rather than a reimplementation of
ESPHome restore, polling, or trigger behavior.

## Issue #59 findings (ESPHome 2026.9.1)

Before the fix, the host reproduction fails because:

- Template switches default to `ALWAYS_OFF`. During `setup()`, Auto Ventilation's
  OFF action sends `84 15 08 01 ... 01` (enable permanent manual mode), and Away's
  OFF action sends `85 15 01 0b` (cancel Away). This happens without climate.
- PDO 65 updates `fan_level_raw`, whose automation calls `fan.turn_on`. The fan's
  ON trigger then turns on Auto Ventilation. In Manual (limited), this immediately
  enables permanent manual mode, followed by a delayed command to return to Auto.
  Feedback must not be treated as a user request, regardless of PDO arrival order.
- With climate included, thermostat setup also selects Normal before a profile
  PDO arrives. Guarding only climate does not fix the other two paths.

The fix disables local switch/fan restore for device-owned state, prevents the
fan ON automation from echoing a matching PDO, and guards the thermostat's idle
action until a profile exists. Heat/cool already require a real temperature;
guarding those on a separate PDO could swallow a legitimate thermostat transition
if the temperature arrives first. It does not globally block user commands or CAN requests.

The reported **temperature reset with climate removed is not reproduced** by the
stock packages. `TemplateTextSensor::update()` returns immediately without a
lambda, both before and after receiving Warm; `update_interval: never` cannot
directly prevent a profile write through that implementation. These tests verify
that behavior but do not establish why the workaround helped OP. Full merged
configuration and CAN logs around boot are needed to resolve that discrepancy.
Likewise, the host proves unwanted mode commands, not the physical unit's
subsequent choice of Medium. Confirm final unit state on hardware before claiming
all symptoms are resolved.

Exact unsigned 64-bit regression: `python -B tests/test_uint64.py`.

Current selected-PDO checks:

```
python -B tests/test_pdo_selection.py
python -B tests/test_selected_host.py
SCOPE_TEST_MODE=asan python -B tests/test_selected_host.py
SCOPE_TEST_MODE=bounds python -B tests/test_selected_host.py
```

The raw host test has no sensor/binary_sensor/text_sensor or processing component.
Only the physical CAN bus is mocked; component, codec, store and callbacks are
production code. Production `test_startup.py` covers all46 existing bindings,
filters, feedback and external controls, including explicit per-row production
serving/filter proof in `startup_serving_pre.cpp`, `startup_serving_mid.cpp` and
`startup_serving_post.cpp` (typical/application-boundary/convention inputs, actual
listener->selection->shared decode/store->on_pdo->serving-helper->entity output,
receive-value sweep, malformed last-good/no-republish, result/expose gating
and no TX). The wire-contract versus application-presentation
classification is in `docs/pdo-bindings.md`; inherited
units/enum maps/bit labels are not asserted as proven physical facts.
`test_can_transport.py` generates the host configuration (not a board's optional
WiFi/Improv dependency path).

Commit identity regression: `python -B tests/test_commit_identity.py` exercises
same-ms/same-source commits, equal-value commits, reconfiguration, timestamp wrap
and exact uint64 allocator exhaustion. `python -B tests/test_commit_events.py`
builds and executes real entity-free and optional stored-serving configurations.
It checks accepted nested receive during synchronous callback dispatch, that the
outer event snapshot and all three outer callbacks still serve the original
value/source/time/commit_id after the nested commit, that nested malformed/
receive-only/unselected receive consumes no identity, real same-millisecond token
separation, stale delayed automations, configured-selector isolation, filters/raw
independence and no TX. Set `SCOPE_TEST_MODE=asan` or `bounds` for instrumented
host variants. Raw pointers are borrowed; delayed actions carry value metadata
and commit_id instead.
`python -B tests/test_duration_reentry.py` reproduces the independent delayed
`on_pdo` case: while the token1/value1 invocation publishes raw1, an external raw
callback commits value2 into the same borrowed slot. The invocation must still
publish raw1/text1s from its validated sample, the exact store must retain
value2/new token, and no TX may be sent. Set `SCOPE_TEST_MODE=asan` or `bounds`
for the instrumented variants.
# Structured Read Source Checks

`python -B tests/test_read_configuration.py` checks selected read parts, exact
RANGE/STEP field counts, selected-field capacities, corrected selector
range/step admission facts, the generated runtime admission table byte-sync with
the shared declarations, local TEXT budget caps, absence of the former fixed
16 wire-group claim, and the fixed timing contract without protocol execution,
including rejection of the unestablished combined `range_step` request part.
`python -B tests/test_read_value_retention.py` compiles/runs structured value
retention, copy, formatting, selected-part admission and shared-store adoption
tests: the P5 stores use the accepted P3 `RawStateStore` core for ACTUAL and
selected-field descriptor partitions (RANGE minimum+maximum, STEP step; no
manufactured ACTUAL or 4*width placeholder), checked rejection atomicity/
last-good/no-ID-consumption, all-or-none cached multi-member group commit
(both member orders, per-member distinct ids, rejection preserving absent/
last-good state, metadata and high-water), presence-aware copies, reconfigure
high-water, absence/zero/stale, copy-only access and shared exhaustion mapping.
It does not construct or replay protocol traffic. These checks are not
end-to-end or independent acceptance.

# Selected RMI Reads

`python -B tests/test_rmi_read.py` runs the pure read engine/store fixtures and
real entity-free ESPHome GET/multi-GET/fragmented text, PDO/control coexistence,
empty-selection, callback/per-source-identity/stale-token, guard-failure,
cache-only-versus-exposed callback, reverse-order HMI-first grouped TEXT,
mixed cache-only/exposed grouped pair with cache-false validation GET,
direct public C++ runtime admission negative/positive, actual optional
reported-settings package and terminal clock/sequence-cooldown host checks.
Shipped tests are protected regression contracts: independent external audit
probes are not shipped here and do not replace this test suite or independent
audit. The `clock_lifecycle_host()` stage uses the P5-owned test-only fake
physical-bus platform `tests/components/test_read_clock_canbus` (only physical
send failure, delay and frame capture are faked; no production hooks, private
engine access or clock injection). It verifies the actual component
transport-send-failure caller: a delayed failed physical send makes `request()`
record local `TRANSPORT_SEND_FAILED` at the actual failure millis; lane 0 stays
cooling down after that terminal instant, so a second public read takes literal
lane 1 and a legacy control takes literal lane 2 without collision, and lane 0
is reusable with literal sequence 0 only after the full 1000 ms from the
failure terminal instant. A fresh cancel-lifecycle stage verifies component
cancel anchors cooldown at its actual cancel instant and keeps lane 0 until the
same boundary; real host `millis()` with bounded margins is used, without
private engine/clock access and without opting in to the privileged store
bridge.

Compiler admission checks compare the validated shared P2 declarations against a
frozen literal fixture (`tests/fixtures/read_admission_expected.json`) derived
independently from the declarations, not by the compiler under test: all 169
declared rows x actual/range/step (131 admitted/38 denied actual, 109/60 range,
109/60 step) and all 285 expanded subunit identities x actual/range/step (174/111
actual, 139/146 range, 139/146 step) are checked with exact denial messages and
the literal denial-reason histograms. The fixture pins all gate/SET-only facts
and TEXT caller-local decode capacity versus SET write-bound facts. Admitted
fields include the ungated control GETs `0x1e/0a` and `0x1e/11` and selector-1
raw UINT8 `0x1d/8`; RF `lazy-state-initialization-possible` and preheater
`device-reset-possible` GETs are denied by their side-effect facts; selector
`0x00`/`0x0b` RANGE/STEP descriptors are denied by the corrected not-rangeable
selector facts. The scoped NODE `01/01/20` GET remains admitted through its
exact operation-scoped facts, while review-only NODE `01/08`,`01/0b`,`01/0c`,
`01/0d` and SCHEDULE `0x15/1/01` subunits 1..10 are explicitly pinned as
retained P7 endpoint-breadth host-policy withholding (not firmware GET bans or
unsafe-read facts); the remaining full-P capability stays owed. The exact scoped
grouped TEXT pair NODE `01/01/20` + unit `0x1a/1/4` (either member order) and the
one-member HMI `0x1a/1/4` grouped form are admitted; general NODE rows, numeric
batches, NODE multi-GET alone and extra members are rejected, and 96 peer
queries and 21 procedures remain denied.

The pure checks cover the canonical request-Type-selected GET reply layout
(ACTUAL, RANGE minimum+maximum, STEP step and codec-level combined masks
0x30/0x50/0x60/0x70 with absent unselected fields; public selected-operation
admission rejects combined masks), codec-level numeric multi-GET wire mechanism,
rejection of superseded 8-byte/4-byte descriptor bodies, local-versus-remote
outcome origin, unknown remote codes including `0x2d`, whole-group no-partial
behavior, a two-member grouped TEXT mechanism path through the shared
executor/codec/store and sequence cooldown/exhaustion. Direct public
`RmiEngine::start_get`/`start_multi_get` negatives assert fail-closed
`NOT_ADMITTED` with zero active/completed sessions and zero outbound frames for
RF, preheater, scoped-policy rows, selector-0/0x0b descriptors, representation
mismatches, combined parts, over-bound TEXT budgets, unknown identities and
non-scoped/duplicate/extra multi-GET forms; admitted positives retain exact
request frames. Real host selected/package checks exercise the two-frame
fragmented pair request/reply (empty NUL-only NODE text plus HMI text), exact
per-source identities/tokens, presence-aware RANGE/STEP descriptors with exact
4-byte/2-byte bodies and the raw UINT8 `0x1d/8` result without BOOL substitution
or host inversion. The reverse-order host fixture exercises HMI-first + NODE with
fragmented request/reply, exact bytes/offsets, empty NUL-only NODE text and
whole-group outcome. A mixed host fixture combines an exposed NODE member with
a cache-only HMI member in one grouped pair (only the exposed member calls
back/serves; both copies are exact) plus a cache-false validation GET (no
sample or callback); cache-only versus `expose: true` callback dispatch is
otherwise asserted on the real host, and a hand-built invalid public component
selection/group configure plus direct engine negatives send no frame. Cached
multi-member group commits are all-or-none through P5 copy-and-swap staging of
the one shared P3 store; rejection (including terminal exhaustion) leaves
retained state/high-water unchanged with no partial publication/callback.

Pure fixtures also check explicit outcome completion timestamps (`completed_ms`)
distinct from last matched-frame `received_ms` across OK/remote-error,
feed-detected local errors, observed timeout expiry (with and without a partial
fragment), cancel, transport/store/identity local failures, uint32 wrap,
legitimate zero, repeated-pop retention and release/reuse; host callback checks
cover component outcome copy, remote error, cancel and delayed timeout
completion times. Terminal-clock propagation into the shared release/lease
lifecycle is checked with fresh fixtures and literal expected lanes/times:
direct public `cancel` and `local_failure` with no prior `expire` hold lane 0
for the full 1000 ms from the supplied terminal instant and reuse it only at
that boundary; deliberately separated start, fragment-receipt and terminal
times (including grouped multi-GET terminals) distinguish terminal anchoring
from start or receipt anchoring; legitimate terminal zero and uint32 wrap
boundaries hold/reuse exactly at 1000 ms modulo 2^32; failed, nonexistent,
completed-session and cause-`NONE` calls plus duplicate release/out-of-range
session bounds fabricate no outcome or clock refresh; and ordinary accepted
reply, remote-error and observed-timeout outcomes anchor at their own terminal
instant even when a later `expire` occurred before release. Configuration checks cover the TEXT local budget cap
(`read_decode.max_bytes`, else `local_encoded_capacity_incl_nul`): NODE
`01/01/20` and HMI `0x1a/1/4` accept 1..32 and reject 33..64, while rows with
both bounds absent accept 1..64 and reject 0/65; TEXT boundary vectors accept an
exact local-capacity NUL-inclusive body and reject over-budget or unterminated
input without truncation. The source-contract check also scans every P5 read
component file for retired legacy polling/scheduler symbols.
Use `SCOPE_TEST_MODE=asan` or `SCOPE_TEST_MODE=bounds` for focused instrumented
runs. Only the physical bus is faked. Source state stays independent of serving
and normal ESPHome filters. Results do not establish live hardware behavior.
