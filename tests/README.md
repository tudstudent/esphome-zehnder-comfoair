# Host C++ regression tests

Protocol framing, sequence rollover and RTR scheduling are also covered. See
`test-audit.md` for the contract inventory. Run `ESPHOME_TEST_SANITIZE=1 make test`
for ASan/UBSan; the existing CI test job runs normal and sanitized configurations.

Run `make test` with uv and a C++ compiler installed. ESPHome is pinned by
`requirements.txt`; PlatformIO's native target builds and runs the actual C++
component, ESPHome entities, and production YAML automations. No ESP32 or unit
is needed. Only the physical CAN transport is fake: it supplies PDO frames and
records transmitted command frames. Generated files stay in `tests/.esphome`.

## Pure PDO decoder checks

`python tests/test_pdo_decode.py` compiles `tests/pdo_decode_checks.cpp` with
`g++ -std=c++20 -Wall -Wextra -Werror` and runs it without ESPHome. It checks the
standalone wire decoder: every declared type and width, wrong lengths, unknown
types, invalid `BOOL` values, signed/unsigned boundaries, `INT64` limits and
failure atomicity. The production duration path is exercised by `test_startup.py`.

## Pure raw-state store checks

`python tests/test_raw_state.py` compiles `tests/raw_state_checks.cpp` the same
way and without ESPHome. It checks the exact bounded store: absent versus zero,
empty/invalid/duplicate selections, endpoint separation, exact `UINT32`/`INT64`/
narrower/`BOOL` bits with literal expectations, retained encoded bytes and origin,
atomic rejection of wrong type/width/value/unselected updates, same-value receipt
refresh, wrap-safe uint32 ages with caller-owned staleness and no heap allocation
per commit. See `docs/raw-state-store.md`; the real duration receive/store/serve
path stays in `test_startup.py`.

## Pure selected-PDO pipeline checks

`python tests/test_pdo_pipeline.py` compiles `tests/pdo_pipeline_checks.cpp` the
same way and without ESPHome. It checks the real bounded pipeline: independent
definition and selection sets, empty/missing/unknown/duplicate/conflicting
resolutions, declared-but-unselected endpoints, exact synthetic `UINT32`/
signed/64-bit/`BOOL` fixtures with literal bits, atomic malformed-width and
invalid-`BOOL` rejection, endpoint/source separation, receipt/origin refresh,
wrap-safe ages and no heap allocation per receive. See
`docs/pdo-pipeline-foundation.md`; the production receive/store/serve path stays
in `test_startup.py`.

## CAN transport checks

`python tests/test_can_transport.py` compiles the real `CanTransport` helper and
raw frame filter against the host-only fake of the public ESPHome canbus API in
`tests/stubs`, then generates the production firmware configurations and checks
the emitted `CanFrameTrigger` bindings and filters. It needs `g++` and a
`tests/firmware/secrets.yaml` copy (CI copies `secrets.yaml.example`). It is
complementary to `test_startup.py`: it verifies the transport code and the
actual generated receive bindings, not a full ESPHome host runtime.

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
filters, feedback and external controls. `test_can_transport.py` generates the
host configuration (not a board's optional WiFi/Improv dependency path).

Commit identity regression: `python -B tests/test_commit_identity.py` exercises
same-ms/same-source commits, equal-value commits, reconfiguration, timestamp wrap
and exact uint64 allocator exhaustion. `python -B tests/test_commit_events.py`
builds and executes real entity-free and optional stored-serving configurations.
It checks nested cross-node/same-node rejection before mutation, stability across
three synchronous callbacks, real same-millisecond token separation, stale delayed
automations, configured-selector isolation, filters/raw independence and no TX.
Set `SCOPE_TEST_MODE=asan` or `bounds` for instrumented host variants. Raw pointers
are borrowed; delayed actions carry value metadata and commit_id instead.
`python -B tests/test_duration_reentry.py` reproduces the independent delayed
`on_pdo` case: while the token1/value1 invocation publishes raw1, an external raw
callback commits value2 into the same borrowed slot. The invocation must still
publish raw1/text1s from its validated sample, the exact store must retain
value2/new token, and no TX may be sent. Set `SCOPE_TEST_MODE=asan` or `bounds`
for the instrumented variants.
# Structured Read Source Checks

`python -B tests/test_rmi_owner_source.py` checks sole common execution ownership.
`python -B tests/test_rmi_owner.py` runs fresh normal native ACTUAL/separate
RANGE/STEP/TEXT, serving isolation, one ordinary deadline and one local cancellation.
Use `SCOPE_TEST_MODE=asan` or `bounds` for its instrumented normal cases. The
common owner and read client are actual local components; only physical CAN is
mocked. Unused explicit owners are rejected. Configured empty/all-disabled readers
retain their ID/API with concurrency0 and no owner. `test_empty_reader.py` covers
this actual selected-none contract, omitted clients and the real active package. These checks are not a security or hardware audit.

`python -B tests/test_read_configuration.py` checks selected read parts and the
fixed timing contract without protocol execution, including rejection of the
unestablished combined `range_step` request part. `python -B
tests/test_read_value_retention.py` compiles/runs only structured value retention,
copy, formatting, descriptor identity and selected-part admission tests; it does
not construct or replay protocol traffic. These checks are not end-to-end or
independent acceptance.

# Selected RMI Reads

`python -B tests/test_rmi_read.py` runs the pure read engine/store fixtures and
real entity-free ESPHome GET/multi-GET/fragmented text, PDO/legacy coexistence,
empty-selection and actual optional reported-settings package host checks.
Use `SCOPE_TEST_MODE=asan` or `SCOPE_TEST_MODE=bounds` for focused instrumented
runs. Only the physical bus is faked. Source state stays independent of serving
and normal ESPHome filters. Results do not establish live hardware behavior.
