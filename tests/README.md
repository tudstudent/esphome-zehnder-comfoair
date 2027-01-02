# Host C++ regression tests

Protocol framing, sequence cooldown and legacy command coexistence are also
covered; legacy active PDO RTR polling is retired. See `test-audit.md` for the
contract inventory. Run `ESPHOME_TEST_SANITIZE=1 make test`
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

`python -B tests/test_read_configuration.py` checks selected read parts and the
fixed timing contract without protocol execution, including rejection of the
unestablished combined `range_step` request part. `python -B
tests/test_read_value_retention.py` compiles/runs structured value retention,
copy, formatting, selected-part admission and shared-store adoption tests: the
P5 stores use the accepted P3 `RawStateStore` core for ACTUAL and four-field
descriptor partitions, checked rejection atomicity/last-good/no-ID-consumption,
reconfigure high-water, absence/zero/stale, copy-only access and shared
exhaustion mapping. It does not construct or replay protocol traffic. These
checks are not end-to-end or independent acceptance.

# Selected RMI Reads

`python -B tests/test_rmi_read.py` runs the pure read engine/store fixtures and
real entity-free ESPHome GET/multi-GET/fragmented text, PDO/legacy coexistence,
empty-selection, callback/per-source-identity/stale-token, guard-failure and
actual optional reported-settings package host checks. The pure checks cover
local-versus-remote outcome origin, unknown remote codes including `0x2d`,
whole-group no-partial behavior, a two-member grouped TEXT mechanism path through
the shared executor/codec/store and sequence cooldown/exhaustion. Compiler
checks consume the validated shared P2 declarations and explicitly deny the
known side-effecting RF GET and the unresolved `0x1d/8` read. The real accepted
grouped TEXT pair NODE `01/01/20` + unit `0x1a/1/4` remains blocked by shared P2
declaration facts (NODE `01/01/20` still review-only/unresolved and multi-GET
permission overbroad); this test does not claim that pair is configurable yet.
Use `SCOPE_TEST_MODE=asan` or `SCOPE_TEST_MODE=bounds` for focused instrumented
runs. Only the physical bus is faked. Source state stays independent of serving
and normal ESPHome filters. Results do not establish live hardware behavior.
