# Optional modulated fan speed (PDO 226)

Include `packages/modulated_fan_speed.yml` alongside the normal base/dashboard
package. It appends PDO 226 to existing requests and adds a selected receive entry
`{endpoint: 226, receive: wildcard, cache: true, expose: true}` plus a post-commit
`zehnder_comfoair_q.on_pdo` trigger that calls the stored-only `serve_pdo_sensor`
helper for one diagnostic entity; no default package includes it and it does not
add a raw `on_frame` binding or extend the physical `canbus` component. The
component's `canbus_id` selects the physical bus once.

PDO 226 is UINT16 / 2-byte little-endian on the wire. The optional host
diagnostic deliberately displays the exact received UINT16 wire value unchanged,
with `accuracy_decimals: 0` and no unit or conversion, rather than assuming a
physical speed or applying any device-side scaling. This raw diagnostic
presentation is application behavior, not a proven engineering unit; the field's
physical meaning and any device-side use of the value are not established here.
Feedback never changes the fan or sends control frames.

`make test` / the host startup suite check actual package merging, unsigned
wire values (0/300/65535 and boundary values), malformed frames, read-only
feedback and the existing startup/thermostat contracts.
