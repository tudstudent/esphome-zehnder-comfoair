# Optional modulated fan speed (PDO 226)

`packages/modulated_fan_speed.yml` is opt-in and disabled by default: no base or
dashboard package includes it. Add it alongside the normal base/dashboard
package (or include it in a device YAML that already uses the base package),
for example:

```yaml
packages:
  yoziru.esphome-zehnder-comfoair:
    url: https://github.com/yoziru/esphome-zehnder-comfoair.git
    ref: ${zehnder_comfoair_ref}
    files: [zehnder-comfoair-q-m5stack-atoms3.dashboard.yml]
  yoziru.esphome-zehnder-comfoair.modulated_fan_speed:
    url: https://github.com/yoziru/esphome-zehnder-comfoair.git
    ref: ${zehnder_comfoair_ref}
    files: [packages/modulated_fan_speed.yml]
```

It appends PDO 226 to existing requests and adds a selected receive entry
`{endpoint: 226, receive: wildcard, cache: true, expose: true}` plus a post-commit
`zehnder_comfoair_q.on_pdo` trigger that calls the stored-only `serve_pdo_sensor`
helper for one diagnostic entity; it does not add a raw `on_frame` binding or
extend the physical `canbus` component. The component's `canbus_id` selects the
physical bus once.

PDO 226 is UINT16 / 2-byte little-endian on the wire. The device firmware
applies x100 scaling when producing this TPDO (using its round/truncate
behavior) and applies /100 scaling when consuming it as an RPDO to produce a
float. The optional host diagnostic deliberately displays the exact received
raw UINT16 wire value unchanged, with `accuracy_decimals: 0` and no unit or
conversion: it does not emulate or undo the device-side scaling and does not
assume a physical unit or speed. This raw diagnostic presentation is
application behavior; the field's physical meaning is not established here.
Feedback never changes the fan or sends control frames.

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
esphome config tests/firmware/modulated_fan_speed.yml
```

The fixture combines the m5stack-atoms3 base with this optional package.
`make validate-config TARGET=<yaml>` is a Makefile wrapper for the same check;
the direct `esphome config` commands are authoritative.

`make test` / the host startup suite check actual package merging, unsigned
wire values (0/300/65535 and boundary values), malformed frames, read-only
feedback and the existing startup/thermostat contracts.
