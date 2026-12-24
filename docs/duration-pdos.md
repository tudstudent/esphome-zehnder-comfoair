# Next-change duration PDOs (81/82)

PDOs 81/82 are UINT32 / 4-byte unsigned little-endian values on the wire. Their
physical time unit and any human sentinel meaning are not established; the old
"seconds" and "no scheduled change" readings are inherited application
presentation, not proven physical facts.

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
exact integer source for values above 2^24. Those labels are presentation
choices, not wire facts. Malformed lengths leave the last stored sample and
both entities unchanged.

`make test` / the host startup suite prove exact bytes and uint32 storage in
the component store, the float32 precision boundary (for example 0x01000001 is
stored exactly as uint32 16777217 and four wire bytes; both the ESPHome float
sensor's pre-filter `get_raw_state()` and filtered state are 16777216, while
the exact application text formatter uses 16777217), the `0xffffffff`
presentation, malformed frames, result/expose gating and read-only feedback
across normal, ASan/UBSan and bounds modes.
