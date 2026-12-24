# Explicit Controller Actions

Nine optional named no-argument operations are available on the command client.
All address subunit 1 and return an empty acknowledgement, not a reported value.

| Action | Profile | Unit / Operation | Actual Server Condition And Known Effect |
| --- | --- | --- | --- |
| `power_request` | `comfoair` | 0x18 / 0x80 | No mode gate; sets a controller request flag |
| `peripheral_request` | `comfoair` | 0x24 / 0x80 | No mode gate; sets a separate request flag, not an inventory |
| `rf_request` | `comfoair` | 0x1B / 0x80 | RF-active; snapshots an internal uint32 and sets an RF flag to 1 |
| `rf_transition` | `comfoair` | 0x1B / 0x81 | RF-active; changes the flag from 1 to 4 only, otherwise leaves it unchanged |
| `filter_mode1_action` | `comfoair` | 0x1C / 0x80 | Mode 1; dispatches action 2 through a controller hook |
| `filter_mode2_action1` | `comfoair` | 0x1C / 0x81 | Mode 2; dispatches action 1 and changes a filter flag and auxiliary state |
| `filter_mode2_action0` | `comfoair` | 0x1C / 0x82 | Mode 2; dispatches action 0 through a controller hook |
| `filter_request` | `comfoair` | 0x1C / 0x83 | No mode gate; sets the filter request flag |
| `telemetry_action` | `common` | 0x2A / 0x81 | Requires mode-dispatched action success and a subsequent state transition; consumes no argument |

Central endpoint/subunit checks still apply. The conditional actions can return
remote status 0x1F; unconditional handlers do not acquire a fictional mode gate.
The RF-active accessor may initialize internal state even on rejection. RF flag
states are not physical completion signals; `rf_transition` is not a guaranteed
cancel, undo or completion operation. The two mode-2 filter actions are not
guaranteed inverses. Telemetry mode 8 reaches the action success case and mode 7
rejects; other modes are not established. Its subsequent internal transition has
known paths for states 0..5 and an assertion path outside that range; post-assert
behavior is unknown. This API neither enters a mode nor supplies a host-side mode
provider. Physical procedure meaning, reversibility, persistence and terminal
physical observation remain unestablished. Do not infer reset/calibration or a
safe physical procedure from the names or an ACK.

Selection does not send anything. No operation is included in defaults or
automatic polling. They use the existing common RMI owner, transaction matching,
1000 ms response deadline, command concurrency and retained outcome credits.
They allocate no reported-value cache or decoder: there is no value in the reply.

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair

zehnder_comfoair_command:
  id: comfoair_commands
  rmi_id: comfoair_rmi
  concurrency: 1
  outcome_capacity: 1
  controller_actions:
    power_flag:
      profile: comfoair
      peer: 1
      action: power_request
    peripheral_flag:
      profile: comfoair
      peer: 1
      action: peripheral_request
    rf_request:
      profile: comfoair
      peer: 1
      action: rf_request
    telemetry_action:
      profile: common
      peer: 1
      action: telemetry_action
```

Merge these selections into the existing command component when one is already
configured. Budgets cover all its selected command kinds, not a second executor.
Use only a deliberate operator/application action; never invoke from telemetry
feedback or normal boot/restore. Every submission must explicitly acknowledge the
unknown effects. For example, inside an explicit operator automation:

```cpp
using namespace zehnder_comfoair_q;
auto result = id(comfoair_commands).submit_controller_action(
    "power_flag", ExplicitControllerMutationIntent::acknowledge_unknown_effects(
        ExplicitCommandIntent::user_action()));
```

Check `result.accepted()` before treating the operation as locally submitted.
`copy_requested(key, snapshot)` retains the latest command history;
`copy_outcome(handle, snapshot)` copies a terminal result without releasing it.
Call `consume_outcome(handle, snapshot)` to release its bounded result credit.
The `on_outcome` callback receives the terminal handle and may copy/consume it.
Unconsumed results cause explicit `NO_CAPACITY`, not silent overwrites. An
already-pending selected operation returns `BUSY`; nothing is queued or retried.

The snapshot contains the tagged operation/destination identity, origin, submission
time, attempted/pending state and executor outcome. Conditional actions record
`ALLOW_SERVER_CHECK_REQUIRED`, `CONTROLLER_ACTION_CONDITION` and their exact typed
`action_condition`: `RF_ACTIVE`, `FILTER_MODE1`, `FILTER_MODE2` or
`TELEMETRY_MODE_ACTION_AND_TRANSITION`. Unconditional actions retain `NONE`.
These are server obligations, not host-observed or host-satisfied readiness. No
automatic readiness query or traffic is generated. `ACKNOWLEDGED` means the remote
empty success response, never `APPLIED`. Errors, timeouts and cancellation after
an attempt do not prove the device stayed unchanged. `cancel(handle)` cancels
local waiting; it sends no remote undo. No action result overwrites the exact
device-reported store or changes an entity. Current numeric SETs, timers and fixed
programs retain their existing APIs and separate contracts.

The former provisional power/peripheral `flag_actions` selection and
`submit_flag_action` API are replaced by `controller_actions` and
`submit_controller_action`; update call sites as in this document. There are no
deprecated aliases or alternate execution paths. Power/peripheral wire behavior
and explicit-intent/outcome semantics are unchanged.

Validation: `python -B tests/test_controller_actions.py` uses the real generated native
owner/command client with a local test CAN adapter, exact independent request
vectors for all nine actions, ordinary ACK/server-condition errors, retained-credit
backpressure, public cancellation and normal no-reply deadlines. `SCOPE_TEST_MODE=asan` and `bounds` enable the established
instrumented modes. Typed/schema rejection tests do not feed malformed wire data.
These are offline host tests, not device or physical-effect certification.
