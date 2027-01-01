# Shared persistent source store (P3)

This is the bounded exact reported-source layer for the refactor. It stores
exact, entity-independent device state for explicitly selected identities and
proves it on one already-supported telemetry path: the PDO 81/82 duration
values. The shared core provides explicit identity and selection-policy seams
for later source families; it is **not** a PDO pipeline, an RMI/multi-GET
executor, a read-part/descriptor schema, a request scheduler or a control
surface.

The implementation consumes the accepted shared representation contract in
`components/zehnder_comfoair_q/representation.h` (`Representation`,
`WireValue`, `RepresentationValue`, `decode_representation`,
`representation_value_fits`, `representation_width` and the selector helpers).
The replaced private `pdo_decode.h` / `PdoType` / `PdoValue` /
`decode_pdo_value` / `pdo_type_size` API is not present and has no alias or
compatibility wrapper.

## Data flow

```text
existing CAN receive automation
  -> ZehnderComfoAirQ::receive_duration_state(message, endpoint, can_id, extended, rtr)
  -> decode_representation(Representation::UINT32, ...) once
  -> RawStateStore<uint16_t, 2, 8>::commit(endpoint, RepresentationValue, receipt ms, origin)
  -> get_raw_state(endpoint) raw access (always available)
  -> optional publish_duration_state(...) serving consumer when entity types exist
```

Both the raw read path and the optional serving consumer use the accepted stored
sample. The serving adapter publishes a copy of what the store returned, not a
separate decode result. There is no shadow decode, dual path or publish-direct
fallback.

## Shared core API

`components/zehnder_comfoair_q/raw_state_store.h` is standard C++ only: it
depends on `representation.h` and does not include ESPHome, entities, logging,
CAN drivers or clock services.

### Store and selection

```cpp
template <typename Identity, std::size_t Capacity, std::size_t MaxEncodedBytes,
          typename Policy = RawStateDirectPolicy<Identity>>
class RawStateStore;
```

| Parameter | Contract |
| --- | --- |
| `Identity` | Consumer-supplied explicit source identity type. |
| `Capacity` | Maximum number of selected storage entries. |
| `MaxEncodedBytes` | Explicit per-sample encoded byte capacity bound. |
| `Policy` | Consumer-supplied identity validity/lookup/match/overlap policy. |

`RawStateSelection<Identity>` contains:

| Field | Meaning |
| --- | --- |
| `identity` | Explicit selected storage identity. |
| `representation` | Declared `Representation`; `Representation::UNKNOWN` marks an unused slot. |
| `text_capacity` | NUL-inclusive capacity bound for `Representation::TEXT`; must be zero for fixed-width representations. |

`RawStateDirectPolicy<Identity>` is the default policy: identities are compared
with `operator==`, all identities are structurally valid, only an exact match is
accepted for commit and repeated identities overlap. A source family with
wildcard/scope or range rules supplies its own policy with the same four static
operations:

- `valid(identity)`: selection/candidate structural validity;
- `equal(selection, query)`: lookup equality used by `get_raw_state`,
  `is_selected`, `get_age_ms` and `status`;
- `match(selection, candidate)`: whether a selection accepts a commit identity;
- `overlaps(left, right)`: whether two selections conflict in `configure()`.

`configure(const std::array<Selection, Capacity> &)` validates the complete
selection before changing any state. It rejects an unsupported/unadopted or
unknown representation, a fixed width or declared TEXT capacity above
`MaxEncodedBytes`, a zero TEXT capacity, nonzero `text_capacity` on a
fixed-width selection, an invalid identity or overlapping selections. A rejected
configuration preserves every previous entry, retained sample, presence state
and the accepted-commit high-water mark. An accepted configuration replaces the
selection and clears every sample to explicit absence while preserving the
high-water mark, so no accepted identity is reused across reconfigure.

A default-constructed store is unconfigured: nothing is selected and every
commit returns `UNSELECTED`. The P3 component calls
`raw_state_store_.configure(DURATION_RAW_STATE_SELECTIONS)` in `setup()`. This
slice selects exactly `{81, Representation::UINT32}` and
`{82, Representation::UINT32}` with the classic-CAN capacity bound of eight
encoded bytes. There is no auto-registration by received id, no per-frame
allocation, no YAML selection framework and no implicit request traffic.

### Sample and metadata

`RawStateSample<Identity, MaxEncodedBytes>` retains:

- `identity`: the exact committed source identity;
- `representation`: the declared `Representation`;
- `value`: the canonical `WireValue` (raw bits plus signedness); for `TEXT` the
  numeric field is not an authority and P2 decoding leaves its default value;
- `encoded`: owned copy of the original encoded bytes in order, up to
  `MaxEncodedBytes`, with `encoded_length`;
- `text_length`: text byte length excluding the terminating NUL for `TEXT`, and
  zero for fixed-width representations;
- `received_ms`: caller-supplied receipt/commit time in uint32 milliseconds;
- `commit_id`: nonzero accepted-commit identity distinct from receipt time;
- `origin`: `RawStateOrigin` with full CAN id plus extended and RTR flags.

No physical units, side assignment or device timestamp is guessed. The store
does not interpret CAN ids, send requests or apply conversions.

### Commit identity scope and lifecycle

`commit_id` identifies one **accepted** store commit, not a timestamp and not a
wire/device identity:

- It is a per-`RawStateStore`-instance monotonic `uint64_t`. The instance starts
  at high-water mark `0`; the first accepted commit gets `1`, and every later
  accepted commit to any selected identity gets the next integer.
- Identities are allocated only after every validation succeeds. A rejected
  update consumes no identity and leaves the previous sample and its
  `commit_id` unchanged. No accepted identity is reused or wrapped.
- Two valid accepts with the same source, value, origin and `received_ms` still
  get distinct identities. Timestamp coincidence is not identity.
- Once the sequence reaches `UINT64_MAX`, further commits fail atomically with
  `RawStateCommit::IDENTITY_EXHAUSTED`; the existing sample and high-water mark
  remain unchanged. `advance_commit_identity()` exposes the same checked
  allocation rule for extensions that consume the shared identity contract.
- Copying a `RawStateSample` copies its identity, value, bytes and `commit_id`.
  The copy is a stable snapshot whose identity and bytes outlive later commits
  and reconfiguration.
- Identity scope is one store instance. Distinct `RawStateStore` objects (or
  copies of one) have independent sequences; identities are not global or
  durable across boots.

The store adds one high-water-mark integer plus one `commit_id` field per
selected sample slot; it keeps no history or identity event list.

## Update contract

`commit(identity, value, received_ms, origin)` accepts an **already decoded**
`RepresentationValue` from the shared P2 codec. Caller preconditions: the value
is the exact decode of the borrowed encoded bytes for the declared
representation, and `value.encoded` stays valid for this call only (the store
copies the bytes). The store does not re-decode, rescan or silently repair
inputs. It validates, in order:

1. the committed identity resolves to a selected entry through `Policy::match`
   (with `Policy::valid(identity)` required before matching);
2. the declared representation equals the selected representation
   (`TYPE_MISMATCH` otherwise);
3. fixed-width: encoded length equals `representation_width(representation)` and
   does not exceed `MaxEncodedBytes` (`WIDTH_MISMATCH`), encoded pointer is
   non-null (`INVALID_INPUT`), `text_length` is zero and
   `representation_value_fits(representation, value.numeric)` accepts the
   canonical value bits and signedness (`INVALID_VALUE`); BOOL accepts only
   canonical unsigned 0/1 while retaining the original wire octet;
4. `TEXT`: encoded length is nonzero and within the selected `text_capacity` and
   `MaxEncodedBytes` (`WIDTH_MISMATCH`), encoded pointer is non-null
   (`INVALID_INPUT`), and `text_length + 1 == encoded_length`,
   `text_length < encoded_length` and `encoded[text_length] == 0`
   (`INVALID_VALUE`). The store checks only this bound and terminal shape; it
   does not rescan the text or derive a type from length.

Only `RawStateCommit::STORED` changes storage. A rejected update is atomic:
value, encoded bytes, origin, last-good receipt time and `commit_id` are
unchanged, and no identity is consumed. That includes malformed frames, which
leave the previous valid sample intact. A valid repeated value is still
committed with a new identity and refreshes all reception metadata.

## Reads, borrowed pointers and snapshots

`get_raw_state(identity)` returns `nullptr` for absence or an unselected
identity, otherwise a `const RawStateSample *` borrowing the mutable slot in the
store:

- the pointer keeps the same address while the store lives, but the next
  accepted commit to that selected entry **replaces the pointed-to contents**
  (value, encoded bytes, origin, timestamp and `commit_id`);
- a rejected commit leaves the slot unchanged;
- do not retain the pointer as a snapshot across commits, reconfiguration or
  callbacks that can receive telemetry. Copy `RawStateSample` to own a stable
  value whose fields and identity outlive later commits. The copied snapshot
  owns its encoded bytes and does not point back into the store.

The serving adapter follows this rule: it copies the stored sample before
publishing, so a reentrant receive triggered by an entity callback may replace
the store slot with a newer identity/value while the outer publication still
serves the identity/value it read. The existing raw sensor and text sensor
receive their own published values; an entity callback that stores a
`RawStateSample` copy keeps that event's original `commit_id` and fields.

`get_age_ms()` and `status()` use wrap-safe uint32 subtraction. There is no
default expiry interval and no autonomous stale-triggered entity change; the
caller owns the policy. `RawStateStatus` distinguishes `ABSENT`, `PRESENT` and
`STALE`; explicit presence plus `received_ms` keeps absence and staleness
distinct.

## Missing, stale, invalid and zero

These are distinct:

- **absent** - the identity is unselected or no valid sample has arrived;
- **present** - a sample exists and its age is within a caller-supplied maximum;
- **stale** - a sample exists but is older than the caller's maximum;
- **invalid** - a `commit()` rejection; it is not stored state;
- **zero** - a normal present sample with numeric value `0`.

The `0xffffffff` duration sentinel is a valid `UINT32` and is stored exactly. Its
"no scheduled change" `n/a` presentation stays in the serving adapter; it is not
encoded as zero or filtered out of the store.

## Result identity, partitions and bounded larger values

The shared core accepts an explicit, stable identity supplied by the consuming
extension. It does not define PDO node/group matching or RMI peer/unit/subunit/
property or read-part schemas; those remain extension responsibilities. A
consuming layer may include an explicit result-partition tag in its identity so
the same logical source in distinct partitions (for example ACTUAL versus a
descriptor result) has separate slots, values, receipts and commit identities.
Rejected cross-partition updates leave every partition's last-good state intact.
`Policy::match` may accept an actual origin identity for a selected scope and
the sample retains that exact committed identity while lookup uses the selected
key.

The encoded storage capacity is explicit per store (`MaxEncodedBytes`).
The P3 duration slice selects the actual eight-byte classic-CAN bound; a
consuming source family can select a larger capacity and declare a NUL-inclusive
`TEXT` bound.
Canonical numeric values and bounded `TEXT` values up to the explicit capacity
are retained exactly without truncation; a value exceeding the selected or
store bound is rejected atomically. No universal endpoint catalogue, per-frame
heap storage or automatic slot registration is introduced.

## Duration receive and optional serving

The component's real receive path is:

```cpp
RawStateCommit receive_duration_state(const std::vector<uint8_t> &message,
                                      uint16_t endpoint_id, uint32_t can_id,
                                      bool extended,
                                      bool remote_transmission_request);
```

It decodes the declared four-byte little-endian `Representation::UINT32` once
through `decode_representation()`, captures `millis()` after a successful
decode, and commits the decoded value with the original bytes, CAN origin and
receipt time to the component's selected raw store. It returns the store
outcome: `STORED` for an accepted sample, `WIDTH_MISMATCH` for a payload that is
not the declared width, `UNSELECTED` for an endpoint outside this slice's
selection, or another store rejection. It does not reference sensor,
binary_sensor or text_sensor types and is available in an entity-free component
configuration.

`publish_duration_state()` is the optional serving wrapper for the existing
production entities. It compiles only when `USE_SENSOR` and `USE_TEXT_SENSOR`
are both present in the generated ESPHome configuration. It requires non-null
`raw` and `formatted` entity pointers, calls `receive_duration_state()` once,
returns without publishing on any rejection, and otherwise serves from a copied
stored sample. The raw float sensor keeps its existing behavior and throttle
filter; the text sensor keeps `seconds_to_human_readable` (including `n/a`).
The store stays exact even where the existing HA float cannot represent values
above 2^24 exactly.

Existing production entity ids, names, units, filters, request schedule, command
bytes and control paths are unchanged. Receive, store and serve are read-only;
they never transmit control commands or create/request PDO traffic.

### Entity-free configuration

A raw-only configuration uses the same component schema and `on_frame`
automation without any entity packages or serving components:

```yaml
external_components:
  - source:
      type: local
      path: components

canbus:
  - platform: esp32_can
    id: comfoair_canbus
    tx_pin: GPIO6
    rx_pin: GPIO7
    bit_rate: 50kbps
    can_id: 0

zehnder_comfoair_q:
  id: comfoair
  canbus_id: comfoair_canbus
  request_interval: never
  request_ids: []
  on_frame:
    - can_id: 0b00000000000000000000001000000
      can_id_mask: 0b11111000000000011111111000000
      use_extended_id: true
      remote_transmission_request: false
      then:
        - lambda: |-
            auto pdo_id = id(comfoair)->get_pdo_id_from_can_id(can_id);
            if (pdo_id == 81)
              id(comfoair)->receive_duration_state(x, 81, can_id, true, remote_transmission_request);
            else if (pdo_id == 82)
              id(comfoair)->receive_duration_state(x, 82, can_id, true, remote_transmission_request);
```

Consumers then read `id(comfoair).get_raw_state(81)` / `(82)` (or
`id(comfoair)->get_raw_state(...)` in lambdas) directly. The `esp32_can` pins
and board/target configuration are illustrative and must match the actual board
wiring; the component and automation schema are the same as the production
packages. A malformed, wrong-width or unselected frame leaves the previous
stored sample and identity unchanged.

## Test-only privileged high-water fixture

`RawStateStore`'s accepted-commit high-water mark is private and is normally
advanced only by accepted `commit()` calls. To let tests exercise the real
terminal identity boundary without exposing a production setter, the store
header declares a narrowly named privileged test fixture only when the whole
test target explicitly opts in with `ZEHNDER_RAW_STATE_TEST_ACCESS` before any
header inclusion:

```sh
g++ ... -DZEHNDER_RAW_STATE_TEST_ACCESS=1 ...
```

The guard is absent by default and must be absent from production and SDK
configurations. `HOST` selection alone is not an opt-in. The fixture support
definition is test support in `tests/raw_state_test_fixture.h`, not runtime
component code. The guarded declarations add only the fixture type forward
declaration and a friend declaration; they add no data member, alignment, vtable,
heap allocation, runtime branch, second counter or production API.

### Fixture contract

`RawStateStorePrivilegedTestFixture` provides two static template operations on
a real `RawStateStore` instance:

| Operation | Contract |
| --- | --- |
| `seed_high_water(store, high_water)` | Sets the existing `last_commit_id_` high-water mark to `high_water` and returns `true`. Returns `false` without modifying the store if `high_water` is below the current high-water or below any retained sample's `commit_id`. Valid targets include `UINT64_MAX - 2`, `UINT64_MAX - 1` and `UINT64_MAX`. |
| `high_water(store)` | Read-only observation of that same high-water mark for assertions. |

Seeding changes only the existing high-water mark. It does not alter selection,
presence, retained sample values, exact encoded bytes, accepted `commit_id`
values, `received_ms`, CAN origin or borrowed sample pointers. It does not
create a sample for an absent identity and does not reduce an existing
high-water, so retained identity history stays possible.

### Usage constraints

- Seed only an owned, configured, quiescent test fixture before the tested
  operation; never seed during a callback, drain or transaction.
- A chosen high-water must not precede the prior high-water or retained sample
  identities; the fixture rejects an attempted lowering.
- Use separate fresh fixtures for different lower seeds. Do not reset live
  production sequences or rely on reused identities.
- Define the guard for every translation unit in the test executable before any
  header inclusion (for example as a whole-target compiler/build flag). Do not
  define it in a lambda, a late header or a single translation unit. Do not mix
  default and opted-in class definitions in one executable even though the
  object layout matches; that is an ODR violation. Keep test executables
  separate from production and SDK binaries.
- The fixture is setup/observation only. Requests, reception, callbacks, copies
  and serving continue to use the real public store and component APIs.

Example (compile the whole test target with `-DZEHNDER_RAW_STATE_TEST_ACCESS=1`):

```cpp
#include <array>
#include <cstdint>

#include "raw_state_store.h"
#include "raw_state_test_fixture.h"

using Store = zehnder_comfoair_q::RawStateStore<uint16_t, 2, 8>;
using Fixture = zehnder_comfoair_q::RawStateStorePrivilegedTestFixture;

const std::array<Store::Selection, 2> selections{{
    {uint16_t(81), zehnder_comfoair_q::Representation::UINT32, 0},
    {uint16_t(82), zehnder_comfoair_q::Representation::UINT32, 0},
}};
Store store;  // owned, configured, quiescent fixture
store.configure(selections);
Fixture::seed_high_water(store, UINT64_MAX - 1);
// A valid public commit now receives UINT64_MAX; the next returns
// zehnder_comfoair_q::RawStateCommit::IDENTITY_EXHAUSTED.
```

Later layers that need to seed an actual configured store (for example a
component's shared store in a later test bridge) must follow the same
whole-target guard rule and reach the real instance without introducing ordinary
mutable production access. This P3 fixture does not add those later-layer
accessors or friend declarations.

Verification: `python -B tests/test_raw_state_seam.py` compiles a default
negative probe that must fail with the private `last_commit_id_` access error,
compiles and runs the opted-in real-store checks (including the terminal
`UINT64_MAX - 2` / `UINT64_MAX - 1` / `UINT64_MAX` boundaries, copy/reconfigure
preservation, state invariance and multi-translation-unit guard consistency),
and compares `sizeof`/`alignof`/type traits in separate default and opted-in
builds.

## Verification

- `tests/raw_state_checks.cpp`, compiled by `tests/test_raw_state.py` with
  `g++ -std=c++20 -Wall -Wextra -Werror` and no ESPHome headers: absent versus
  zero; unconfigured/empty/invalid/duplicate/overlapping selections; complete
  configure atomicity and accepted reconfigure clearing samples without identity
  reuse; endpoint separation; exact `UINT32`/`INT64`/narrower/`BOOL` bits with
  literal expectations and canonical BOOL normalization over original wire
  bytes; retained encoded bytes and origin; accepted commit identity across
  same-time repeats, rejection retention and non-consumption, copied snapshots,
  borrowed-slot replacement and exhaustion boundary; wrap-safe ages and
  caller-owned staleness; exact nine-byte and full-capacity `TEXT` retention with
  caller-buffer mutation and no truncation; malformed/over-bound TEXT rejection;
  same source across distinct result partitions and rejected cross-partition
  updates; custom identity-policy validity/lookup/match/overlap behavior; and no
  heap allocation per numeric or TEXT commit.
- `tests/entity_free_checks.cpp`, compiled and run as a real ESPHome host
  firmware by `tests/test_entity_free.py`: proves no sensor/binary_sensor/
  text_sensor component or entity define is enabled, then receives real PDO
  81/82 frames through the component trigger, reads exact stored samples and
  identities, checks malformed/unselected rejections and verifies no TX or
  solicitation.
- `tests/startup_checks.cpp` proves the serving-enabled host path: empty store
  before telemetry, exact stored duration samples and metadata/identity after a
  real receive, same-value repeat identity, reentrant callback snapshot and outer
  publication through nested real RX, and that wrong classic CAN widths preserve
  the cache, identity, timestamps and both entities without transmitting commands.
- `tests/test_can_transport.py` checks the generated duration call still carries
  the endpoint identity and origin metadata on the production binding.
- `tests/test_protocol_source_contract.py` guards the shared representation
  authority, the removed legacy decoder symbols and the real P2 decode call on
  the component receive path; it is supplementary structural evidence.
- `tests/test_raw_state_seam.py` compiles `tests/raw_state_seam_default_probe.cpp`
  without the guard and requires the private `last_commit_id_` access error,
  then compiles `tests/raw_state_seam_checks.cpp` with
  `tests/raw_state_seam_peer.cpp` under the whole-target opt-in guard to prove
  real-store terminal seeding (`UINT64_MAX - 2`, `UINT64_MAX - 1`, `UINT64_MAX`),
  rejection/last-good/absence invariance, copy and configure/reconfigure
  high-water preservation, multi-translation-unit consistency and that separate
  default/opted-in `tests/raw_state_layout_probe.cpp` builds report identical
  sizes, alignments and type traits.

Commands:

```sh
python -B tests/test_raw_state.py
python -B tests/test_raw_state_seam.py
python -B tests/test_entity_free.py
python -B tests/test_pdo_decode.py
ESPHOME_VERSION=2026.10.1 make test
```
