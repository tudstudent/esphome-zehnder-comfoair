# Host C++ regression tests

Protocol framing, sequence rollover and RTR scheduling are also covered. See
`test-audit.md` for the contract inventory. Run `ESPHOME_TEST_SANITIZE=1 make test`
for ASan/UBSan and `ESPHOME_TEST_BOUNDS=1 make test` for iterator bounds; the
existing CI test job runs normal, sanitized and bounds configurations.

Run `make test` with uv and a C++ compiler installed. ESPHome is pinned by
`requirements.txt`; PlatformIO's native target builds and runs the actual C++
component, ESPHome entities, and production YAML automations. No ESP32 or unit
is needed. Only the physical CAN transport is fake: it supplies PDO frames and
records transmitted command frames. Generated files stay in `tests/.esphome`.

The host suite runs the merged four-trigger production composition (base two
plus the optional airflow-constraints and modulated-fan-speed entries) and a
zero-listener component configuration, each on a fresh boot and a saved-
preference restart. The zero-listener fixture also proves the real control send
path, native receive callback and refusal of later reservation/registration.

## Generic listener lifecycle checks

`python -B tests/test_listener_source_contract.py` is a supplementary source/API
check for the P1 generic listener boundary: bounded reservation, checked
registration and construction-time trigger failure propagation, with no
protocol-specific or phantom internal listener. Runtime and emitted-code proof
live in the CAN transport and host checks; this script is not a runtime test.

## Pure representation and RMI wire codec checks

`python -B tests/test_pdo_decode.py` compiles `tests/pdo_decode_checks.cpp` and
`tests/rmi_codec_checks.cpp` with `g++ -std=c++20 -Wall -Wextra -Werror` and runs
them without ESPHome.

- The representation checks cover one BOOL authority for all 256 one-byte values
  normalized to canonical unsigned 0/1 with input bytes unchanged (including the
  named current `02`/`ff` vectors), exact numeric widths and literal byte order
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
validity/lookup/match/overlap behavior and no heap allocation per numeric or
TEXT commit. See `docs/raw-state-store.md`; the real duration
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
the component, CAN transport and a raw `on_frame` automation calling
`receive_duration_state`; no sensor, binary_sensor or text_sensor component is
configured. It compiles the firmware, verifies those entity defines are absent,
then runs `tests/entity_free_checks.cpp` to exercise real PDO 81/82 RX, exact raw
reads, commit identities, malformed/unselected rejection and no TX/solicitation.
The same environment variables as `test_startup.py` select ASan/UBSan or iterator
bounds builds.

## CAN transport checks

`python tests/test_can_transport.py` compiles the real `CanTransport` helper and
raw frame filter against the host-only fake of the public ESPHome canbus API in
`tests/stubs`, then generates the production firmware configurations and checks
the emitted `CanFrameTrigger` bindings, filters and exact listener reservation/
failure check. The host helper checks cover zero/exact/overflow budgets,
reserve-before-add, null/duplicate rejection, successful and failed connect
lockout, repeat connect, retained payload copies and registration attempts during
dispatch. A generated zero-listener configuration is also checked for an emitted
zero reservation and no trigger. It needs `g++` and a `tests/firmware/secrets.yaml`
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
