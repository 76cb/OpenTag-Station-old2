#include "application/application.hpp"

#include <Arduino.h>

#include "boards/wt32_sc01_plus_rev_a.hpp"
#include "diagnostics/build_info.hpp"
#include "hardware/nfc/st25r3916b/wiring_guard.hpp"

namespace opentag::application {

void Application::setup() {
  Serial.begin(115200);
  delay(150);

  const auto& build = diagnostics::build_info;
  Serial.println();
  Serial.println("OpenTag Station Phase 8 verified FilaBridge workflow");
  Serial.printf("version=%s git=%s build=%s\n", build.project_version, build.git_sha, build.build_date);
  Serial.printf(
      "board=%s platform=%s framework=%s config_schema=%d\n",
      boards::Wt32Sc01PlusRevA::id,
      build.esp32_platform,
      build.arduino_framework,
      build.config_schema);
  Serial.printf(
      "openprinttag=%s rfal=%s\n",
      build.openprinttag_revision,
      build.rfal_revision);

  if (!hardware::nfc::st25r3916b_wiring_complete) {
    Serial.println("NFC=disabled (ST25R3916B wiring checkpoint unresolved)");
  }

  const auto now_ms = millis();
  const bool storage_ready = storage_.initialize(now_ms);
  const bool configuration_ready = configuration_.initialize().ok();
  const auto configured = configuration_.snapshot();
  spoolman_.configure(configured.spoolman);
  filabridge_.configure(configured.filabridge);
  spool_resolver_.configure(configured.spoolman);
  const bool display_ready = display_.initialize();
  if (display_ready) display_.set_brightness(configured.device.brightness_percent);
  const auto idle_result = state_machine_.transition(ApplicationState::idle);
  const bool network_task_started = start_network_task();
  const bool configuration_task_started = configuration_worker_.start();
  const bool backend_task_started = backend_worker_.start();
  const bool ui_task_started = display_ready && configuration_task_started &&
      backend_task_started &&
      start_ui_task();
  const bool scale_task_started = start_scale_task();
  if (!idle_result.ok() || !ui_task_started || !scale_task_started ||
      !network_task_started || !configuration_task_started ||
      !backend_task_started) {
    if (idle_result.ok()) {
      state_machine_.transition(ApplicationState::error);
    }
  }

  const auto status = diagnostics_.snapshot(now_ms);
  Serial.printf(
      "reset=%s boot=%lu crash_streak=%u state=%s\n",
      status.reset_reason,
      static_cast<unsigned long>(status.boot_count),
      status.crash_streak,
      to_string(state_machine_.state()));
  Serial.printf(
      "display=%s touch=%s nvs=%s littlefs=%s coredump=%s ui_task=%s\n",
      display_ready ? "ready" : "ERROR",
      display_.touch_configured() ? "configured" : "ERROR",
      status.nvs_ready ? "ready" : "ERROR",
      status.filesystem_ready ? "ready" : "ERROR",
      status.coredump_partition_present ? "present" : "missing",
      ui_task_started ? "started" : "ERROR");
  Serial.printf(
      "heap=%lu min_heap=%lu psram=%lu free_psram=%lu storage=%s config=%s "
      "scale_task=%s network_task=%s config_task=%s backend_task=%s\n",
      static_cast<unsigned long>(status.free_heap_bytes),
      static_cast<unsigned long>(status.minimum_free_heap_bytes),
      static_cast<unsigned long>(status.psram_total_bytes),
      static_cast<unsigned long>(status.psram_free_bytes),
      storage_ready ? "ready" : "degraded",
      configuration_ready ? "ready" : "degraded",
      scale_task_started ? "started" : "ERROR",
      network_task_started ? "started" : "ERROR",
      configuration_task_started ? "started" : "ERROR",
      backend_task_started ? "started" : "ERROR");
}

void Application::loop() {
  const auto now_ms = millis();
  storage_.poll(now_ms);
  if (static_cast<std::uint32_t>(now_ms - last_serial_diagnostics_ms_) >= 30000U) {
    const auto status = diagnostics_.snapshot(now_ms);
    Serial.printf(
        "health uptime=%lus heap=%lu psram_free=%lu ui=%s scale=%s raw=%ld "
        "stable=%s wifi=%s rssi=%ld ntp=%s crash_streak=%u\n",
        static_cast<unsigned long>(status.uptime_ms / 1000U),
        static_cast<unsigned long>(status.free_heap_bytes),
        static_cast<unsigned long>(status.psram_free_bytes),
        status.ui_task_running ? "running" : "stopped",
        services::to_string(status.scale_state),
        static_cast<long>(status.scale_raw_counts),
        status.scale_stable ? "yes" : "no",
        network::to_string(status.wifi_state),
        static_cast<long>(status.wifi_rssi_dbm),
        status.ntp_ready ? "ready" : "pending",
        status.crash_streak);
    last_serial_diagnostics_ms_ = now_ms;
  }
  delay(20);
}

bool Application::start_scale_task() {
  constexpr std::uint32_t scale_stack_bytes = 6144U;
  constexpr UBaseType_t scale_priority = 1U;
  constexpr BaseType_t scale_core = 0;
  return xTaskCreatePinnedToCore(
             scale_task_entry,
             "opentag-scale",
             scale_stack_bytes,
             this,
             scale_priority,
             &scale_task_handle_,
             scale_core) == pdPASS;
}

bool Application::start_network_task() {
  constexpr std::uint32_t network_stack_bytes = 8192U;
  constexpr UBaseType_t network_priority = 1U;
  constexpr BaseType_t network_core = 0;
  return xTaskCreatePinnedToCore(
             network_task_entry,
             "opentag-network",
             network_stack_bytes,
             this,
             network_priority,
             &network_task_handle_,
             network_core) == pdPASS;
}

bool Application::start_ui_task() {
  constexpr std::uint32_t ui_stack_bytes = 12288U;
  constexpr UBaseType_t ui_priority = 2U;
  constexpr BaseType_t ui_core = 1;
  return xTaskCreatePinnedToCore(
             ui_task_entry,
             "opentag-ui",
             ui_stack_bytes,
             this,
             ui_priority,
             &ui_task_handle_,
             ui_core) == pdPASS;
}

void Application::ui_task_entry(void* context) {
  auto* application = static_cast<Application*>(context);
  if (!application->ui_.initialize()) {
    Serial.println("ui=ERROR (LVGL initialization or draw-buffer allocation failed)");
    application->diagnostics_.set_ui_task_running(false);
    application->ui_task_handle_ = nullptr;
    vTaskDelete(nullptr);
    return;
  }

  for (;;) {
    application->ui_.run_once(millis());
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void Application::scale_task_entry(void* context) {
  auto* application = static_cast<Application*>(context);
  constexpr std::uint32_t operation_timeout_ms = 1000U;
  constexpr std::uint32_t retry_interval_ms = 5000U;
  application->diagnostics_.set_scale_task_running(true);

  auto last_initialize_attempt_ms = millis();
  auto initialized = application->scale_.initialize(
      last_initialize_attempt_ms, operation_timeout_ms).ok();
  application->diagnostics_.set_scale_status(
      application->scale_.status(), application->scale_.calibration());

  for (;;) {
    const auto now_ms = millis();
    if (!initialized &&
        static_cast<std::uint32_t>(now_ms - last_initialize_attempt_ms) >=
            retry_interval_ms) {
      last_initialize_attempt_ms = now_ms;
      initialized = application->scale_.initialize(
          now_ms, operation_timeout_ms).ok();
    } else if (initialized) {
      const auto poll_result = application->scale_.poll(now_ms);
      (void)poll_result;
    }
    application->diagnostics_.set_scale_status(
        application->scale_.status(), application->scale_.calibration());
    vTaskDelay(pdMS_TO_TICKS(20U));
  }
}

void Application::network_task_entry(void* context) {
  auto* application = static_cast<Application*>(context);
  application->diagnostics_.set_network_task_running(true);
  const auto configured = application->configuration_.snapshot();
  const auto initialized = application->network_.initialize(
      configured.device, configured.wifi, millis());
  (void)initialized;
  application->diagnostics_.set_network_status(application->network_.status());
  for (;;) {
    application->network_.poll(millis());
    application->diagnostics_.set_network_status(application->network_.status());
    vTaskDelay(pdMS_TO_TICKS(100U));
  }
}

}  // namespace opentag::application
