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
matching eligibility row. Condition, side-effect and text-capacity facts retain
their declared unknowns; private research paths are not part of public source.

## Schema

Schema identifier: `zehnder-protocol-declarations/1`.

| Member | Records | Meaning |
| --- | ---: | --- |
| `provenance` | — | Authority, scope, reconciliation/unknown policy, explicit eligibility exceptions and retained-record counts |
| `units` | 27 | `profile`, `unit`, `max_subunit`, `presence` facts |
| `properties` | 169 | property identity/subunit scope, representation, read facts, gate, eligibility, text facts, presence |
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
- `read`: `supported`, `type_byte`, `range_query`, `side_effects`.
- `gate`, `eligibility`, `presence`, `text`.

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

TEXT declarations have null fixed width and a `text` block with
`capacity_source`, `read_decode.mode`, `read_decode.max_bytes`, `nul_terminated`,
`nul_in_capacity`, `multi_get`, `oem_input_capacity_bytes` and
`local_encoded_capacity_incl_nul` (plus optional `write_bound`). Null means
unknown/caller-local; no null is converted to a protocol maximum. A declaration
with `multi_get: true` must carry an explicit positive bounded capacity.
`range_query` must be `not-rangeable` for TEXT and a `range+step` declaration for
fixed-width range-capable selectors. Canonical selector `0x09` TEXT requires
`nul_terminated: true`; a definite non-NUL-terminated declaration is rejected.
`nul_in_capacity` remains per-row unverified metadata, not inferred truth.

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
   block for numeric selectors, range/step declaration only for range-capable
   fixed-width selectors, canonical NUL termination (`nul_terminated: true`) for
   selector `0x09` property and peer TEXT blocks, and explicit positive capacity
   for `multi_get` text.
5. Unique peer-query indices, valid GET request type byte, declared unit and
   representation consistency; retained peer/constructor records preserve their
   `send_authorized` boolean rather than deriving permission.
6. Unique constructor keys, valid unit and optional opcode ranges, request-field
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
- The one retained side-effect exception (`device-reset-possible`) remains
  visible rather than being flattened into `none-proven`.
- Selection prefixes, text budgets and descriptor-serving choices are not
  declared here as universal protocol limits.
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
scopes, false TEXT NUL-termination claims, missing text bounds, inconsistent
eligibility exceptions and malformed constructor/peer records are rejected.
