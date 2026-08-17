# OTA, rollback, and recovery

## Partition layout

The initial 16 MiB layout reserves:

| Partition | Size | Purpose |
|---|---:|---|
| NVS | 20 KiB | Persistent settings/calibration metadata |
| OTA data | 8 KiB | Boot selection and pending state |
| app0 | 5 MiB | Application slot A |
| app1 | 5 MiB | Application slot B |
| data | 5.8125 MiB | LittleFS-compatible web assets, backups, logs |
| coredump | 128 KiB | Crash diagnostics |

Offsets and exact sizes are in `partitions.csv` and must be frozen before the
first field release; changing a partition table is a special recovery update,
not a routine OTA.

## Provider-neutral manifest

GitHub Releases and browser upload feed the same validator. A versioned manifest
contains version/channel, hardware allow-list, configuration schema range,
minimum bootloader, image size and SHA-256, release notes URL, and tested
upstream revisions. Unknown fields are tolerated. Signing metadata is reserved;
unsigned development images must never be silently accepted on a stable channel.

## Installation flow

1. Fetch/upload manifest under bounded size and timeout limits.
2. Validate schema, channel, semantic version, hardware ID, and app-slot size.
3. Stream the image to the inactive OTA partition while hashing.
4. Reject incomplete length or SHA-256 mismatch.
5. Mark the inactive image pending and reboot.
6. Initialize storage, config, event system, display/UI, scale, and NFC platform.
7. Remain watchdog-stable for the health window.
8. Mark the image valid. Backend connectivity is reported separately and is not
   required for validity.

A crash loop, watchdog reset, invalid image, or failure of fundamental local
services before validation leaves the prior image eligible for automatic
rollback. A failed ST25R3916B tag scan is not by itself a reason to roll back;
an uninitializable enabled driver may be, based on the release's declared core
hardware policy.

## Configuration interaction

Configuration is not stored in an app partition. Additive migrations are staged
after boot and committed only when safe. Pre-migration snapshots are retained
until the new image is valid. Firmware diagnostics expose both running/pending
image and configuration schema.

## Recovery paths

- Local browser upload for normal recovery when Wi-Fi and web services start.
- USB/WebSerial flasher artifacts for first install and damaged data/network.
- Bootloader serial flashing for a fully non-booting unit.
- Configuration/calibration backup restore after explicit validation.

Recovery documentation and deliberately broken-image rollback tests are release
gates, not post-release tasks.
