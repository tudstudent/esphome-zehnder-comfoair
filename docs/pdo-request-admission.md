# PDO request admission

Active PDO requests are a separate contract from passive receive and from RPDO
data writes. A row being registered, typed, receivable or present in a HA package
does not establish an RTR solicitation operation. The request path uses the same
180-row PDO catalogue as receive selection and fails closed for every row without
an independently established operation fact.

## Checked request contract

A solicitation request is admitted only when all of these hold:

- the endpoint is a strict integer in the accepted `0..0x3FFF` range and the
  14 endpoint bits keep CAN bit 28 clear;
- the local node is in the established `1..0x3F` range; node 0 is not an
  admitted request node;
- the endpoint has a known catalogue row;
- the row is registered;
- the row has a TPDO receive role (`tpdo` or the receive side of `both`);
- the declared type and registered width are consistent;
- no unresolved automatic availability condition applies;
- the row carries the explicit established `rtr_actual` operation.

The resulting extended RTR identifier uses group 1:
`(endpoint << 14) | (1 << 6) | local_node`. The request carries no data payload.
An accepted status is admission to the shared transport; it is not a device
acknowledgement, response proof or physical-availability claim.

## Established operations and limits

The established operations are the already accepted production polling
contracts: the 44 default request IDs and optional 226/230. They are recorded in
`pdo_definitions.json` as `"request_operation": "rtr_actual"`. Their evidence is
the existing reviewed package polling configuration, not a new firmware finding.

All other known rows keep their receive/input definitions and have no request
operation. In particular:

- 1281-1288 and 1297-1304 are 16 high TPDO passive raw-receive contracts. Their
  registration, direction and declared width do not grant RTR solicitation.
- 1024-1031 are RPDO input-only rows and are not receive/solicitation grants.
- 1056 and 1124-1127 are unregistered rows with no defined operation.
- 1304 retains a historical one-byte observation as qualified unit-specific
  evidence. It is not a blanket high-ID permission and does not establish
  physical availability for the other high rows.

No 0x7FF narrowing, reserved-bit invention, type inference, alternative type or
universal high-channel availability claim is introduced.

## Runtime and configuration behavior

`schema` validation compiles the complete ordered `request_ids` list before the
runtime component is configured. The generated C++ installs the full catalogue
projection, sets the local node, and consumes the checked list result; a failure
marks the component failed rather than silently dropping an entry.

`set_request_ids` validates the whole list before changing anything. A successful
same-list call is a no-op: it preserves an active index and the one named delay
continuation. A different valid list cancels that continuation, closes the old
cycle without sending and installs the new list atomically; the next normal
update starts exactly one fresh cycle. An invalid list leaves the old list,
index and timer intact. Clearing cancels the old continuation; restoring a list
does not transmit until a normal update. The order, duplicates and configured
timings are preserved, and there is no hidden queue, rollback or second timer.

`set_local_node_id` accepts only `1..0x3F`; a rejected runtime node leaves the
previous valid node untouched. The local-node and request-list setter results,
schema/codegen results and polling admission status are all consumed by real
callers. `request_pdo` returns the `PdoRequestStatus` admission result; no RTR
frame is sent unless it is `OK`. There is no raw packet API, unchecked
compatibility setter or parallel request path.

Empty `request_ids` remains valid and poll-only operation does not require any
`pdo_selection` entry. Conversely, passive receive works without request
permission. These axes remain independent.

## Remaining limits

Physical response, availability and OEM semantics beyond the accepted catalogue
and established operations are unproved. The request table is a build-time fact
projection, not a new firmware investigation. A later operation fact must be
added and reviewed in the catalogue before it can be requested.
