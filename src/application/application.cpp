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
  Serial.println("OpenTag Station Phase 1 board bring-up");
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
  const bool display_ready = display_.initialize();
  const auto idle_result = state_machine_.transition(ApplicationState::idle);
  const bool ui_task_started = display_ready && start_ui_task();
  if (!idle_result.ok() || !ui_task_started) {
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
      "heap=%lu min_heap=%lu psram=%lu free_psram=%lu storage=%s\n",
      static_cast<unsigned long>(status.free_heap_bytes),
      static_cast<unsigned long>(status.minimum_free_heap_bytes),
      static_cast<unsigned long>(status.psram_total_bytes),
      static_cast<unsigned long>(status.psram_free_bytes),
      storage_ready ? "ready" : "degraded");
}

void Application::loop() {
  const auto now_ms = millis();
  storage_.poll(now_ms);
  if (static_cast<std::uint32_t>(now_ms - last_serial_diagnostics_ms_) >= 30000U) {
    const auto status = diagnostics_.snapshot(now_ms);
    Serial.printf(
        "health uptime=%lus heap=%lu psram_free=%lu ui=%s crash_streak=%u\n",
        static_cast<unsigned long>(status.uptime_ms / 1000U),
        static_cast<unsigned long>(status.free_heap_bytes),
        static_cast<unsigned long>(status.psram_free_bytes),
        status.ui_task_running ? "running" : "stopped",
        status.crash_streak);
    last_serial_diagnostics_ms_ = now_ms;
  }
  delay(20);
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

}  // namespace opentag::application
