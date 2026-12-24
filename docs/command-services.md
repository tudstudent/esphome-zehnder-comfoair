# Explicit Property Commands

The optional `zehnder_comfoair_command` component owns requested, pending and
terminal command state. It references the same `zehnder_comfoair_rmi` owner as
the optional read component using `rmi_id`. There is one execution engine,
identifier allocator and RMI frame listener, not a second command transport.

The ordinary select package migrates Temperature Passive, Humidity Comfort and
Humidity Protection. Their On/Auto only/Off options send UINT8 2/1/0. The optional
temperature-profile-mode package sends Adaptive=0 and Fixed=1 without inversion;
this is independent of the Normal/Cool/Warm temperature-profile timer. The optional
filter-lifetime number sends UINT16 with a local integer budget of 0..65535. That
budget and the existing display unit are not a proven OEM domain, physical unit
or persistence guarantee. This filter operation remains request-only OBSERVE,
not a blanket promotion of other OBSERVE operations.

## Configuration

The shipped packages merge named selections. Without programs, their default
budget derives from one ordinary selected request. Fixed programs and the fan
producer add their actual child-credit/immediate-burst requirements. Include the command component in external component
lists. A standalone entity-free selection looks like:

```yaml
zehnder_comfoair_rmi:
  id: comfoair_rmi
  zehnder_id: comfoair
zehnder_comfoair_command:
  id: commands
  rmi_id: comfoair_rmi
  concurrency: 1
  outcome_capacity: 1
  properties:
    mode: {profile: comfoair, peer: 1, unit: 0x1d, subunit: 1, property: 8}
```

Configuration validates established typed domains; selection does not grant
unestablished conditions, text writes, timer actions or other procedures. The
build-time fact projection retains all 71 established writable-property rows,
independently of these five existing consumers. Runtime state is selected-only.
Read-only, command-only, combined and neither-client installations are supported.
An empty/disabled selection retains its component ID/API with concurrency and
outcome capacity zero and without a configured execution owner. An explicit idle
owner, an active client without its parent and excessive shared concurrency reject.
There is no silent concurrency clamp or spare default session pool.

## API And Outcomes

```cpp
auto result = id(commands).submit("mode", zehnder_comfoair_q::CommandValue::u8(1),
    zehnder_comfoair_q::ExplicitCommandIntent::user_action());
```

Check `result.accepted()` before changing requested displays. `submit_number`
checks finite, integer and local type bounds before conversion. Rejection returns
NoSelection, InvalidArgument, NotReady, Busy or NoCapacity without changing the
admitted requested snapshot. Capacity is reserved before transport effects.
There is no hidden queue, coalescing, retry, rollback or confirmation GET.

`copy_requested(key, snapshot)` returns the last admitted requested history and
pending/terminal phase. `copy_outcome(handle, snapshot)` copies a retained terminal
record, including its explicit `RmiOutcomeOrigin::REMOTE` or `LOCAL` provenance. `consume_outcome(handle, snapshot)` releases its bounded credit; custom
callers must consume their outcomes, either explicitly or through `on_outcome`.
The shipped select adapters and optional number package consume their own results.
`cancel(handle)` cancels local pending execution, not a change already made by the
device. Admission/start and terminal completion are distinct events.

An empty successful reply is ACKNOWLEDGED, never APPLIED. Server errors, timeout,
cancellation and transport failure after a transmission attempt do not prove that
the device stayed unchanged. `SERVER_ERROR` means an actual remote error reply;
`PROTOCOL_ERROR` means local executor validation failed. A local diagnosis and a
remote error can have the same numeric code (including 0x29); origin is supplied
explicitly by the producer and copied with raw error/source metadata. Neither
the command client nor serving code reparses CAN or infers origin from that code. Requested values never modify PDO, reported ACTUAL or
descriptor stores. Separately selected reported reads remain independent.

## Display And Restore Migration

The standard Select-derived command adapter replaces template-select optimistic
post-action publication: the SDK otherwise publishes/saves even when a command
submission rejects locally. The adapter preserves entity IDs, option order,
initial values and the same entity-preference index representation. It publishes
and saves only on accepted local submission, without waiting for ACK. Setup may
publish restored/default requested history but never submits a command. Telemetry
publication likewise creates no intent. Later server failure is a separate outcome,
not an invented compensating write or reported-state change. The number keeps
optimistic=false, restore=false and its existing initial requested display.

All property and timer unchecked root senders/helpers are retired. Custom C++
callers use typed `submit`, `submit_number`, `submit_timer` or the two fixed current
programs, explicit user/application intent and bounded result consumption. See
[timer commands](timer-commands.md) for wire identity, server-check obligations,
normal Auto/balance behavior, partial results and last-caller migration.
The Select configuration now uses `target_key` and an explicit binding kind;
property/timer/program targets are not inferred from numbers or widths. There is
no old-key alias. Existing property package identity/options/preferences and
request-only behavior are preserved.

## Normal Tests

`tests/test_outcome_origin.py` statically inspects each result producer and runs
pure structured outcome/phase units, including identical codes with explicit
LOCAL and REMOTE origins. It generates no protocol input or frame/feed sequences.
The common outcome adds origin metadata, so changed builds/layouts require fresh
exact-source validation rather than attributing older binaries to this revision.

`tests/test_command_configuration.py` checks the build-time fact projection and
selection budgets. `tests/test_commands.py` runs the focused normal native mock
features: all five actual package bindings in fresh processes, reported/PDO/
descriptor isolation, requested display/preferences/restore, read/command
composition and ordinary terminal outcomes. Run with the pinned Python 3.13 and
ESPHome environment inside a non-root offline sandbox with writable build/cache
paths; `make test-commands` selects the same driver. These checks are not a broad
protocol security audit, supported-board cross-build matrix or device validation.
