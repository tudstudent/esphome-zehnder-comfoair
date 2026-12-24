# Explicit LOG Node-ID Property GET

Select this optional entity-free read only when a caller wants one manual attempt.
It uses the common property reader, transaction owner and exact reported store.
It is **not** a log traversal, count, Boolean availability flag or timer action.

```yaml
zehnder_comfoair_read:
  id: reported
  rmi_id: q_rmi
  concurrency: 1
  groups:
    - peer: 1
      operation: get
      properties:
        - profile: common
          unit: 41  # LOG unit 0x29, NOT decimal 29 (0x1D)
          subunit: 1
          property: 1
          read_part: actual
          cache: true
          expose: false
```

The parent `q_rmi` is an explicitly configured common RMI owner. This selection
does not transmit on setup, poll, probe, retry, confirm or schedule anything.
An explicit caller may use the ordinary API:

```cpp
using namespace zehnder_comfoair_q;
const ReadSource source{1, 0x29, 1, 1};
const ReadTarget target = ReadTarget::for_property(source, RmiGetType::ACTUAL);
ReadSelection selected;
// Select index according to this reader's actual configured selection list.
if (id(reported)->copy_selection(0, selected)) {
  // selected.obligation == ReadObligation::SERVER_LOOKUP_REQUIRED
  // This is an outstanding obligation, NOT host-known presence/readiness.
}
const bool admitted = id(reported)->request(source, RmiGetType::ACTUAL);
// Later, after the common executor completes:
ReadOperationOutcome outcome;
if (id(reported)->copy_operation_outcome(target, outcome)) {
  // outcome.target preserves the selected source/part identity.
  // outcome.result is the ordinary RmiOutcome with transaction/time/origin/status.
  // outcome.obligation remains SERVER_LOOKUP_REQUIRED even after success.
}
ZehnderComfoAirRead::Sample sample;
if (id(reported)->copy_reported(source, sample)) {
  const uint8_t raw_node_id = uint8_t(sample.value.raw);
  // Exact successful byte; sample also retains encoded[0], receipt time,
  // source identity, CAN id and commit id. It can predate the latest outcome.
  (void) raw_node_id;
}
(void) admitted;
```

Registration remains conditional on the device's logging-status-enabled state.
The declared narrow safe single ACTUAL GET is admitted with
`SERVER_LOOKUP_REQUIRED`: the server resolves registration for each attempt.
Availability is unknown locally; there is no invented provider, prerequisite
probe or latched ready/present flag. A success is a timestamped uint8 node-id
sample for that transaction, not evidence that the unit will remain registered.
No physical interpretation or log geometry is inferred from this byte.

An absent unit returns ordinary REMOTE error `0x0C`. That and other errors,
timeouts or cancellation produce outcomes, never fake zero samples or overwrite
the last retained success. A later successful zero byte is a real present sample.
The existing unwrapped `copy_outcome` remains available for generic status users;
conditional consumers use `copy_operation_outcome` to obtain the obligation too.
Neither accessor claims current readiness. Outcomes are retained terminal attempts,
not an in-flight status or a prediction about future availability.

Cache and exposure keep normal property semantics: `cache:false` completes with
an outcome but no persistent source sample; cache without exposure permits raw
copy but not serving; serving requires exposure plus the exact nonzero commit.
Existing property callbacks fire only for exposed successes, not raw-only reads
or errors. Backpressure rejects a local start without new traffic. There is no
automatic fallback, confirmation or retry.

This grant applies only to `common/41/1/1`, selector1, uint8, single ACTUAL GET.
RANGE, STEP, multi-GET, SET, other conditional rows, peer-query
and constructor selection remain denied. `client:u29-get1` is catalogue caller
accounting for this property path, not a selectable constructor alias. Nothing
is enabled by default and no entity/application package is required or added.
LOG op80/op81 have their own separately tagged, per-call acknowledged mutating
retrieval API; see [LOG count and record traversal](log-traversal.md). They are
not ordinary property reads or aliases of this property.

`tests/test_log_get.py` exercises ordinary manual requests, source retention,
server-required selection/outcome access, peers, cache/exposure, timeout/cancel,
backpressure and exact emitted source. Native/configuration proof does not imply
hardware or consolidated final-target acceptance.
