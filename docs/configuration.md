# Configuration and migrations

## Storage boundary

Application code uses `ConfigurationService`; it does not address arbitrary
NVS keys. The persisted `/configuration.json` document has a schema version and
logical categories:

- device identity and hardware revision;
- Wi-Fi credentials and reconnect settings;
- Spoolman URL/auth and configurable identity field keys;
- confirmed OpenPrintTag instance UUID/NFC UID to Spoolman ID mappings;
- FilaBridge URL/auth and selected printer ID;
- scale calibration and load-cell profile;
- toolhead enhancement profiles;
- display/user preferences;
- update channel/provider policy;
- first-run setup progress.

Each local toolhead profile stores backend ID, display name, nozzle diameter,
enabled state, nozzle material, maximum temperature, and operator notes.

Default export removes the Wi-Fi SSID/password, backend authentication tokens,
and custom CA certificates, replacing them with configured-state flags.
Credential-inclusive export is an explicit operation. Noncredential import
preserves the station's existing credentials rather than clearing or accepting
secrets from the input document.

## Schema baseline

Schema 3 is the current write format. Schema 1 is migrated to schema 2, then
schema 2 is migrated additively to schema 3 with the NFC UID field key and an
empty confirmed-identity mapping list. Unknown top-level and nested object
fields survive subsequent known-field edits and exports. Newer schemas, a
different hardware ID, invalid types/ranges, malformed JSON, and documents
above 16 KiB are rejected before the live configuration changes.

On the first central-configuration boot, the Phase 5 CRC-protected schema-1 NVS scale record
is imported into the document. New scale calibrations update the central
document and mirror the legacy record so an older firmware rollback retains a
usable calibration.

## Migration rules

Each migration is a host-tested `N -> N+1` transform. It is idempotent at its
declared target, preserves unrelated/unknown values, and commits through
write-new/readback-verify/backup/rename. If the primary document is unreadable
or invalid, initialization validates `/configuration.bak`, restores it through
the same transaction, and reports that backup recovery occurred. A failed
write never replaces the live in-memory settings.

An OTA candidate must not destructively migrate the only readable copy before
firmware validation. If a change cannot remain backward-readable, the updater
creates a pre-migration backup and records minimum/maximum schema compatibility
in the manifest. Rollback selects the matching configuration snapshot.

Confirmed identity mappings are bounded to 64 entries. A mapping requires a
positive Spoolman ID and an instance UUID, a 16-hex-character NFC UID, or both.
UUID comparison is case-insensitive, NFC UIDs are normalized uppercase, and an
identity already linked to another spool is rejected transactionally.

## Backup/import

Export produces versioned JSON with hardware/product metadata and excludes
credentials by default. Including credentials requires an explicit option and a
fresh local confirmation. Import validates size, schema range, value types, and
hardware compatibility before staging; it never partially applies a document.

## Runtime ownership

Initialization and migration occur during boot. Interactive UI saves use the
bounded configuration queue; its worker serializes flash writes and requests a
Wi-Fi reconfiguration only when hostname or Wi-Fi policy changes. The LVGL task
never writes flash. Scale calibration uses the same service from the scale
owner.

## First-run behavior

The on-device sequence is Welcome, Wi-Fi, Spoolman, FilaBridge, printer
selection, scale calibration, NFC status, and Ready. All steps remain navigable
when incomplete. Backend reachability is informational and does not gate the
ability to reach diagnostics or revisit setup.

Physical power-loss recovery, flash wear, and backup/restore still require
verification on the target board.
