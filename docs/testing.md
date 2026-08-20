# Testing strategy

## Current checks

The native suite currently validates 97 host-only cases across twelve suites:

- zero-based backend to one-based human toolhead translation;
- stable-weight gating and discrepancy confirmation;
- explicit backend capabilities;
- bounded FIFO application events;
- valid and invalid typed application transitions;
- debounced stationary-tag suppression and removal/re-presentation;
- bounded queue/deadline contracts for UI, configuration, scale, NFC, network,
  backend, and OTA owners;
- unresolved NFC wiring remains disabled.
- the required ST25R3916B bring-up order, safe failure shutdown, and complete
  recovery without reboot;
- exact layout and field decoding of an official OpenPrintTag FFF fixture;
- byte preservation for an official unknown-field fixture during auxiliary
  consumed-weight modification;
- Type 5/NDEF/CBOR truncation, bounds, duplicate-key, nesting, and UTF-8-safe
  parsing behavior;
- NFC-V UID byte-order normalization, geometry, lock-map, and full-image reads;
- minimal full-block diff plans, locked-block refusal, per-write tag identity,
  multiple-tag refusal, and exact block readback verification.
- scale configuration validation, ADC/internal-calibration failures, tare and
  reference calibration math, positive/negative load-cell orientation, moving
  average and continuous stability gating, negative/overload states, disconnect
  recovery, persistence failures, and creep warnings;
- empty-spool source priority, invalid net-weight refusal, and distinct normal,
  warning, and confirmation-required reconciliation bands.
- configuration defaults, legacy calibration migration, additive schema
  migration, unknown-field preservation, transactional writes/imports,
  credential redaction, hardware/range validation, and corrupt-primary backup
  recovery;
- incomplete first-run navigation, exponential reconnect backoff, and strict
  HTTP URL parsing including credential, fragment, scheme, and port rejection.
- Spoolman health/version/capability negotiation, bounded normalized parsing,
  URL-encoded identity filters, explicit creation, locations/field definitions,
  concurrent-use protection, verified remaining-weight writes, and merge-safe
  one-key extra updates;
- deterministic instance UUID/cache/NFC UID/GTIN/package/material/metadata
  resolution, duplicate and ambiguous-match handling, UUID/UID normalization,
  plus schema-3 mapping migration, persistence, and conflict rejection.
- FilaBridge health/version guards, stable IDs, strict complete mapping shapes,
  current printer state, T1–T5 normalization, exact assignment/unassignment
  payloads, and non-retried conflict handling;
- occupied-toolhead, active-print, and unverified-printer-state safety policy,
  read-only unknown-version handling, disabled-profile enforcement,
  idempotence, exact post-write comparison, unassignment verification, and
  stale target rejection;
- abrasive/nozzle, temperature, diameter, flexible/support, and disabled-profile
  compatibility advisories;
- the decoded OpenPrintTag → stable scale → Spoolman resolution → reconciliation
  → five-toolhead discovery → exact verified assignment slice, including
  ambiguous identity and independent backend-outage behavior.

Run:

```bash
.venv/bin/pio test --environment native
.venv/bin/pio run --environment wt32-sc01-plus
```

The firmware build proves compilation of the display, touch, LVGL, storage,
diagnostics, OpenPrintTag, NFC-V, ST25R3916B service, NAU7802/scale task,
configuration/setup, Wi-Fi owner, HTTP(S) transport, both backend adapters,
identity resolver, backend worker, safe assignment transaction, workflow
coordinator, material advisories, and Prusa XL touchscreen paths. It does not
prove their physical behavior, or any RFAL/frontend, scale accuracy,
target-LAN/live-backend, or OTA behavior.

## Host unit tests

Any logic not requiring physical hardware belongs here: OpenPrintTag
TLV/NDEF/CBOR codec and fixtures, UUID derivation, identity resolution,
reconciliation, JSON parsers, capability detection, migrations, manifest and
SemVer parsing, tag-write planning, and toolhead normalization.

Fuzz/property tests target bounded parsers with malformed lengths, nesting,
unknown CBOR types/keys, non-canonical ordering, and truncated data.

## Backend contract tests

Host fixtures now exercise
version, list/get, identity filtering, merge-safe extra fields, locations,
explicit creation, remaining-weight update, and verification. Release CI must
also run a pinned live container. FilaBridge tests exercise
health/version, printer IDs, all toolhead entries, zero-based mapping, map,
status verification, unmap, conflicts, and printing state.

Two lanes are maintained:

- release compatibility: exact supported tags/images; failures block release;
- upstream tracking: scheduled current-main/current-release probes; failures
  open an incompatibility signal but never silently change production pins.

## Hardware-in-the-loop gates

### Board/display/touch

Flash the Phase 1 image and verify:

1. the 480 × 320 diagnostics screen renders with correct color and orientation;
2. touch reaches all four corners and the brightness slider tracks accurately;
3. brightness, automatic dim, Sleep, and a consumed first-touch wake operate;
4. the screen reports PSRAM buffers (or the deliberate internal fallback), NVS,
   LittleFS, and the coredump partition;
5. serial health output remains responsive for at least 30 minutes;
6. reset reason changes appropriately after software reset, watchdog test, and
   power cycle;
7. an interrupted boot increments crash streak, while 30 seconds of healthy
   uptime clears the persisted boot-pending marker;
8. a post-provisioning LittleFS mount failure does not format stored data.

### Scale

Verify raw ADC, internal calibration, zero/tare, multiple reference weights,
repeatability, creep/drift, stable detection, overload/negative handling,
power-cycle persistence, and export/import. Test both empty and representative
full spools without NFC field interference.

### ST25R3916B / NFC-V

1. Verify supply and clock electrically before RF.
2. Read the IC identity over SPI and exercise IRQ/reset recovery.
3. Initialize RFAL and field-on guard time.
4. Inventory a known NFC-V tag and normalize UID.
5. Read geometry, single/multiple blocks, and a full official tag.
6. Write an allowed auxiliary field, read affected blocks, decode, and verify.
7. Repeat after tag removal/replacement.

Fault cases: removal during read/write, two tags, unsupported tag, malformed
NDEF/CBOR, protected block, CRC/protocol error, timeout, field cycling, and
recovery without reboot.

### OTA

Verify valid A→B and B→A updates, wrong hardware, oversize, truncated download,
wrong digest, power loss during download, early candidate crash, crash loop,
configuration migration rollback, calibration persistence, and backend-offline
validation.

## V0.1 end-to-end acceptance

The product is not V0.1-complete until the physical station passes boot,
OpenPrintTag read, gross/tare/remaining display, deterministic Spoolman
resolution, live T1–T5 display, FilaBridge assignment plus re-read verification,
reboot persistence, OTA, and deliberate rollback tests from the project brief.
