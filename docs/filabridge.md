# FilaBridge adapter strategy

## Baseline

The correct integration target is the maintained
[`sargonas/filabridge`](https://github.com/sargonas/filabridge) repository. The
baseline is main commit
[`f35cde8`](https://github.com/sargonas/filabridge/commit/f35cde87505e7a617307527b8e8431dd2dc65f62)
from 2026-08-11. The latest tagged release found during research is v1.2.2; main
contains subsequent changes. Runtime version is available from `GET /healthz`.

Initial adapter dependencies:

| Operation | Current endpoint/shape |
|---|---|
| Health/version | `GET /healthz` → `status`, `version` |
| Printers | `GET /api/printers` → map keyed by printer ID |
| Live state/mappings | `GET /api/status` |
| Map/unmap | `POST /api/map_toolhead` |
| Live updates | `WS /ws/status` |

`GET /api/status` returns `printers`, `toolhead_mappings`, and a timestamp.
Printer status and mapping maps are keyed by the configured printer ID. Each
mapping includes `printer_name`, zero-based `toolhead_id`, `spool_id` (`0` means
empty), optional `mapped_at`, and `display_name`. The maintained implementation
returns entries for unmapped toolheads as well as mapped ones.

The current command body is:

```json
{
  "printer_name": "Prusa XL",
  "toolhead_id": 0,
  "spool_id": 147
}
```

Passing `spool_id: 0` unmaps. Current validation rejects unknown printers and
out-of-range/negative toolhead IDs and returns conflict when one spool is mapped
elsewhere.

## Normalization

The adapter joins `/api/printers` and `/api/status` so the domain stores all of:

```text
printer_id = stable FilaBridge configuration-map key
backend_id = zero-based toolhead_id
display_number = backend_id + 1, computed once in the adapter
display_name = T1..T5 for this product UI (backend custom name retained separately)
```

Application and UI code never perform ad-hoc `+1` conversions.

## Verified assignment workflow

1. Read `/api/printers` and `/api/status`; confirm the target printer/toolhead.
2. Check live print state. Warn or block normal remapping while printing.
3. If occupied, present the exact displaced spool and require replacement
   confirmation.
4. POST the mapping command with a request deadline.
5. Treat the HTTP result only as command acceptance.
6. Re-read `/api/status` with bounded retries/backoff.
7. Locate the response by printer ID and backend toolhead ID.
8. Confirm its `spool_id` exactly equals the requested Spoolman ID.
9. Publish `assignment_confirmed`; otherwise return a structured mismatch or
   availability error.

No offline assignment is queued for automatic future replay. FilaBridge remains
responsible for displaced-spool location rules and all print-consumption logic.

## Security and compatibility notes

FilaBridge documents no built-in authentication and is intended for a private
network. The device must make that risk visible and should support authenticated
reverse-proxy URLs without leaking credentials. Unknown versions remain usable
when capability probes succeed. Any changed path/shape is isolated to this
adapter and recorded as sanitized response metadata, never raw secrets.
