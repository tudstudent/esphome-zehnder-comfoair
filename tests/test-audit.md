# CAN subsystem test audit

Scope: production `ZehnderComfoAirQ` public methods, CAN dispatch and YAML entity automations; ESPHome 2026.9.1's actual host entities, scheduler, restore behavior and triggers. `68a14b6` is the starting owner boundary. Before that commit this repository had configuration validation/firmware CI but no executable C++ regressions.

| Contract | Primary owner / credible regression |
| --- | --- |
| Read-only boot with and without climate, saved preferences | `startup_checks.cpp` setup frame assertion; catches switch restore and thermostat startup writes |
| Text sensor polling does not invent/reset a profile | Direct real template update before/after PDO; independent check of OP's workaround hypothesis |
| Profile sensor/select reflect a CAN PDO | CAN-to-entity assertions; detects routing/filter/feedback mistakes |
| Fan PDOs update state without outbound controls | Initial nonzero PDO, all four levels, both mode orders; catches ON-trigger echo and reordering bugs |
| Explicit controls remain functional | Literal transmitted timer bytes for selects/switches/fan; prevents a blanket startup guard from swallowing commands |
| No deferred feedback command survives | Real scheduler delay assertion; uniquely reaches delayed automations |
| Thermostat remains functional after synchronization | Real temperature PDOs, modes and minimum timers; protects idle guard without private trigger tests |
| Command framing and sequence | Added public-method/frame tests; no existing lifecycle case reaches 8/9/14/15-byte boundaries or full rollover |
| RTR request ordering/non-overlap/restart/empty list | Added real-scheduler tests; existing command capture intentionally excluded RTRs |

Retain the existing cases. Repeated fan cases vary actual level/transition/order rather than duplicating an implementation predicate. The fake only owns physical I/O and does not implement ESPHome state, callbacks, timing or restore. No tests or production seams were removed: there is no evidence that deleting them improves confidence. No test-only production export is added.

Remaining risks belong in their fix/feature PRs: unsigned PDO bindings, safe byte reads, full 64-bit constraints, typed property writes and Auto override cancellation. Regression cases must fail before their fix for the intended observable reason. Do not land known product failures in this test-only branch.

Run `make test`. Set `ESPHOME_TEST_SANITIZE=1 make test` to build/run the real host code under ASan/UBSan. This checks executed paths, not every iterator precondition or strict-aliasing rule. Remote CI and physical ventilation-unit behavior are not claimed by a local pass.

The manual request-cycle fixture uses `request_interval: never`. ESPHome's periodic
scheduler intentionally runs its first update after a randomized small offset even
for a one-hour interval; leaving that enabled races the explicitly triggered cycles.
This disables fixture noise, not production scheduling or the real delayed callbacks.

## CAN transport boundary

| Contract | Primary owner / credible regression |
| --- | --- |
| Raw RX identifier/extended/RTR/payload metadata and borrowed lifetime | `can_transport_checks.cpp` compiles the real helper against the stub public Canbus API |
| Fan-out order, masked/RTR filter rules | Same host checks; no ESPHome entity or decoder involved |
| TX bytes/flags/order, real `canbus::Error`, invalid-frame no-send, no retries | Same host checks; the firmware cross-build compiles the real API |
| Bounded listener budget, reserve-before-add, zero/exact/overflow, null/duplicate rejection without slot/order loss | Same host checks; `test_can_transport.py` generated reservation assertions include zero and optional bindings |
| Successful and failed connect lock listener registration; repeated connect keeps one native callback | Same host checks and real host startup checks in `test_startup.py` |
| Retained listener payload copy lifetime and refusal of registration during dispatch | `can_transport_checks.cpp` runtime assertions |
| Raw trigger registers in construction and marks failed on missing parent or refused registration | `test_startup.py` real ESPHome host construction checks; `test_listener_source_contract.py` supplementary source check |
| Production receive bindings use the component transport and exact reserved listener count | `test_can_transport.py` generated-code assertions from the actual package YAML and zero-listener config; `test_startup.py` merged-config and generated-main assertions |
| Zero-listener and multiple-listener production composition | `test_startup.py` real host zero-listener config plus merged four-trigger production config; `test_can_transport.py` generated bindings |
| Current-checkout dashboard composition | `tests/dashboard_current_config.yml` with an explicit local component source; CI config validation |
| Adopted dashboard package/component refs stay linked and pinned | `tests/dashboard_config.yml` at one immutable ref; `test_can_transport.py` fixture/plumbing assertions |

The host transport checks only fake the ESPHome Canbus API; they are not a driver
or an ESPHome runtime test. Full host startup/feedback/command cases remain in
`test_startup.py` and run on supported POSIX CI.

## Shared protocol foundation

| Contract | Primary owner / credible regression |
| --- | --- |
| Shared representation selector/width/sign/canonical rules and one BOOL normalization | `pdo_decode_checks.cpp` via `test_pdo_decode.py`; pure literal checks |
| Bounded TEXT capacity/termination and consumed boundaries | Pure representation and RMI codec checks |
| Identifier field validation, exact sender bits and legacy packer removal | `rmi_codec_checks.cpp`; literal command IDs in `startup_checks.cpp`; supplementary `test_protocol_source_contract.py` |
| GET/multi-GET wire shapes, ordering, offsets, error-code table and unknown raw codes | `rmi_codec_checks.cpp` |
| Declared catalogue identity/representation consistency and explicit unknowns | `test_protocol_declarations.py` |
| Duration decode through the shared representation codec | Existing `startup_checks.cpp` duration boundary/wrong-width cases |

The source-contract script does not replace codec or host runtime checks. Read
execution, selection/admission, outcomes and serving remain later-layer
responsibilities and are not claimed by these tests; the P3 shared
persistent-source core is covered below.

## Shared persistent-source store

| Contract | Primary owner / credible regression |
| --- | --- |
| Canonical P2 representation adoption, exact bits/bytes, BOOL normalization and original wire bytes | `raw_state_checks.cpp` via `test_raw_state.py`; `pdo_decode_checks.cpp`; generated duration boundary cases in `startup_checks.cpp` |
| Explicit bounded selection, atomic configure/reconfigure and accepted-ID high-water lifecycle | `raw_state_checks.cpp`; pure configure/reconfigure cases |
| Accepted commit identity, rejection atomicity/non-consumption, exhaustion boundary, copies and borrowed lifetime | `raw_state_checks.cpp`; real reentry case in `startup_checks.cpp` |
| Bounded larger/TEXT retention, malformed/over-bound rejection and result-partition isolation | `raw_state_checks.cpp`; pure literal expectations |
| Real duration receive/store/serve and entity-free raw access without shadow decode or TX | `startup_checks.cpp`, `entity_free_checks.cpp` via `test_startup.py` and `test_entity_free.py`; generated binding assertions in `test_can_transport.py` |
| Removal of legacy decoder symbols and real P2 decode call on the receive path | Supplementary structural `test_protocol_source_contract.py` |
| Default/non-opt-in build rejects privileged fixture access to the private high-water | `test_raw_state_seam.py` negative compile of `raw_state_seam_default_probe.cpp`; requires the private `last_commit_id_` error |
| Opted-in fixture seeds/observes the real store at `UINT64_MAX - 2`/`UINT64_MAX - 1`/`UINT64_MAX`; terminal exhaustion, rejection atomicity, absence, prior-last-good and sample/selection invariance | `raw_state_seam_checks.cpp` via `test_raw_state_seam.py`; literal expectations on the real `RawStateStore` |
| Copy construction/assignment and configure/reconfigure preserve seeded high-water and owned values; default zero/first identity one unchanged | `raw_state_seam_checks.cpp`; `raw_state_checks.cpp` retained |
| Whole-target guard consistency across translation units; no layout/alignment change in separate consistent builds; guard absent from production/SDK/HOST-only inputs | `raw_state_seam_checks.cpp` plus `raw_state_seam_peer.cpp`; `raw_state_layout_probe.cpp` default vs opted-in builds; script input scan |
