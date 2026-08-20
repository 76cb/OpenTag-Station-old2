# Configuration and migrations

## Storage boundary

Application code will use one settings service; it will not address arbitrary
NVS keys. The persisted document has a schema version and logical categories:

- device identity and hardware revision;
- Wi-Fi networks and mDNS/time settings;
- Spoolman URL/auth and configurable identity field keys;
- FilaBridge URL/auth and selected printer ID;
- scale calibration and load-cell profile;
- toolhead enhancement profiles;
- display/user preferences;
- update channel/provider policy;
- identity-resolution cache.

Credentials use a separate protected namespace where practical. Get/export APIs
return only `configured: true`, never a secret value. Logs redact URLs with
embedded user information, authorization headers, passwords, tokens, and SSIDs
where appropriate.

## Schema baseline

The foundation defines schema 1 as the minimum and maximum readable version.
The Phase 5 scale implementation stores one central, fixed-size schema-1
calibration record with a magic value and CRC-32. It contains zero offset,
signed counts per gram, reference mass, and load-cell capacity. Invalid or
unknown-schema records are rejected. Phase 6 will migrate this into a complete
document plus checksum and retain unknown keys on read/write. Calibration stays
a first-class subtree, not an incidental preference.

## Migration rules

Each migration is a pure, host-tested `N -> N+1` transform. It is idempotent at
its declared target, preserves unrelated/unknown values, and commits atomically
through write-new/verify/swap. Migrations are additive whenever possible.

An OTA candidate must not destructively migrate the only readable copy before
firmware validation. If a change cannot remain backward-readable, the updater
creates a pre-migration backup and records minimum/maximum schema compatibility
in the manifest. Rollback selects the matching configuration snapshot.

## Backup/import

Export produces versioned JSON with hardware/product metadata and excludes
credentials by default. Including credentials requires an explicit option and a
fresh local confirmation. Import validates size, schema range, value types, and
hardware compatibility before staging; it never partially applies a document.
