# Explicit Mutating Timer Evaluation

This optional entity-free operation evaluates one TIMER entry. **Evaluation may
delete an inactive entry and mark configuration dirty**, affecting later timer
behavior. It is not a passive GET, readiness probe or readback confirmation.
Configuration selects a permitted target; it does not supply mutation intent.

```yaml
zehnder_comfoair_read:
  id: reported
  rmi_id: q_rmi
  concurrency: 1
  groups:
    - operation: timer_evaluation
      profile: comfoair
      peer: 1
      subunit: 9
      index: 2
      cache: true
      expose: false
```

An explicitly configured common RMI owner `q_rmi` is required. No traffic is
generated until the dedicated API receives informed acknowledgement on that call:

```cpp
using namespace zehnder_comfoair_q;
const TimerTarget target{1, 9, 2};  // peer, WIRE subunit, WIRE index
const bool started = id(reported)->request_timer_evaluation(
    target, TimerEvaluationIntent::ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY);
// Later, after completion:
ZehnderComfoAirRead::TimerEvaluation sample;
if (id(reported)->copy_timer_evaluation(target, sample)) {
  // Exact raw_byte, raw_words[0..2], value_byte and all 14 encoded bytes.
  // Source target, receipt time, CAN id and commit identify this success.
}
ReadOperationOutcome outcome;
if (id(reported)->copy_operation_outcome(ReadTarget::for_timer_evaluation(target), outcome)) {
  // Ordinary terminal result plus outstanding SERVER_CHECK_REQUIRED.
}
(void) started;
```

Generic group/selection/property/tagged `request` APIs cannot activate this
operation. Only ordinary wire subunits1..10 are supported. Their maximum indices
are11,1,1,1,1,1,1,1,2,1; minimum index1. No0xFF, implicit caller+1 transform,
arbitrary opcode, schedule operation or inherited P6 command permission exists.
The legacy catalogue constructor is not a selectable alias.

The fixed request is four bytes. Its14-byte reply consists of a raw uint8 at
offset0, three little-endian uint32 bit patterns at offsets1/5/9, and a value byte
at offset13. The shared executor reassembles and decodes once; the store copies
validated typed values and bytes. No Boolean normalization, time units, field
meaning, physical interpretation or APPLIED/persistence guarantee is asserted.

The server checks readiness on each attempt. Selection and terminal outcome APIs
retain `SERVER_CHECK_REQUIRED`; successful evaluation never latches host-ready.
Ordinary REMOTE0x11 is an error outcome, not a zero result. Errors, timeout, cancel
and transport failures preserve the last successful sample. A true successful zero
payload is present. A copied sample can predate the latest outcome. Failure or
false start after attempted transmission does not establish that no mutation
occurred; P6 op84/85 pre-mutation classifications do not apply here.

Cached results notify existing raw `on_reported` consumers once after complete
commit, including `expose:false`. Uncached/error results do not notify. Serving
requires the exact timer tag, cache/expose and current nonzero commit via
`copy_timer_evaluation_for_serve`. Callbacks can copy complete samples, but cannot
reenter start/cancel; terminal outcome ordering remains the existing convention.
Uncached execution retains only its outcome. Resources are selected-only; zero
selected timer slots is not a claim of zero physical object bytes.

There is no boot/default/poll/retry/scheduler/automatic confirmation. The existing
owner handles matching, fragmentation, deadlines, cooldown and completion credits.
P6 requests/program results remain separate from this raw evaluation result.
`tests/test_timer_evaluation.py` covers ordinary entity-free execution and pure
guards. Native proof does not constitute device or final-target acceptance.

## Other Mutating Operations

GET-like catalogue names do not establish safe telemetry. LOG traversal may write
storage; its runtime backend/geometry/consistency and complete variable result
bound lack a reviewed ordinary-use contract. A client text allocation of16 bytes
is not a server maximum. Count and entry failure results are distinct.

Power/peripheral operations set internal flags rather than returning measurements
or inventories. They now have explicit selected command contracts with per-call
acknowledgement of unknown effects; see [flag actions](controller-actions.md). Their
constructor names do not turn them into measurement reads.

RF operations change internal state; their guard may initialize
state even when rejecting. Filter actions have distinct state checks and effects:
one transitions through application hooks, another is not its simple reversal,
and the flag action has no application-mode gate. The telemetry-named action
changes internal requested state, not a combined telemetry result.

The no-argument RF/filter/telemetry command integrations are available through
the explicit controller-action API, including their distinct server conditions;
see [controller actions](controller-actions.md). LOG count/record integrations
are available via the explicit traversal API, not an ordinary property read;
see [LOG traversal](log-traversal.md). Preserve their established
wire facts separately from missing physical/lifecycle meanings and current API
limitations. Unknown host state is not itself a wire prohibition or a reason to
invent a readiness probe. Empty success is not APPLIED.
