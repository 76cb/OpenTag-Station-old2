# Changelog

All notable changes will be documented here. The project follows Semantic
Versioning once releases begin.

## Unreleased

### Added

- Phase 0 upstream compatibility baseline.
- Layered firmware and repository architecture.
- Reproducible PlatformIO dependency pins and deterministic build metadata.
- A/B OTA partition table.
- Central WT32-SC01 Plus board profile with an unresolved ST25R3916B wiring guard.
- Normalized spool, printer, toolhead, weight, error, result, capability, and event types.
- Native unit-test foundation and firmware CI build.
- Phase 1 WT32-SC01 Plus ST7796 display, PWM backlight, and FT6336-compatible
  touch integration through LovyanGFX.
- Dedicated LVGL task with PSRAM-first draw buffers, internal fallback,
  brightness/dim/sleep/wake controls, and hardware diagnostics screen.
- NVS boot/crash-loop tracking, safe first-use LittleFS provisioning, coredump
  partition discovery, reset, uptime, heap, and PSRAM diagnostics.
- Typed application and debounced tag-presence state machines plus runtime task
  ownership/deadline contracts.

### Verified

- Nine native unit tests pass.
- WT32-SC01 Plus firmware compiles against the pinned dependency set.
- Physical Phase 1 hardware verification remains outstanding.
