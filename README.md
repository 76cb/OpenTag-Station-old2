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

The repository contains the Phase 0 research baseline and the compiled Phase 1
board bring-up:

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
- native tests for workflow transitions, stationary-tag suppression, task
  contracts, toolhead numbering, capabilities, events, and weight safety.

The Phase 1 sources and WT32 firmware image compile, and the host tests pass.
Display, touch, backlight, storage, and PSRAM behavior still require execution
on the actual board, so Phase 1 is not hardware-verified. Scale, NFC, networking,
backend adapters, the production UI/web UI, and OTA installation are not yet
implemented.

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

The firmware boots to serial and an on-device hardware diagnostics screen. Use
the full display, brightness slider, and Sleep button to verify touch geometry,
backlight control, and wake behavior. Confirm NVS, LittleFS, coredump, heap, and
PSRAM status on screen and in the serial health line. Do not enable the NFC build
flag until the exact ST25R3916B module and wiring checkpoint have been signed
off.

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
- Spoolman and FilaBridge contracts were source-inspected, not tested against
  running instances.
- Scale, NFC, networking, backend adapters, production touchscreen/web UI, and
  OTA installation remain planned boundaries rather than completed features.

## Documentation

- [Architecture](docs/architecture.md)
- [Hardware assumptions](docs/hardware.md)
- [Wiring checkpoint](docs/wiring.md)
- [OpenPrintTag strategy](docs/openprinttag.md)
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
