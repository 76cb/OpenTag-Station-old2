# Scale subsystem

## Hardware boundary

The NAU7802 is assigned to the WT32-SC01 Plus external I2C connector at address
`0x2A`, with SDA on GPIO 10 and SCL on GPIO 11. It uses ESP32 `Wire1`; the
built-in FT6336-compatible touch controller remains on its separate display bus.
Pins live only in the central board profile and are injected into the driver.

The bounded hardware sequence resets the converter, enables its digital and
analog power domains, checks power-ready and revision ID, selects the internal
3.0 V LDO, gain 128, and 10 samples/second, applies the documented ADC/PGA
settings, and runs internal AFE calibration. Every I2C operation has a timeout,
and both startup and calibration waits have deadlines. A missing or disconnected
converter is reported and retried by the scale task without blocking LVGL.

The implementation was cross-checked against the pinned Adafruit NAU7802 1.0.8
register definitions. The station uses its own bounded adapter because the
upstream calibration polling loop does not provide the timeout contract required
by this appliance.

## Calibration and sampling

`ScaleService` separates raw ADC access from calibration and filtering policy.
The workflow is:

1. collect a complete stable raw-sample window with the platform empty;
2. tare/zero, which records the averaged raw offset;
3. place a known reference weight and wait for another stable window;
4. calibrate with the reference mass and load-cell capacity;
5. persist the signed counts-per-gram factor, zero offset, reference mass,
   capacity, and schema version.

A signed factor supports either load-cell orientation. The default processing
profile uses a 10-sample moving mean, a 2 g peak-to-peak stability threshold,
1.5 seconds of continuous stability, and a 1.5 second sample timeout. Those
values are centralized and configurable in `ScaleProcessingConfig`; final
production values require measurements on the assembled station.

The service reports negative readings beyond tolerance, configured load-cell
overload, raw 24-bit ADC saturation risk, disconnects, and stable-baseline
creep. Tare and reference calibration refuse incomplete or noisy windows.

## Persistence and rollback

The central storage service owns one `scaleCal` NVS record. It is a fixed-size,
schema-1 record with a magic value and CRC-32; malformed, incompatible, or
corrupt data is rejected rather than used. NVS is outside both OTA application
slots, so compatible firmware updates and rollbacks retain calibration.

Phase 6 will migrate this record into the complete versioned configuration
document and add export/import. Until that migration exists, the calibration
blob is still accessed only through the central storage interface—no scale code
addresses NVS directly.

## Weight policy

Gross scale weight, empty spool/container weight, and net filament remaining are
distinct values. Net is available only from a stable, finite, non-negative
physical result:

```text
net filament remaining = gross measured weight - empty spool/container weight
```

Empty weight resolves in this order: OpenPrintTag, spool-specific Spoolman data,
package/filament default, vendor default, then manual entry. The selected source
is retained with the value.

Reconciliation compares stable physical net weight with valid Spoolman and
OpenPrintTag values using separate normal and warning tolerances. Differences
above the warning threshold require explicit confirmation. Supported decisions
are update Spoolman, update OpenPrintTag, update both, or ignore; actual backend
writes arrive in their adapter phases and must verify after writing.

## Verification status

- Implemented: NAU7802 adapter, task isolation/retry, filtering, stability,
  tare, calibration, persistence, faults, diagnostics, weight-source priority,
  and three-band reconciliation policy.
- Compiled: complete WT32-SC01 Plus firmware with the pinned ESP32/Arduino
  toolchain.
- Unit-tested: calibration math, both load-cell orientations, moving/noisy
  samples, stable-duration gating, negative/overload paths, timeout recovery,
  store/ADC failures, creep, source priority, and reconciliation thresholds.
- Hardware-pending: converter detection, raw values, tare, multiple known
  weights, repeatability, final stability settings, overload behavior,
  power-cycle persistence, and interference testing on the actual assembly.
