> Historical pre-P4 per-PDO decoding note; superseded by the shared
> selected-PDO pipeline.
> The old raw per-PDO CAN bindings described below were migrated to
> `pdo_selection` + stored-only `on_pdo` serving. Current wire types,
> application presentation, conditions and limits for the existing 46 PDO
> bindings are in [pdo-bindings.md](pdo-bindings.md), with details in
> [duration-pdos.md](duration-pdos.md),
> [selected-pdo-raw-boundary.md](selected-pdo-raw-boundary.md) and
> [raw-state-store.md](raw-state-store.md). Do not treat the PR-scoped status
> statements below as current behavior.

# Historical PDO decoding audit (aiocomfoconnect v0.3.0)

Historical context: the pre-migration per-PDO CAN bindings for UINT16 PDOs 119,
120 and 192 incorrectly requested signed decoding. Values above 32767 became
negative; 40000 independently reproduces the error. Other UINT16 bindings
(121/122, 128–130, 213–218) already decoded unsigned and remained covered as
sibling contracts. The current shared selected-PDO pipeline instead decodes
119/120/192 as unsigned UINT16 and serves them from the exact raw store as
recorded in the current documentation linked above.

At the time of this historical note, byte assembly was changed to explicit
little-endian order without unaligned, type-punned pointer reads. Signed INT16
temperatures retained negative values, empty and unsupported payload lengths
published nothing, and existing one-byte mode values/text mapping behavior was
unchanged. The current shared codec/store/serving owners replace that old
per-endpoint dispatch; see `docs/typed-decoder-foundation.md`,
`docs/selected-pdo-raw-boundary.md` and `docs/raw-state-store.md`.

The historical upstream uncertainty for PDO 212 (PDO docs UINT8 vs sensors.py
INT16) is superseded by the current shared contract: PDO 212 is INT16/2-byte
signed and is migrated through the shared selected-PDO pipeline. Its
application presentation and limits are recorded in
[pdo-bindings.md](pdo-bindings.md).

The historical deferral of PDO 81/82 duration handling is also superseded. The
component exact raw store preserves the received UINT32/four wire bytes and
result-gated stored-only duration serving feeds the configured application
entities; see [duration-pdos.md](duration-pdos.md),
[raw-state-store.md](raw-state-store.md) and
[selected-pdo-raw-boundary.md](selected-pdo-raw-boundary.md). The exact
store/text versus approximate ESPHome float presentation boundary and the
unknown physical time/sentinel meaning are recorded there.

Historically, this PR's tests exercised the then-production CAN dispatch and raw
numeric values before display filters, followed by startup/thermostat checks.
Current verification is the shared pure/host/startup suite described in
`tests/README.md`; this historical note defines no current runtime behavior,
entities or settings.
