# Spoolman adapter strategy

## Baseline

The current source baseline is
[Spoolman v0.26.1 at `6fd64f9`](https://github.com/Donkie/Spoolman/commit/6fd64f9ed441abeaad5e9c6831a0c7c3dacc2a23),
inspected 2026-08-17. Its REST API remains under `/api/v1`; runtime information
is exposed by `GET /api/v1/info` and health by `GET /api/v1/health`.

Initial adapter dependencies:

| Operation | Current endpoint |
|---|---|
| Runtime/version | `GET /api/v1/info` |
| Health | `GET /api/v1/health` |
| List/filter spools | `GET /api/v1/spool` |
| Retrieve spool | `GET /api/v1/spool/{id}` |
| Update explicit remaining weight | `PATCH /api/v1/spool/{id}` |
| Apply gross scale measurement | `PUT /api/v1/spool/{id}/measure` |
| Record incremental use | `PUT /api/v1/spool/{id}/use` |
| List locations | `GET /api/v1/location` |
| List/create field definitions | `GET/POST /api/v1/field/{entity_type}[/{key}]` |
| Observe spool changes | WebSocket on `/api/v1/spool` or `/api/v1/spool/{id}` |

These paths are implementation details of `SpoolmanAdapterV1`, not part of the
device's local API.

## Weight semantics

Spoolman exposes `initial_weight`, `spool_weight`, `used_weight`, derived
`remaining_weight`, and `remaining_length`. The `/measure` operation expects
**gross physical spool weight**. An explicit reconciliation may instead patch
`remaining_weight`. The adapter will select only a capability proven by a
runtime probe, perform one intentional write after stable measurement/user
policy, then retrieve the spool and verify the returned value within rounding
tolerance.

The device does not race FilaBridge's print-consumption updates. Before a write,
it re-fetches the spool and detects whether `used_weight` changed since the
comparison screen was generated. A concurrent change invalidates the proposed
write and requires a new reconciliation.

## Identity and extra fields

Current list filtering accepts spool custom fields as `extra.<key>`. Extra-field
values in entity responses are JSON-encoded strings. The user configures which
field keys represent OpenPrintTag instance UUID and NFC UID.

A critical current contract: setting `extra` in a spool patch replaces the
existing extra-field map. The adapter must therefore read, parse, merge the one
intended key, preserve every unrelated value, and write the complete map. It
must never silently create field definitions; recommended definitions are an
explicit user action using the field API.

## Parsing and capability behavior

Response bodies have strict byte/depth limits. Required fields are type-checked;
optional and unknown fields are ignored. An unfamiliar runtime version does not
disable working operations. Each probe records `available`, `unavailable`, or
`unexpected_contract`. Only the last becomes an `api_changed` diagnostic.

HTTP Basic authentication, if configured, is transport policy. Credentials are
stored/redacted by the settings service and never included in diagnostic bodies
or logs. TLS verification is not globally disabled.
