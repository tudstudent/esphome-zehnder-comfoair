# Generic Listener Lifecycle

The existing PDO receiver and raw-frame automations use a single bounded CAN
listener registry. Code generation configures the exact count: one internal
receiver plus the configured raw-frame automation producers. This increment has
no read-client dependency, protocol resource pool, discovery state or new traffic.

`configure_frame_listeners(count)` reserves that producer budget and registers
the internal receiver before setup. Raw triggers register during construction.
`CanTransport::connect()` locks registration, including on an unbound transport.
Null, duplicate, over-budget and post-connect registrations return false without
changing the registry. Listener objects must outlive the transport. Configuration
failure is explicit; registration cannot grow the vector while it is dispatched.

The standard CAN connection, identifiers, payloads, flags, send return values,
existing PDO decoding/storage/serving and control payloads are unchanged. This is
an independently usable listener lifecycle increment on the accepted PDO source,
not an otherwise unused prerequisite for a future client.

Source/configuration and compile checks are distinct from runtime integration,
callback-lifetime, target-memory or independent acceptance evidence.
