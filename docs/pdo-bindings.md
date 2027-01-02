# Existing PDO bindings and application presentation

The default packages expose 44 existing PDO bindings. Two further bindings are
opt-in: PDO 226 (`packages/modulated_fan_speed.yml`) and PDO 230
(`packages/airflow_constraints.yml`). Together these are the 46 existing
bindings covered here.

All 46 use the shared selected-PDO receive path: one passive decode through the
shared representation contract, one exact commit to the shared raw store, and
optional stored-only serving from that committed sample. The wire type, width,
signedness and byte order come from the shared PDO declaration contract
(`components/zehnder_comfoair_q/pdo_definitions.json` and
`components/zehnder_comfoair_q/representation.h`). Entity names, units, enum
maps, scaling, rounding, filters, `n/a` text and bit labels are **application
presentation** configured in `packages/`. They are not proof of a physical unit,
enum meaning or bit meaning. Where the product contract does not establish a
physical meaning, the row below says so.

## Using, configuring and viewing the bindings

- **Default bindings:** the base and dashboard packages already include
  `packages/zehnder_comfoair_q.yml`, which includes `packages/pdo_selection.yml`
  (the 44 default receive selections) and `packages/pdo_serving.yml` (the stored
  serving switch), plus the entity packages. The normal Home Assistant entities
  are created by those packages.
- **Opt-in bindings:** include `packages/modulated_fan_speed.yml` for PDO 226
  and/or `packages/airflow_constraints.yml` for PDO 230 alongside the normal
  package. Each adds its own passive receive selection, stored-only serving
  callback and diagnostic entity. No default package enables either one.
- **Selections:** each `pdo_selection` entry selects an endpoint and receive scope
  (`none`, `wildcard` or `exact` node `0..63`) plus `cache`/`expose`. `expose`
  requires `cache`; receive-only selections allocate no stored slot. A selection
  never creates polling or transmits a frame. Passive selected reception is the
  sole PDO source path; the former `request_ids`/interval/delay scheduler and RTR
  sender are not accepted or present. Active RMI reporting reads are separate
  explicit `request(group)` calls of the opt-in `zehnder_comfoair_read` component
  and never start implicitly; see [selected RMI reads](selected-rmi-reads.md) and
  [selected PDO raw access](selected-pdo-raw-boundary.md) for the supported method
  and full selection/admission contract.
- **Raw access:** exact stored samples are readable without entities through
  `ZehnderComfoAirQ::get_raw_state(selector)` and the `on_pdo` post-commit
  callback. `selector` is `{endpoint, any_node, node, group}`; configured
  wildcard selections use `any_node = true` and `group = 0`, while the stored
  sample retains the actual source node and group. A captured example is in
  [raw-pdo-example.yaml](raw-pdo-example.yaml). Copy a sample before retaining it
  across callbacks or other receives; `get_raw_state()` is a borrowed slot
  pointer and `on_pdo` event snapshots are valid only during dispatch.
- **Origin and freshness:** every accepted sample records the exact payload
  bytes, decoded value, actual node/group/full CAN origin, bridge receipt time
  and a nonzero commit id. A rejected or malformed frame leaves the previous
  sample and metadata unchanged. Receipt time is bridge arrival time, not a
  device timestamp. The store has no built-in expiry; the caller decides whether
  a sample is stale. See [shared persistent source store](raw-state-store.md).
- **Exact versus presented:** the raw store keeps the exact integer/bits/bytes.
  ESPHome numeric entities are floats, may be filtered or scaled, and cannot
  represent every integer above 2^24 exactly. Text and raw-diagnostic outputs
  use the exact stored value where documented below. Filters and maps never
  change the stored sample.
- **Controls and feedback:** the shared selected-PDO receive/store path and its
  stored-only serving helpers are passive and never transmit CAN frames, and
  related controls listed below are explicit user actions in the existing
  packages. Feedback cannot manufacture control intent in those bindings:
  PDO 65 feedback only drives the fan/select presentation for the mapped
  `0..3` values, while legal unmapped raw bytes `4..255` stay exact raw/text
  presentation and do not change the fan or submit fan/select commands.
  **Configured application exception:** when the default `climate` package is
  enabled, the existing thermostat's `heat_action`/`cool_action`/guarded
  `idle_action` (see `packages/climate.yml`) select the temperature profile in
  response to PDO 274 telemetry (and mode changes), which sends outbound
  `set_temp_profile()` CAN commands. That is a legitimate explicitly
  configured P6/application control action consuming source access, distinct
  from passive PDO serving; P6/application controls own its preservation,
  migration and validation. This P4 documentation does not claim product-wide
  zero telemetry-triggered writes while that configured thermostat action
  remains enabled, and documenting it does not complete any future P6
  migration. See also [Operating Mode](operating-mode.md),
  [Returning to Auto](auto-mode.md),
  [Next-change duration PDOs](duration-pdos.md),
  [Optional modulated fan speed](modulated-fan-speed.md),
  [Optional airflow constraints](airflow-constraints.md),
  [Optional filter lifetime control](filter-lifetime.md) and
  [Optional temperature profile mode](temperature-profile-mode.md).

The default throttle/filter chain used by several sensor entities is
configurable with the existing `filter_time` (default `5s`),
`filter_send_every` (default `"1"`) and `filter_window_size` (default `"3"`)
substitutions. It is application smoothing only; the raw store remains exact.

## Reading the table

- **Wire value** is the declared type enforced by the shared decoder (unsigned
  or signed, width and little-endian order). `BOOL` is one byte: `00` is false
  and every non-zero byte is true, while the original wire octet stays in the
  raw store.
- **Application presentation** lists the configured entities and the deliberate
  scale, map, filter or derived state applied after the store commit.
- **Known limits** records honest unknowns and application limits. Device-side
  conditions (operating mode, stored configuration, device-side clamps or
  filters) are not emulated by this passive receive path; frames are admitted by
  frame class, endpoint/node scope and declared width only.

| PDO | Binding / entity (id) | Wire value | Application presentation | Known limits / notes |
| ---: | --- | --- | --- | --- |
| 16 | `away_indicator_raw` (internal sensor) → `away_indicator` (binary sensor) | `UINT8`, 1 byte | Raw sensor publishes the byte; `away_indicator` is true only when the raw value is `7`. `away_mode` switch state is updated from this presentation; explicit switch changes use the existing `set_away()` command. | No wire sentinel proven; physical meaning of codes (including `7`) is not established. No unit/filter. |
| 49 | `operating_mode` (text sensor), refined by PDO 56 | `UINT8`, 1 byte | Map: `1` Manual (limited), `2` PRESETRF, `3` PRESETANALOG, `4` PRESETRFANALOG, `5` Manual (permanent), `6` Boost, `7` Boost (RF), `8` Bathroom Switch, `11` Away, `255` Auto. Unmapped values pass through as text. With the application refinement, `1` is shown as Manual (permanent) while PDO 56 is `1`. Publishing `Auto` updates `auto_ventilation` switch state. | Map labels and physical timer meaning unverified; `255` is preserved raw. `1` is ambiguous without PDO 56. Related controls: `auto_ventilation`, `manual_mode_raw`, boost/manual/away controls. See [Operating Mode](operating-mode.md). |
| 54 | `supply_fan_mode` (text sensor) → `balance_mode` | `UINT8`, 1 byte | Map: `1` Supply Only, `255` Balanced; unmapped values pass through. The application updates `balance_mode` from Supply Only or from a Balanced pair with PDO 55; `balance_mode_select` writes via `set_balance_mode()`. | Map labels and physical timer meaning unverified. No filter. Related control: `balance_mode_select`. |
| 55 | `exhaust_fan_mode` (text sensor) → `balance_mode` | `UINT8`, 1 byte | Map: `1` Exhaust Only, `255` Balanced; unmapped values pass through. The application updates `balance_mode` from Exhaust Only or from a Balanced pair with PDO 54; `balance_mode_select` writes via `set_balance_mode()`. | Map labels and physical timer meaning unverified. No filter. Related control: `balance_mode_select`. |
| 56 | `manual_mode_raw` (internal sensor) | `UINT8`, 1 byte | Raw value; `1` is used as the manual-mode-active application convention and `255` as auto, and the raw value triggers re-evaluation of the PDO 49 presentation. | No wire sentinel proven; physical timer/enum meaning unverified. No unit/filter. Related: PDO 49 and manual/auto controls. |
| 65 | `fan_level_raw` (internal sensor) → `fan_level` (text sensor), `fan_level_select`, `comfoair_fan` | `UINT8`, 1 byte | Raw sensor publishes the exact byte. `fan_level` map: `0` Away, `1` Low, `2` Medium, `3` High; other values pass through as text. Only mapped `0..3` feedback drives the `comfoair_fan` state (0 off, 1/2/3 speed); legal unmapped bytes `4..255` are raw/text presentation only, do not change the fan, and must not reach `auto_ventilation` or `set_ventilation_level()`. `fan_level_select` publishes mapped text (unmapped text is rejected as an invalid option without state change) and explicit selection writes via `set_ventilation_level()`; mapped feedback updates fan/select without echoing a matching user change. | Raw byte unit and physical meaning unverified; the `0..3` mapping and fan/select feedback policy are application presentation. No filter. Related controls: `fan_level_select`, `comfoair_fan`, `auto_ventilation`. |
| 66 | `bypass_activation_mode` (text sensor) | `UINT8`, 1 byte | Map: `0` Auto, `1` Activated, `2` Deactivated; unmapped values pass through. | Map labels and physical meaning unverified; `0` is not proven to be a sentinel. No filter. Bypass buttons in `packages/button.yml` send explicit bypass commands; they do not consume this feedback. |
| 67 | `temperature_profile` (text sensor) → `temperature_profile_select` | `UINT8`, 1 byte | Map: `0` Normal, `1` Cool, `2` Warm; unmapped values pass through. `temperature_profile_select` publishes the mapped text and explicit selection writes via `set_temp_profile()`. The configured climate thermostat's `heat`/`idle`/`cool` actions also select Warm/Normal/Cool (a P6/application configured action, not passive serving; see Controls and feedback above). | Map labels and physical meaning unverified. No filter. `temperature_profile_mode` is a separate optional control. See [Optional temperature profile mode](temperature-profile-mode.md). |
| 81 | `next_fan_change_in_raw` (internal float sensor) + `next_fan_change_in` (text sensor) | `UINT32`, 4 bytes LE | Raw float sensor has `throttle: 0.5s`, and application presentation device class duration and unit `s`. The text sensor formats the exact stored uint32 with `seconds_to_human_readable` (`d/h/m/s`; negative or `0xffffffff` shown as `n/a`). | No physical time unit or device sentinel meaning is established: `s`, `d/h/m/s`, `n/a` and `0xffffffff` handling are application presentation/boundary conventions, not firmware facts. `0xffffffff` is stored as the exact uint32. Raw float presentation loses precision above 2^24; raw store/bytes and formatted text stay exact. Malformed frames change nothing. See [Next-change duration PDOs](duration-pdos.md). |
| 82 | `next_bypass_change_in_raw` (internal float sensor) + `next_bypass_change_in` (text sensor) | `UINT32`, 4 bytes LE | Raw float sensor has `throttle: 0.5s`, and application presentation device class duration and unit `s`. The text sensor formats the exact stored uint32 with `seconds_to_human_readable` (`d/h/m/s`; negative or `0xffffffff` shown as `n/a`). | No physical time unit or device sentinel meaning is established: `s`, `d/h/m/s`, `n/a` and `0xffffffff` handling are application presentation/boundary conventions, not firmware facts. `0xffffffff` is stored as the exact uint32. Raw float presentation loses precision above 2^24; raw store/bytes and formatted text stay exact. Malformed frames change nothing. See [Next-change duration PDOs](duration-pdos.md). |
| 117 | `exhaust_fan_duty` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, accuracy 0, measurement state class and the default throttle/window filters; no host scale conversion. | Physical unit/meaning unverified; `%` label and filters are presentation. Device-side producer conditions are not emulated. |
| 118 | `supply_fan_duty` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, accuracy 0, measurement state class and the default throttle/window filters; no host scale conversion. | Physical unit/meaning unverified; `%` label and filters are presentation. Device-side producer conditions are not emulated. |
| 119 | `exhaust_fan_flow` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `m³/h`, accuracy 0, measurement state class and the default throttle/window filters; no host scale conversion. | Unsigned on the wire. Physical scale, selector/config values and unit unverified; no host scale conversion is applied by this application. |
| 120 | `supply_fan_flow` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `m³/h`, accuracy 0, measurement state class and the default throttle/window filters; no host scale conversion. | Unsigned on the wire. Physical scale, selector/config values and unit unverified; no host scale conversion is applied by this application. |
| 121 | `exhaust_fan_speed` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `rpm`, accuracy 0, measurement state class; default throttle/window filters plus application `round(x/10)*10`. | `rpm` label and round-to-tens are application presentation, not verified wire conversion or unit. Physical meaning/unit and device-side conditional clamp/filter values unverified. |
| 122 | `supply_fan_speed` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `rpm`, accuracy 0, measurement state class; default throttle/window filters plus application `round(x/10)*10`. | `rpm` label and round-to-tens are application presentation, not verified wire conversion or unit. Physical meaning/unit and device-side conditional clamp/filter values unverified. |
| 128 | `power` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `W`, device class power, accuracy 0 and the default throttle/window filters; no host scale conversion. | `W` label and filters are presentation; physical meaning/unit unverified. |
| 129 | `energy_ytd` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `kWh`, device class energy, total-increasing state class, accuracy 0; no filters or host scale. | `kWh` label is presentation; physical meaning/unit unverified. |
| 130 | `energy_since_start` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `kWh`, device class energy, total-increasing state class, accuracy 0; no filters or host scale. | `kWh` label and source model meaning unverified. |
| 192 | `filter_replacement_remaining_days` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `days`, accuracy 0; no filters or host scale. | `days` label and physical field meaning unverified. Related control: optional [filter lifetime request](filter-lifetime.md) is a separate write-only request, not readback of this value. |
| 209 | `running_mean_outdoor_temp` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C` and physical field meaning unverified. |
| 210 | `heating_season_raw` (internal sensor) → `heating_season` (binary sensor) | `BOOL`, 1 byte | Raw sensor publishes canonical `1` for any non-zero wire byte (original byte kept in store); `heating_season` is true when raw is `1`. | `0x00` false / non-zero true is the shared BOOL rule. Physical label meaning unverified. No unit/filter. |
| 211 | `cooling_season_raw` (internal sensor) → `cooling_season` (binary sensor) | `BOOL`, 1 byte | Raw sensor publishes canonical `1` for any non-zero wire byte (original byte kept in store); `cooling_season` is true when raw is `1`. | `0x00` false / non-zero true is the shared BOOL rule. Physical label meaning and device-side source state are unverified. No unit/filter. |
| 212 | `profile_target_temp` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale, `°C` and the `-32768` boundary presentation are application conventions, not proven firmware facts; target meaning and device-side use are unverified. PDO 212 has a registered RPDO CN protocol entry, but no application consumer or target is currently established (not proof of absence). PDO 212's `bridge_roles`/`input_gate` metadata are review-only capability metadata and do not authorize input; current bindings keep PDO 212 read-only with no host input/control path. |
| 213 | `avoided_heating_actual` (sensor) | `UINT16`, 2 bytes LE | Displayed with `multiply: 0.001`, accuracy 3, unit `kW`, power device class, measurement state class and the default throttle/window filters. | `0.001` and `kW` are application presentation; physical unit/meaning unverified. The host does not apply any device-side directional scale. |
| 214 | `avoided_heating_ytd` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `kWh`, device class energy, total-increasing state class, accuracy 0; no filters or host scale. | `kWh` label and physical meaning/unit unverified. |
| 215 | `avoided_heating_total` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `kWh`, device class energy, total-increasing state class, accuracy 0; no filters or host scale. | `kWh` label and physical meaning/unit unverified; `0` is ordinary and not proven to be a sentinel. |
| 216 | `avoided_cooling_actual` (sensor) | `UINT16`, 2 bytes LE | Displayed with `multiply: 0.001`, accuracy 3, unit `kW`, power device class, measurement state class and the default throttle/window filters. | `0.001` and `kW` are application presentation; physical unit/meaning unverified. The host does not apply any device-side directional scale. |
| 217 | `avoided_cooling_ytd` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `kWh`, device class energy, total-increasing state class, accuracy 0; no filters or host scale. | `kWh` label and physical meaning/unit unverified. |
| 218 | `avoided_cooling_total` (sensor) | `UINT16`, 2 bytes LE | Displayed with unit `kWh`, device class energy, total-increasing state class, accuracy 0; no filters or host scale. | `kWh` label and physical meaning/unit unverified. |
| 220 | `pre_heater_temp_before` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C` and physical field meaning unverified. |
| 221 | `post_heater_temp_after` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C` and physical field meaning unverified. |
| 225 | `ventilation_mode` (text sensor) | `UINT8`, 1 byte | Map: `0` Disabled, `1` Active, `2` Overruling; unmapped values pass through. No filters or control linkage. | Labels and air-stream/physical meaning unverified; no wire sentinel proven. Read-only; device-side reverse-direction use is not modeled by this host. |
| 226 | `modulated_fan_speed` (optional diagnostic sensor) | `UINT16`, 2 bytes LE | Opt-in via `packages/modulated_fan_speed.yml`: selects/caches/exposes PDO 226 and serves the exact received value unchanged, accuracy 0, no unit/filter, entity category diagnostic. | Raw diagnostic presentation of the wire value only; physical unit/meaning unverified. Firmware TPDO applies x100 scaling with round/truncate and firmware RPDO applies /100; the host displays the raw wire UINT16 unchanged without emulating/undoing device-side scaling or assuming a physical unit. Not in the default package. PDO 226 feedback never controls the fan or sends commands. See [Optional modulated fan speed](modulated-fan-speed.md). |
| 227 | `bypass_state` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, accuracy 0 and measurement state class; no filters or host scale. | `%` label and physical meaning/unit unverified. Bypass buttons are explicit commands, not feedback-driven. |
| 230 | `airflow_constraints` (optional diagnostic text sensor) | `UINT64`, 8 bytes LE bitset | Opt-in via `packages/airflow_constraints.yml`: selects/caches/exposes PDO 230 and serves exact 64-bit hex `0x%016llx:` plus inherited application bit labels (`CO2ZoneX1..8`, grouped aliases, `Unknown(bit n)`). The application treats bit 45 as its availability view (`unavailable` when clear, `None` when set alone); all-zero is not a proven unavailable sentinel. | Exact 8 bytes/64 bits are preserved with no float path. Bit names/validity meanings unverified; bits 28..40, 43..44 and 55..63 are not known to be set by the producer but all received bits are stored and no receive filter is applied. Not in the default package. See [Optional airflow constraints](airflow-constraints.md). |
| 274 | `extract_air_temp` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale, `°C` and Extract Air label are application presentation; device-side config/condition values unverified. PDO 274 serving itself only publishes sensor state, but the configured climate thermostat consumes it for its existing P6/application profile actions (see Controls and feedback above). |
| 275 | `exhaust_air_temp` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C`, Exhaust Air label and device-side config/condition values unverified. |
| 276 | `outdoor_air_temp` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C`, Outdoor Air label and device-side config/condition values unverified. |
| 277 | `pre_heater_temp_after` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C`, Pre-heater After label and device-side config/condition values unverified. |
| 278 | `supply_air_temp` (sensor) | `INT16`, 2 bytes LE | Application `multiply: 0.1`, accuracy 1, unit `°C`, temperature device class and measurement state class; no other filter. | Raw/10 scale is application presentation; `°C`, Supply Air label and device-side config/condition values unverified. |
| 290 | `extract_air_humidity` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, humidity device class, accuracy 0, measurement state class; no filters or host scale conversion. | `%` label, physical unit/meaning and Extract Air air-stream identity unverified. |
| 291 | `exhaust_air_humidity` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, humidity device class, accuracy 0, measurement state class; no filters or host scale conversion. | `%` label, physical unit/meaning and Exhaust Air air-stream identity unverified. |
| 292 | `outdoor_air_humidity` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, humidity device class, accuracy 0, measurement state class; no filters or host scale conversion. | `%` label, physical unit/meaning and Outdoor Air air-stream identity unverified. The package itself notes the air-stream identity may depend on installed options. |
| 293 | `pre_heater_humidity_after` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, humidity device class, accuracy 0, measurement state class; no filters or host scale conversion. | `%` label, physical unit/meaning and Pre-heater After air-stream identity unverified; device-side producer conditions are not emulated. |
| 294 | `supply_air_humidity` (sensor) | `UINT8`, 1 byte | Displayed with unit `%`, humidity device class, accuracy 0, measurement state class; no filters or host scale conversion. | `%` label, physical unit/meaning and Supply Air air-stream identity unverified. |

## Known limits shared by all 46 bindings

- Passive receive does not emulate device-side operating modes, stored
  configuration, producer clamps, filters, selectors or scheduling. Device-side
  conditions affect what a physical unit may publish; they are not receive
  filters in this bridge.
- No physical unit, enum label, bit name or validity meaning is established
  merely because the application displays one. Raw access remains valid without
  resolving those unknowns.
- Only exact stored samples or exact text/bitmask output retain full integer
  precision; ESPHome float sensors can be lossy above 2^24, especially the
  duration raw sensors in PDO 81/82. The `serve_pdo_sensor` float guard rejects
  only UINT64/INT64 values outside the float-exact ±2^24 range; it does not make
  the UINT32 duration float presentation exact above 2^24.
- Application `n/a`, seconds/`d/h/m/s` formatting, `0xffffffff`, `-32768`, `0`,
  `°C`, `%`, `rpm`, `kW`, `kWh`, `days` labels, enum maps and bit labels are
  presentation/boundary conventions, not proven device sentinels, physical
  units or firmware meanings.
- Malformed, wrong-width or out-of-scope frames never republish the last
  sample. The passive receive bindings have no host PDO write/input path;
  explicit controls use the existing command methods only. The one configured
  telemetry-driven application command path in the default packages is the
  climate thermostat's PDO 274/mode profile action described above, owned by
  P6/application controls.
