# Optional airflow constraints (PDO 230)

`packages/airflow_constraints.yml` is opt-in and disabled by default: no base
or dashboard package includes it. Add it alongside the normal base/dashboard
package (or include it in a device YAML that already uses the base package),
for example:

```yaml
packages:
  yoziru.esphome-zehnder-comfoair:
    url: https://github.com/yoziru/esphome-zehnder-comfoair.git
    ref: ${zehnder_comfoair_ref}
    files: [zehnder-comfoair-q-m5stack-atoms3.dashboard.yml]
  yoziru.esphome-zehnder-comfoair.airflow_constraints:
    url: https://github.com/yoziru/esphome-zehnder-comfoair.git
    ref: ${zehnder_comfoair_ref}
    files: [packages/airflow_constraints.yml]
```

It appends PDO 230 to the existing requests and adds a selected receive entry
`{endpoint: 230, receive: wildcard, cache: true, expose: true}` plus a
post-commit `zehnder_comfoair_q.on_pdo` trigger that calls the stored-only
`serve_pdo_bitmask_text` helper. It does not add a raw `on_frame` binding and
does not extend or re-select the physical `canbus` component. Default firmware
is unchanged.

PDO 230 is an unsigned 64-bit / 8-byte bitset (little-endian) on the wire. The
exact received eight bytes / 64 bits are preserved without any float path. The
current device producer does not set bits 28..40, 43..44 or 55..63, but that is
not a receive validation rule: all 64 received bits are stored. All-zero is not
proven to be an unavailable sentinel, and human bit names or validity meanings
are not established by the wire contract.

The diagnostic text entity is **application presentation**, not a wire fact: it
shows the exact 64-bit raw hex prefix followed by the inherited aiocomfoconnect
v0.3.0 `calculate_airflow_constraints` label set (including CO2ZoneX1..8,
grouped aliases and explicit `Unknown(bit n)`). The current application view
treats bit 45 as a validity/availability gate (`unavailable` when clear, `None`
when set alone) and labels grouped reasons; this is a deliberate presentation
choice whose physical/validity meaning is unproven and must not be read as a
device contract. Malformed lengths leave the last state unchanged; feedback
never controls ventilation.

## Validation

After installing the pinned ESPHome version from `requirements.txt`, validate
your own YAML with:

```sh
esphome config <your-device.yaml>
```

To validate the checked-in opt-in fixture locally, copy `secrets.yaml.example`
to `tests/firmware/secrets.yaml` (fixture-only mock secrets, matching CI) and
run:

```sh
esphome config tests/firmware/airflow_constraints.yml
```

The fixture combines the m5stack-atoms3 base with this optional package.
`make validate-config TARGET=<yaml>` is a Makefile wrapper for the same check;
the direct `esphome config` commands are authoritative.

The host startup suite checks actual package/request merging and CAN-to-text
fixtures for all-zero, bit-45/-46 patterns, grouped reasons, CO2ZoneX8 and bit
63, plus malformed retention, wide-float refusal and no TX. Hardware/meaning
claims beyond exact raw bits and this explicit presentation are not made.
