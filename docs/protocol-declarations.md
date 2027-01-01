# Shared protocol declarations

`components/zehnder_comfoair_q/protocol_declarations.json` retains the declared
RMI/read facts shared by the P2 foundation and later consumers. It is knowledge
independent of installation selection: importing or validating it allocates no
state, generates no request, exposes no entity and grants no permission.

## Context

RMI property identities, declared representations, established conditions and
side-effect facts must not be redefined independently by each read consumer.
The P2 document adopts the complete retained set with explicit unknowns and a
single validation contract against the shared representation table.

Authority is the selected consolidated R1.10.0 application reference (revision
r5 with its bound evidence erratum), whose direct evidence remains private
outside this repository. The JSON row identities, selectors, widths,
signedness/layout and unit maximum subunits were reconciled with that
reference. Declared eligibility was reconciled except for explicit row-specific
exceptions recorded in `provenance.eligibility_exceptions`; such a row keeps a
conservative non-granting classification where the reference catalogue has no
matching eligibility row. Operation-specific GET/SET gates, empty-text handling
and text bounds are qualified explicitly where established; text read/decode
capacity is distinct from SET write bounds, and `multi_get`/capacity metadata is
not operation admission permission. Condition, side-effect and text-capacity
facts retain their declared unknowns; private research paths are not part of
public source.

## Schema

Schema identifier: `zehnder-protocol-declarations/1`.

| Member | Records | Meaning |
| --- | ---: | --- |
| `provenance` | — | Authority, scope, reconciliation/unknown policy, explicit eligibility exceptions and retained-record counts |
| `units` | 27 | `profile`, `unit`, `max_subunit`, `presence` facts |
| `properties` | 169 | property identity/subunit scope, representation, read facts, gate, eligibility, text facts, presence, and optional operation-specific `set_facts` |
| `peer_queries` | 96 | retained peer-query descriptors with `send_authorized: false` |
| `read_constructors` | 21 | retained read-constructor descriptors with `send_authorized: false` |

The 27/169/96/21 counts are knowledge accounting. They are not supported-read
counts, admission totals, validated firmware permissions or approved operations.
All `app_ready`/`live_authorization` style flags from research are not capability
grants; public declarations retain explicit unavailable/unknown classifications
rather than promoting them.

Each `provenance.eligibility_exceptions` record identifies one declared property
by `profile`, `unit`, `property`, `subunit_scope` and `selector`. It records
`tsv_row`, `catalogue_eligibility_row: "absent"`, the retained
`retained_eligibility` (restricted to non-granting `review-only` or
`unresolved` and required to match the property row), `retained_from` and
`provenance` text. Validation rejects unmatched rows, selector/scope or
eligibility disagreement, duplicate exceptions, a non-absent catalogue claim
and any attempt to record a granting eligibility as an exception.

### Property representation fields

Each property declares:

- `profile`, `unit`, `property`, `subunit_scope` (`range` with `first`/`last` or
  `subunit-0`) and `max_subunit`.
- `selector`, `type`, `width`, `signedness`, `endianness`.
- `read`: `supported`, `type_byte`, `range_query`, `side_effects` (plus optional
  `side_effects_detail` where a side-effect classification needs its conditional
  meaning stated).
- `gate`, `eligibility`, `presence`, `text`, and optional `set_facts`.

Declared types follow the canonical table:

| Selector | Type | Width | Signedness | Endianness |
| ---: | --- | ---: | --- | --- |
| `0x00` | `bool` | 1 | `boolean` | `not-applicable` |
| `0x01` | `uint8` | 1 | `unsigned` | `not-applicable` |
| `0x02` | `uint16` | 2 | `unsigned` | `little` |
| `0x03` | `uint32` | 4 | `unsigned` | `little` |
| `0x04` | `uint64` | 8 | `unsigned` | `little` |
| `0x05` | `int8` | 1 | `signed` | `not-applicable` |
| `0x06` | `int16` | 2 | `signed` | `little` |
| `0x07` | `int32` | 4 | `signed` | `little` |
| `0x08` | `int64` | 8 | `signed` | `little` |
| `0x09` | `text` | null | `text` | `not-applicable` |
| `0x0A` | `cn_time` | 4 | `unsigned` | `little` |
| `0x0B` | `cn_version` | 4 | `unsigned` | `little` |

Selectors `0x07` (`int32`) and `0x0A` (`cn_time`) are established firmware
selectors with the declared width/signedness/layout metadata above, but they are
not adopted by this foundation: no retained property row or current production
consumer uses them. A declaration using them is rejected explicitly rather than
treated as an unknown or silently coerced. The established `0x0A` metadata does
not introduce TIME decoding or a semantic time feature. The adopted `0x0B`
VERSION representation is the raw 4-byte little-endian unsigned value; it does
not establish a semantic version display or endpoint meaning. Peer-query rows
omit `signedness` and follow the canonical selector signedness, so the retained
selector-`0x0B` peer query declares `endianness: "little"`.

Range capability belongs to the declared selector metadata contract: only
selectors `0x01..0x08` and `0x0A` are range-capable. Selectors `0x00` (BOOL),
`0x09` (TEXT) and `0x0B` (VERSION) are not range-capable and must declare
`range_query: "not-rangeable"`; range-capable selectors require
`range_query: "range+step"`. The former selector-0 read asymmetry and VERSION
range claims are removed. Remote GET RANGE/STEP requests for non-range-capable
selectors return `0x0F`, while generic pure codec Type-bit decoding/formability
for supplied bytes is a separate contract and is not restricted by this server
metadata table.

Null descriptor limits use per-selector type-extreme defaults only for
range-capable selectors: selector `0x01` is `0/255/1`; `0x02`/`0x03`/`0x04`
are unsigned extrema with step 1; `0x05`/`0x06`/`0x07`/`0x08` are signed
extrema with step 1; selector `0x0A` hardcodes `0/0x4792BC7F/1` and ignores the
limits pointer. `0/255/1` is exact only for selector `0x01`. Selectors `0x00`,
`0x09` and `0x0B` have no range-metadata handler. This P2 catalogue does not
synthesize received limit values or infer SET permission from null limits.

TEXT declarations have null fixed width and a `text` block with
`capacity_source`, `read_decode.mode`, `read_decode.max_bytes`, `nul_terminated`,
`nul_in_capacity`, `multi_get`, `oem_input_capacity_bytes` and
`local_encoded_capacity_incl_nul` (plus optional `write_bound`). For property GET
facts, `capacity_source` is either `accepted-oem-input` (with
`oem_input_capacity_bytes` set to the established OEM GET capacity) or
`caller-local`. When no universal GET maximum is established,
`capacity_source` is `caller-local`, `oem_input_capacity_bytes` is null,
`read_decode.mode` is `caller-local` and `read_decode.max_bytes` is null.
`local_encoded_capacity_incl_nul` records an explicit local NUL-inclusive decode
budget where retained and is independent of the OEM GET maximum;
`read_decode.max_bytes` remains null for caller-local properties rather than
being populated from a local budget or SET bound. `write_bound.max_bytes`
separately records an established SET copy bound and never implies a GET
maximum; `set_facts.text_max_bytes` is validated only against that SET
`write_bound`, never against GET read-decode capacity.

The firmware reply writer is bounded by reply/assembly capacity (maximum 256
bytes) and forces a final NUL at `base[capacity-1]`, truncating a longer source;
that remote truncation does not prove the complete source text, a universal OEM
GET maximum or a caller-local budget. The pure host TEXT codec instead requires
a terminating NUL inside the caller-supplied NUL-inclusive capacity and rejects
over-budget or unterminated input; host decoding does not emulate truncated
"success". Source-storage allocation maxima and NUL guarantees beyond captured
blocks remain explicit unknowns.

A declaration with `multi_get: true` must carry an explicit positive bounded
capacity from `read_decode.max_bytes` or `local_encoded_capacity_incl_nul`.
`multi_get` and capacities describe bounded text multi-GET formability/capacity
knowledge, not general endpoint admission permission or a selected group
composition. Canonical selector `0x09` TEXT requires `nul_terminated: true`; a
definite non-NUL-terminated declaration is rejected. `nul_in_capacity` remains
per-row unverified metadata, not inferred truth.

### Operation-specific GET/SET qualification

Top-level `gate`, `read` and `text.read_decode` describe declared GET/read facts.
Optional `set_facts` records established SET-only facts without qualifying GET or
granting permission: it requires `gate` (gate metadata or null), and may carry
`rejects_empty_first_byte` (TEXT property only) and `text_max_bytes` (positive,
TEXT property only, required to equal `text.write_bound.max_bytes`). A SET
condition, guard or hazard is recorded in `set_facts.gate`/detail rather than
being promoted to the top-level GET gate.

- Unit 1 property 20 decimal (`0x14`) has GET facts with no mode or empty-text
  gate and valid NUL-only text results; its SET facts reject an empty first byte
  and copy at most 32 bytes. Its aggregate `eligibility` remains `review-only`
  (the current reference retains review-only/mutating for the combined GET+SET
  endpoint) and is not promoted to `observe`. No universal GET maximum is
  established: `oem_input_capacity_bytes` and `read_decode.max_bytes` are null
  with caller-local source, while an explicit local 32-byte example/result
  budget remains local with overflow rejection in the shared TEXT codec and is
  not advertised as an OEM GET maximum. The known 32-byte SET bound remains in
  `text.write_bound` and `set_facts.text_max_bytes`.
- Unit 1 properties 8, 11, 12 and 13 (`08/0B/0C/0D`) have pure, ungated GET
  facts (`gate.kind: "none"`, `read.side_effects: "none-proven"`). Their known
  SET 4/5 mode condition (`0x1F` outside; mode greater than 8 asserts) is
  recorded only in `set_facts.gate`. Their aggregate `eligibility` remains
  `review-only`: pure GET facts do not grant admission or general NODE
  multi-GET. No universal OEM GET maximum is established for these TEXT rows:
  `capacity_source` is `caller-local`, `oem_input_capacity_bytes` and
  `read_decode.max_bytes` are null, and the retained 32/32/32/3-byte local
  decode budgets are distinct from the 32/32/32/3-byte SET `write_bound` and
  `set_facts.text_max_bytes` budgets. Unit 26 property 4 follows the same
  caller-local/null-GET-max shape with its local and SET budgets both 32 bytes;
  its `control` eligibility and no-mode-gate GET facts remain unchanged.
- Unit 30 properties 10 (`0x0A`) and 17 (`0x11`) have ungated GET facts
  (`gate.kind: "none"`, `read.side_effects: "none-proven"`) and remain
  `control` eligibility with their selector/width metadata unchanged. Their
  SET-only condition (`set_facts.gate.kind: "set-only-condition"`; failure returns
  status `0x20`) is recorded in `set_facts`, never as a GET gate. The remaining
  unit 30 properties are not changed by this qualification; their retained
  pending/fail-closed behavior is not erased by these two row facts.
- Unit 22 property 2 (`VALVE 0x16/02`, subunits 1..2) has ungated GET facts
  (`gate.kind: "none"`, `read.side_effects: "none-proven"`) and retains
  `review-only` eligibility. Its SET requires application mode 4/5 (`0x1F`
  outside); a raw value greater than 1000 reaches a no-return assertion, not a
  normal `0x1E` range error, and this hazard is recorded in `set_facts.gate`.
- Unit 25 property 4 (`PREHEATER 0x19/04`) has ungated GET facts
  (`gate.kind: "none"`, `read.side_effects: "none-proven"`), with its mode 4/5
  SET condition (`0x1F` outside) in `set_facts.gate`. Unit 25 property 5
  (`PREHEATER 0x19/05`) also has `gate.kind: "none"` but is source-conditional,
  not denied: in application modes 4/5 GET returns the live source, while
  other modes use the cached-default branch; its mode 4/5 SET condition and
  shared `0..100` check (`0x1E` outside) remain in `set_facts.gate`.
  `eligibility` remains `review-only` for both. The hazardous unit 25 property 2
  (`PREHEATER 0x19/02`, `read.side_effects: "device-reset-possible"`,
  `review-only`, no SET facts) is unchanged and remains distinct.
- Unit 27 property 2 records `read.side_effects:
  "lazy-state-initialization-possible"` with detail that GET lazily initializes
  RF state when its initialization flag is zero and is not side-effect free.
  `eligibility: "observe"` remains retained reference metadata, not a read-safety
  grant; no new mode gate, safe state probe, physical RF procedure or permission
  is invented.
- `multi_get: true` is bounded formability/capacity metadata, not permission for
  arbitrary members. The accepted scoped grouped TEXT pair (unit 1 property 20
  and unit 26 property 4) remains selection/admission policy for later read
  consumers; P2 validation and pure codecs do not hardcode a selected pair or
  promote unsupported unit 1 property 4 serial multi-GET.

### Peer-query profile semantics

All 96 retained peer-query descriptors carry `profile: "common"` as their
retained shared-query descriptor label, while many referenced units are declared
only under the `comfoair` unit profile. The peer-query `profile` is descriptor
metadata, not installation selection, a unit-profile relabel or a permission.
Validation therefore requires the referenced `unit` to exist in the declared
unit set without requiring the unit's `profile` to equal the peer-query profile.
Peer-query `send_authorized` remains `false`; selection, admission and traffic
remain later-policy concerns.

## Validation API

`components/zehnder_comfoair_q/declaration_validation.py` is standard-library
Python, has no ESPHome dependency and fails fast with `DeclarationError`
(subclass of `ValueError`).

- `validate_protocol_declarations(document)` validates one parsed complete
  declaration object.
- `load_protocol_declarations(path)` reads JSON, validates it and returns the
  validated mapping.
- `canonical_representation(selector)` returns the immutable
  `RepresentationSpec` for an adopted selector or raises `DeclarationError` for
  unknown/unadopted selectors.

Validation covers:

1. Schema, provenance, explicit eligibility-exception structure/consistency/
   non-granting status and retained-record accounting consistency.
2. Unique units and unit profiles; required `subunit_scope.kind`; property
   unit/max-subunit references and legal subunit ranges; unique and
   non-overlapping property subunit coverage for each profile/unit/property,
   while preserving distinct `subunit-0` and positive-range scopes and allowing
   valid disjoint ranges.
3. Exact agreement of each declared representation selector/type/width/
   signedness/endianness with the canonical table.
4. Fixed-width versus TEXT shape consistency: no width for TEXT, null text
   block for numeric selectors, `range_query: "range+step"` only for the
   range-capable selectors `{0x01..0x08, 0x0A}` and `not-rangeable` for all
   non-range-capable selectors, canonical NUL termination (`nul_terminated:
   true`) for selector `0x09` property and peer TEXT blocks, capacity-source and
   decode-bound consistency (including caller-local properties requiring null
   `read_decode.max_bytes` independent of local and SET budgets), and explicit
   positive capacity from `read_decode.max_bytes` or
   `local_encoded_capacity_incl_nul` for `multi_get` text.
5. Optional `set_facts` structure and consistency: SET text bounds agree only
   with `text.write_bound.max_bytes`, text-only qualification fields are
   restricted to TEXT properties, SET gate/guard/hazard details do not qualify
   top-level GET facts, and `side_effects_detail` is required for the
   conditional lazy-state-initialization side-effect classification.
6. Unique peer-query indices, valid GET request type byte, declared unit and
   representation consistency; retained peer/constructor records preserve their
   `send_authorized` boolean rather than deriving permission.
7. Unique constructor keys, valid unit and optional opcode ranges, request-field
   structural shape and optional reply text budgets.

The validator does not choose installation groups, admit a property/operation,
enforce local storage budgets or decide whether a peer/procedure is available.
Those are later planner/executor policies consuming this shared knowledge and
the shared codec.

## Usage

```python
import importlib.util
from pathlib import Path
import sys

component_dir = Path("components/zehnder_comfoair_q")
spec = importlib.util.spec_from_file_location(
    "declaration_validation", component_dir / "declaration_validation.py"
)
assert spec is not None and spec.loader is not None
validation = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = validation
spec.loader.exec_module(validation)

declarations = validation.load_protocol_declarations(
    component_dir / "protocol_declarations.json"
)
properties = declarations["properties"]  # validated retained declarations
```

Consumers should load the shared file and call `validate_protocol_declarations`
(or `load_protocol_declarations`) instead of redefining selector/width/type
tables. Later read codegen/admission work consumes these declarations; the P2
foundation does not perform that selection or placement.

## Unknowns and limitations

- `null` capacities, `review-only`/`unresolved` classifications, explicit
  eligibility exceptions, unverified NUL-in-capacity details and
  peer/procedure `send_authorized: false` are preserved, not guessed or
  promoted.
- Unit 32 property 13 (`profile: "comfoair"`, subunit scope 1..1, selector
  `0x01`) is the explicit eligibility exception: the current reference TSV row
  `rmi-prop:20:listB:0d` supplies selector evidence, but the current reference
  CATALOGUE has no matching endpoint eligibility row for that unit/property. The
  row retains the conservative non-granting `review-only` classification from
  the P5 reusable input; no r5 eligibility, operation or permission is invented.
- Retained non-`none-proven` side-effect facts remain visible rather than being
  flattened into `none-proven`: `device-reset-possible` and the conditional
  `lazy-state-initialization-possible` RF-state GET fact. The latter does not
  establish a destructive physical RF action or a safe state probe.
- Unit 1 property 20 keeps aggregate `review-only` eligibility and an unknown
  universal GET maximum; its retained 32-byte local example/result budget is not
  an OEM maximum, while its established 32-byte SET bound remains explicit.
  Unit 1 properties 8, 11, 12 and 13 and unit 26 property 4 likewise carry
  unknown/null OEM GET maxima with caller-local 32/32/32/3/32-byte budgets and
  separate SET bounds; no local budget is widened or presented as an OEM GET
  maximum, and remote forced-NUL reply truncation is not treated as complete
  source text or host permission to accept truncated input.
- Unit 1 properties 8, 11, 12 and 13 have pure ungated GET facts and retain
  `review-only` eligibility; their 4/5 mode condition (`0x1F` outside, greater
  than 8 asserts) and SET copy budgets remain SET-only in `set_facts`.
- Unit 30 properties 10 and 17 keep `control` eligibility and selector/width
  facts; their SET-only condition and `0x20` failure status are recorded in
  `set_facts`, not as a GET gate. Unit 22 property 2, unit 25 properties 4 and 5
  keep `review-only` eligibility; their GET gates are `none`, with PREHEATER
  `0x19/05` recording live-versus-cached source selection rather than denial
  and the mode 4/5/`0x1F` and VALVE raw-greater-than-1000 SET conditions kept
  in `set_facts`. Hazardous PREHEATER `0x19/02` remains `device-reset-possible`
  and `review-only`.
- Range capability, operation-specific GET/SET facts and local/SET TEXT budget
  facts are data consumed by later read consumers; pure codec formability and
  eligibility metadata do not grant admission, pairing, descriptor exposure or
  active traffic.
- Selection prefixes, text budgets, `multi_get` flags and descriptor-serving
  choices are not declared here as universal protocol limits or operation
  permissions.
- No firmware execution, device access or runtime operation is performed by
  validation.

## Verification

```bash
python -B tests/test_protocol_declarations.py
```

The script validates the complete 27/169/96/21 catalogue, checks literal
retained facts and mutation cases, and verifies that unknown/unadopted selectors,
representation conflicts (including selector-`0x0B` endianness/signedness),
duplicate identities, missing scope kinds, invalid or overlapping subunit
scopes, false TEXT NUL-termination claims, false rangeability claims,
inconsistent caller-local/accepted-OEM capacity provenance or SET facts, missing
side-effect detail, missing text bounds, inconsistent eligibility exceptions and
malformed constructor/peer records are rejected. Literal positive pins cover the
twelve canonical range-capability entries, all 23 fixed-width BOOL/VERSION
non-rangeable rows, both unit 30 guard/gate rows, all four NODE TEXT rows, HMI
TEXT provenance, the VALVE/PREHEATER SET-only mode gates and the hazardous
PREHEATER property.
