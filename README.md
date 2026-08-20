# OpenTag Station

OpenTag Station is a source-available, dedicated filament-management terminal for a
WT32-SC01 Plus, NAU7802 load-cell ADC, and **ST25R3916B** NFC reader. Its target
workflow is:

> Place spool → recognize OpenPrintTag → weigh → resolve in Spoolman → tap T1–T5
> → assign through FilaBridge → verify.

This is a clean implementation, not a SpoolmanScale fork. SpoolmanScale is used
only as a hardware-reference source for the shared physical platform. There is
no PN532 implementation or fallback.

## Project status

The repository contains the Phase 0 research baseline and implemented,
compiled software through Phase 8:

- pinned PlatformIO, ESP32, LVGL, display, scale, and JSON dependencies;
- A/B OTA partition layout;
- centralized WT32-SC01 Plus board profile;
- deliberately unassigned ST25R3916B pins and a compile-time wiring guard;
- normalized domain models and backend interfaces;
- a bounded application-event primitive;
- deterministic build metadata;
- a LovyanGFX ST7796 parallel display and FT6336-compatible touch driver using
  the centralized WT32-SC01 Plus profile;
- a dedicated LVGL owner task with PSRAM draw buffers and an internal-memory
  fallback, touch debounce/range checks, brightness, dim, sleep, and wake;
- NVS boot/crash tracking, one-time LittleFS provisioning, coredump partition
  detection, reset reason, uptime, heap, and PSRAM diagnostics;
- a hardware diagnostics screen and typed application/tag-presence state
  machines;
- a bounded Type 5 TLV, NDEF, and CBOR OpenPrintTag codec pinned to the current
  official fixture revision, including all defined main/auxiliary fields,
  validation, and byte-preserving consumed-weight updates;
- an NFC-V protocol boundary for UID normalization, single-tag enforcement,
  geometry, lock status, full-image reads, minimal block-diff plans, per-block
  presence checks, and exact readback verification;
- configurable ESP32 RFAL SPI/GPIO/IRQ/timer/mutex primitives plus a testable
  ST25R3916B bring-up/recovery sequence that keeps the RF field and frontend
  powered down after a failed step;
- a bounded NAU7802 driver on the second I2C controller, a dedicated retrying
  scale task, moving-average/stability/creep/overload processing, tare and
  signed reference calibration, and CRC-protected schema-versioned NVS
  persistence;
- strict gross/empty/net weight semantics, documented empty-weight source
  priority, and normal/warning/confirmation reconciliation bands;
- one schema-versioned configuration service with additive migration,
  unknown-field preservation, validated/redacted export and import, atomic
  LittleFS staging, backup recovery, and legacy scale-calibration migration;
- an eight-step on-device first-run flow that remains navigable while Wi-Fi or
  either backend is unavailable, with flash writes delegated to a bounded
  configuration worker rather than the LVGL owner;
- a dedicated Wi-Fi owner with asynchronous scan, stored credentials,
  bounded connection attempts, exponential reconnect, DHCP/RSSI/IP/DNS/mDNS/NTP
  diagnostics, plus bounded HTTP and CA-verified HTTPS transport;
- a bounded Spoolman adapter with health/runtime probes, explicit capability
  reporting, strict normalized responses, filter/list/get/create/location/field
  operations, guarded verified remaining-weight writes, and one-key custom-field
  updates that preserve unrelated metadata;
- deterministic spool identity resolution through configured instance UUID,
  confirmed cache, NFC UID, GTIN/package/material identity, and metadata, with
  explicit ambiguous/conflict results and persistent conflict-checked mappings;
- a bounded FilaBridge adapter against the revalidated `sargonas/filabridge`
  v1.2.2/current-main contract, with stable printer IDs, normalized live state,
  complete zero-based toolhead maps, version/capability guards, and map/unmap;
- a transaction service that revalidates live printer/toolhead state, blocks
  casual active-print changes, requires occupied-toolhead confirmation, performs
  one mutation, and only reports success after an exact mapping readback;
- a host-testable decoded-tag → stable-weight → deterministic Spoolman match →
  reconciliation → T1–T5 → verified assignment coordinator that retains local
  tag/scale data through backend outages and never queues offline assignments;
- a bounded backend owner task and a Prusa XL-oriented touchscreen workflow with
  live T1–T5 mappings, explicit replacement/advanced-print warnings, backend
  degradation, and local material/toolhead advisories;
- 97 native tests covering the domain foundation, official OpenPrintTag
  fixtures and malformed inputs, NFC-V safety, frontend recovery, and scale
  processing/fault behavior, configuration transactions/migrations/recovery,
  setup navigation, URL policy, reconnect backoff, Spoolman contracts, and
  deterministic identity resolution, FilaBridge contracts, assignment safety,
  material advisories, and the full host workflow.

The Phase 1–8 software sources and WT32 firmware image compile, and the host
tests pass.
Display, touch, backlight, storage, and PSRAM behavior still require execution
on the actual board, so Phase 1 is not hardware-verified. NFC cannot be connected
to a real frontend until the exact module/wiring and RFAL distribution gates are
resolved. Scale hardware behavior and physical calibration are not verified.
Wi-Fi and transport behavior still require physical/on-network validation.
The local browser UI/API and OTA installation are not yet implemented. Spoolman
and FilaBridge behavior still require validation against live pinned instances,
and the five-toolhead flow requires physical execution before release signoff.

## Responsibilities

| Component | Authority |
|---|---|
| Spoolman | Inventory, spool records, remaining database weight, locations |
| FilaBridge | Printer state, toolhead mappings, print monitoring, consumption |
| Scale | Gross physical weight at the time of weighing |
| OpenPrintTag | Portable identity, material/container metadata, portable usage data |
| OpenTag Station | Orchestration, safe reconciliation, interaction, diagnostics, OTA |

The UI and local `/api/v1` surface will call domain services. They will never
call Spoolman or FilaBridge HTTP endpoints directly.

## Hardware baseline

- WT32-SC01 Plus: ESP32-S3, 480 × 320 ST7796 display, FT6336U-compatible touch,
  16 MB flash, PSRAM.
- NAU7802 and YZC-133 beam load cell, initially 2 kg.
- ST25R3916B over SPI, using ST RFAL and NFC-V/ISO15693 first.

The ST25R3916B is the product's only reader architecture because it provides the
NFC-V capability, field diagnostics, interrupt-driven operation, and RFAL path
needed for OpenPrintTag and later protocol growth. PN532 hardware and software
are intentionally unsupported.

The exact ST25R3916B breakout/module is not yet identified. Its CS, IRQ, reset,
SPI, power, bus-selection, and antenna connections therefore remain a documented
[wiring checkpoint](docs/wiring.md). They must be resolved in the one board
profile before NFC can be enabled.

## Build

Prerequisites: Python 3.12 and Git.

```bash
python3 -m venv .venv
.venv/bin/python -m pip install --requirement requirements-dev.txt
.venv/bin/pio test --environment native
.venv/bin/pio run --environment wt32-sc01-plus
```

PlatformIO Core is pinned in `requirements-dev.txt`; all firmware libraries and
the ESP32 platform are pinned in `platformio.ini`. Release builders should set
`SOURCE_DATE_EPOCH`; otherwise the build date is derived from the Git commit
date, not the wall clock.

## First flash

Connect the WT32-SC01 Plus over USB, identify its serial port, and run:

```bash
.venv/bin/pio run --environment wt32-sc01-plus --target upload --upload-port PORT
.venv/bin/pio device monitor --baud 115200 --port PORT
```

The firmware boots to serial and the on-device first-run flow; diagnostics
remain reachable even when setup is incomplete. Use
the full display, brightness slider, and Sleep button to verify touch geometry,
backlight control, and wake behavior. Confirm NVS, LittleFS, coredump, heap,
PSRAM, and live scale state on screen and in the serial health line. Follow the
[scale validation procedure](docs/scale.md) before trusting weight values. Do
not enable the NFC build flag until the exact ST25R3916B module and wiring
checkpoint have been signed off.

## Firmware updates and recovery

The partition table reserves two 5 MiB application slots plus persistent NVS,
OTA metadata, data storage, and crash dumps. A future installer will write only
the inactive slot, verify hardware/size/SHA-256 from a manifest, boot it as
pending, and mark it valid only after core local health checks. Network backends
will not be required for validity. See [OTA architecture](docs/ota.md).

OTA installation is architecture-only in this milestone. Until the installer
exists, recovery uses the same USB/PlatformIO flash path as first installation.
The planned recovery ladder is local browser upload, USB/WebSerial artifacts,
then bootloader serial flashing; configuration and calibration remain outside
both application slots.

## Known limitations

- Phase 1 display, touch, backlight, PSRAM, persistence, and reset diagnostics
  are compiled but have not been exercised on physical hardware in this
  repository.
- ST RFAL is selected but not yet acquired, pinned, or vendored under ST's terms.
- The ST25R3916B module, antenna, and WT32 pin assignment remain unresolved.
- NFC-V and OpenPrintTag behavior is host-unit-tested but has not been exercised
  through RFAL or on a physical tag.
- Spoolman and FilaBridge contracts were source-inspected and host-fixture
  tested, not tested against running instances.
- The scale subsystem is compiled and host-tested but the NAU7802/load cell,
  calibration accuracy, repeatability, and persistence remain unverified on the
  physical station.
- Phase 6 configuration and networking compile and their platform-independent
  policy is host-tested, but Wi-Fi association, DHCP/DNS/mDNS/NTP, HTTP, and
  CA-verified HTTPS remain unverified on the physical station and target LAN.
- The Spoolman/FilaBridge adapters and the touchscreen orchestration are
  host-tested but not yet tested against live pinned servers or the physical
  five-toolhead station. The local browser UI/API and OTA installation remain
  incomplete.

## Documentation

- [Architecture](docs/architecture.md)
- [Hardware assumptions](docs/hardware.md)
- [Wiring checkpoint](docs/wiring.md)
- [OpenPrintTag strategy](docs/openprinttag.md)
- [Scale subsystem](docs/scale.md)
- [Spoolman adapter](docs/spoolman.md)
- [FilaBridge adapter](docs/filabridge.md)
- [Configuration and migrations](docs/configuration.md)
- [OTA and rollback](docs/ota.md)
- [Testing](docs/testing.md)
- [Upstream compatibility](docs/UPSTREAM_COMPATIBILITY.md)

## License

The project is distributed under the
[PolyForm Noncommercial License 1.0.0](LICENSE.md). It permits noncommercial
use and distribution but is not an OSI-approved open-source license. ST RFAL is
distributed separately under ST's terms and is not currently vendored.
