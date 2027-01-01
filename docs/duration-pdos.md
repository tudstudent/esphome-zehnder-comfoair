# Next-change duration PDOs (81/82)

PDOs 81/82 are UINT32 / 4-byte unsigned little-endian values on the wire. Their
physical time unit and any device-side sentinel meaning are NOT established by
the firmware or the reference image. The `"seconds"`/duration labels,
`d`/`h`/`m`/`s` formatting, `n/a` output for `0xffffffff` (and negative direct
formatter inputs), and any "no scheduled change" reading are application
presentation/boundary conventions inherited from the original application, not
proven device sentinels or physical units.

The ESP host does not re-quantize received values: the selected pipeline stores
the exact received four-byte unsigned value and original bytes. Any precision
already lost before transmission cannot be restored from the received bytes;
pre-wire reconstruction is not an agreed feature. Arrival/bridge time is not
source freshness.

The configured application entities keep their deliberate presentation:
`next_fan_change_in_raw`/`next_bypass_change_in_raw` are ESPHome float sensors.
Both their pre-filter raw state (`get_raw_state()` included, which is the float
last passed to `publish_state()`) and their filtered state are approximate above
2^24; the filtered state is also throttled by 0.5 s. Only the component exact
raw store (`ZehnderComfoAirQ::get_raw_state(selector)` returning the stored
`PdoStateSample` with exact integer/bits/bytes) and the exact application text
entities retain the exact received value. The text entities
(`next_fan_change_in`/`next_bypass_change_in`) format the exact stored uint32
with `seconds_to_human_readable` (including `n/a` for `0xffffffff` and negative
direct inputs). Do not use the ESPHome float sensor's `get_raw_state()` as an
exact integer source for values above 2^24. The `n/a` mapping, `"seconds"`/
duration labels and `d`/`h`/`m`/`s` formatting are application presentation
conventions, not wire facts, proven device sentinels or physical units; the
store and original bytes remain exact regardless. Malformed lengths leave the
last stored sample and both entities unchanged.

The same qualification applies to other raw-scaled and boundary-labelled
bindings. For example, PDO 212 presents the received wire INT16 as an
application multiply by `0.1` with a `°C` label, and `-32768` is handled as an
ordinary boundary input. Its physical unit, target meaning and whether
`-32768` has any special device meaning are NOT proven: the `0.1` scaling,
`°C` label and boundary conventions are application-side presentation, not
device facts or proven device sentinels.

`make test` / the host startup suite prove exact bytes and uint32 storage in
the component store, the float32 precision boundary (for example 0x01000001 is
stored exactly as uint32 16777217 and four wire bytes; both the ESPHome float
sensor's pre-filter `get_raw_state()` and filtered state are 16777216, while
the exact application text formatter uses 16777217), the `0xffffffff`
presentation, malformed frames, result/expose gating and read-only feedback
across normal, ASan/UBSan and bounds modes.
