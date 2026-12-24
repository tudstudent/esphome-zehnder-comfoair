# Optional Raw VERSION Readouts

Include `packages/version_readouts.yml` alongside the normal local component/base
configuration. It is not included by default. It adds five manual buttons and
unitless text readouts, with no startup requests, automatic polling or sweep.

| Profile | Peer / Unit / Subunit / Property | Readout ID |
| --- | --- | --- |
| comfoair | 1 / 01 / 01 / 06 | version_01_01_06_raw |
| comfoair | 1 / 01 / 01 / 07 | version_01_01_07_raw |
| comfoair | 1 / 01 / 01 / 09 | version_01_01_09_raw |
| comfoair | 1 / 01 / 01 / 0A | version_01_01_0a_raw |
| common | 1 / 02 / 01 / 05 | version_02_01_05_raw |

Unit/property numbers are hexadecimal. Each endpoint already has the admitted
selector0x0B VERSION, exact4-byte ACTUAL single-GET contract, OBSERVE eligibility,
none-proven read effects and unconditional presence/no gate. No fact/type/permission
changes or multi-GET permission are introduced. Canonical metadata calls signedness
not-applicable and endianness protocol; the existing VERSION codec supplies its
exact raw decoded unsigned four-byte value. This does not establish semantic fields.

The display is the decoded uint32 value as EIGHT uppercase hex digits with leading
zeros. For example, wire bytes `CD AB 34 12` yield decoded-value text `1234ABCD`,
not a wire-byte dump. There is no float conversion, major/minor/build interpretation,
firmware-version label or TIME endpoint/meaning. Missing data has no initial fake
`00000000`; a real reported zero may legitimately display that value after a read.
Ordinary failure/timeout retains absence or the last good sample/display, not a
fabricated fresh value. Hardware/OEM interpretation and persistence are unclaimed.

## Composition And Identity Access

The package and `reported-settings.yml` share the existing `reported_settings`
reader and `comfoair_rmi` owner IDs. Either include order works. Their callbacks
check source/representation/commit rather than assuming fixed selection indices;
existing numeric settings never receive a VERSION value. Filter ACTUAL/RANGE/STEP
requests and descriptor display actions also use exact identities/read parts.
No additional store, decoder, listener, lookup registry, queue or retry is added.

```cpp
using namespace zehnder_comfoair_q;
id(reported_settings).request({1, 1, 1, 6}, RmiGetType::ACTUAL);
ZehnderComfoAirRead::Sample source;
if (id(reported_settings).copy_reported({1, 1, 1, 6}, source)) {
  // source.value, encoded bytes, representation, receipt time and commit are exact.
}
```

Identity requests and identity outcome queries resolve exactly one selected SINGLE
group with that source/read part. Missing, disabled or multi-GET-only selections
refuse without transmission; an identity request cannot silently request grouped
members. Raw ACTUAL/descriptor copies remain selection-aware and separate.
The original explicit group-index API is still a genuine operation, including the
admitted grouped TEXT case; it is not a deprecated compatibility alias. Use it when
you intentionally selected a grouped operation. No grouped VERSION grant follows.

For entity-free access, select the same single groups with cache=true/expose=false
and use the identity raw-copy API without the optional text entities. Stored serving
requires exposed/cache-enabled ACTUAL data, expected VERSION source/type and exact
nonzero callback commit. It snapshots before publishing and never reparses CAN or
decodes retained bytes a second time. Pure publication creates no command intent.

Concurrency stays1 for these manual read packages. Adding the package allocates
only selected read samples/groups and the existing shared read-session budget;
omission leaves defaults unchanged. Combined settings add their own selected
ACTUAL/descriptor storage, not another reader/engine. Existing command budgets,
UI preferences/credits and requested-versus-reported distinctions remain separate.

`tests/test_version_readouts.py` exercises ordinary real package actions, both
include orders, raw entity-free access, exact hex, absence/errors/timeout and the
existing settings/command boundaries. Structured formatter tests do not generate
protocol inputs. Native/config checks are not supported-board/target ABI, device,
security or full-P7/P8 completion proof.
