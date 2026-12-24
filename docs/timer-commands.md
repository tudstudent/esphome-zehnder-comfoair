# Timer Commands And Existing Procedures

Current controls use `zehnder_comfoair_command` and the same optional `rmi_id`
execution owner as property commands and reads. There is one session/identifier/
listener owner. Timer, property and logical program targets have explicit distinct
kinds; their entries cannot collide merely because their numbers match.

## Selection And Admission

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair
zehnder_comfoair_command:
  id: commands
  rmi_id: comfoair_rmi
  concurrency: 1
  outcome_capacity: 1
  timers:
    away: {profile: comfoair, peer: 1, subunit: 1, index: 11}
```

The general timer actions retain canonical REVIEW_ONLY wire metadata. A separate
reviewed project decision permits exactly unit0x15 actions0x84/0x85 ordinary explicit
attempts as `ALLOW_SERVER_CHECK_REQUIRED`, with `ServerObligation::MODULE_READY`.
That obligation is not host-known SATISFIED. No heartbeat, PDO, prior ACK, server
error or constructor NONE field becomes a readiness provider. Identity/profile,
availability, selected target, typed fields/domain, explicit mutating intent,
completion consumer and actual resources must still pass. Other review-only,
unsafe, unavailable and independently gated actions are not enabled. All39 action
facts and all71 SET facts remain available to tooling independently of defaults.

Indices are public WIRE identities: subunit1 has indices1..11, subunit9 has1..2,
the other subunits2..10 have index1. Manual is8/1; Away is1/11. There is no helper+1,
accept-both base or indexFF entry. ENABLE has13bytes (start_delay,duration,value),
DISABLE4bytes. UINT32 fields and current infinite sentinel are retained; obsolete
FFFF bounds are not used. Wire representation is not a physical-safety or universal
duration-behavior claim. Current defaults keep start_delay0 and known values.

```cpp
auto result = id(commands).submit_timer("away",
    zehnder_comfoair_q::TimerArguments::enable(0, 0xffffffff),
    zehnder_comfoair_q::ExplicitCommandIntent::user_action());
```

`TimerArguments::disable()` is distinct from enabling value0/duration0. Ordinary
timer submissions retain their own requested fields/handles/outcomes, including
concurrent explicit intents for a target. Old completion cannot overwrite a newer
admitted request's latest snapshot. Property same-pending-target rejection remains.
Custom callers copy/consume terminal outcomes; actual UI bindings consume their
own bounded credits. `ui_timer_consumers` explicitly selects ordinary UI timer
result consumption; it is not permission or implicit transmission.

## Outcomes And Source State

Successful EMPTY replies mean ACKNOWLEDGED, never APPLIED or a scalar-zero reply.
Raw errors and explicit LOCAL/REMOTE origin survive the copied result boundary.
Only a genuine REMOTE0x11 on these reviewed timer actions sets
`operation_pre_mutation_rejected` for that operation. It does not assert global
device state, successful readiness or a property-SET no-change guarantee. Other
errors, deadlines, cancellation and transport failures leave application uncertain;
cleanup may precede later server errors. There is no retry, rollback, compensating
write, observation engine or implicit confirmation read. Timer reads0x83/0x87 are
mutating and are not introduced as probes/polling. PDO, ACTUAL and descriptor stores
remain independently reported authority, not command requested state.

## Balance And Auto

The shipped balance select preserves identity/options/index preferences. Balanced
disables supply6/1 then extract7/1; Supply Only enables supply then disables extract;
Exhaust Only disables supply then enables extract. Both actual starts, identifiers,
routes and outcome credits are reserved before the first send, in order without
an ACK wait. Preflight rejection changes neither requested display nor saved index.
Admission/transport aftereffects remain requested, not controller atomicity.

Auto remains the existing application procedure using standard ESPHome conditions
and delays, not a generic workflow or executor mode policy. Begin reserves all5
child-result credits. If currently Boost/Boost(RF), disable boost then wait1s; at
the next decision, if Manual(limited), enable manual then wait1s; disable manual
and cancel fan override immediately, then wait1s; re-evaluate Boost/Boost(RF), and
if true disable boost then wait1s. The final conditional is original behavior, not
a failure-driven retry. Each stage rechecks actual admission/resources; begin does
not promise future capacity. The original token is passed by value through the
standard action chain. Standard automation stop closes that exact scope, cancels
unsent continuations and marks them NotAttempted, with no compensating CAN write.

`begin_auto`, `auto_step`, `skip_auto`, `auto_pair`, `end_program`, `stop_program`,
`copy_program` and `consume_program` are limited to these configured fixed programs.
Normal condition-skipped steps differ from local-failure NotAttempted steps. Sent
children remain observable through completion even after dispatch stops. A complete
program can be copied by every registered observer during notification; actual UI
release is finalized after that notification returns. No callback creates a new
intent. Headless users explicitly consume the retained aggregate. There is no
generic multi-SET, arbitrary step/payload program or hidden queue/coalescing.

Program `complete` means local dispatch is closed and all child records are
resolved, not that the controller applied a procedure. `failure` and `partial`
describe local dispatch/stop failure; inspect each child's phase/error separately.
Remote errors do not themselves change the original application action sequence.

## Existing UI And Resource Migration

Fan equality/missing-source guards, speed mapping and single Auto delegation stay.
Fan Speed and Temperature Profile remain source-driven displays. Balance and the
three requested SET selects publish/save only admitted submissions; normal restore
publishes historical/default indices without transmitting. Auto/Away restore stays
DISABLED, fan NO_RESTORE, filter initial150/nonrestoring and profile-mode initial
Adaptive/nonrestoring. Thermostat actions retain APPLICATION_ACTION intent and
existing minimum timings/idle has-state guard; temperature input is not a reason
to disable legitimate configured application control.

Budgets derive from enabled concrete consumers. Balance requires2 child credits,
Auto5; the combined defaults budget7. Immediate pairs require2 command starts.
The fan package declares3 because one fan event can delegate Auto's pair and also
request a preset speed. Combined read/command peer demand must fit4 shared sequence
slots; no legacy lane remains and read concurrency is never silently reduced.
Busy/NoCapacity is observable, not a promise or queued future start. Selected-none
IDs retain absence APIs without an owner/execution buffers; component bookkeeping
is not physically zero. Current selected requests need at most13bytes/two frames,
not default256B/37-frame buffers. Read reply/value arrays remain read-slot-only.

All19 old sending helpers are retired, including set_level_float, timer/property
builders, raw send_command, command CAN-ID/counter helpers and the legacy guard.
Custom callers must migrate to typed submission or fixed programs; no aliases or
fallback sender remain. The genuine PDO request path is retained separately.

`tests/test_timer_commands.py` covers ordinary current controls, fixed procedures,
real callback credit release, preferences/restore, partial transport/local Busy/
stop, source separation and configurations. Structured timer/origin units do not
generate malformed input. Host/native checks are not board ABI, hardware, device
application/persistence, physical side/unit or broad security certification.
