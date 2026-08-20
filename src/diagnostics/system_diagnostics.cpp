#include "diagnostics/system_diagnostics.hpp"

#include <Arduino.h>
#include <esp_system.h>

namespace opentag::diagnostics {

const char* SystemDiagnostics::current_reset_reason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt-watchdog";
    case ESP_RST_TASK_WDT: return "task-watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    case ESP_RST_UNKNOWN:
    default: return "unknown";
  }
}

SystemSnapshot SystemDiagnostics::snapshot(std::uint32_t now_ms) const {
  const auto& storage = storage_.status();
  SystemSnapshot result;
  result.reset_reason = current_reset_reason();
  result.uptime_ms = now_ms;
  result.free_heap_bytes = ESP.getFreeHeap();
  result.minimum_free_heap_bytes = ESP.getMinFreeHeap();
  result.psram_total_bytes = ESP.getPsramSize();
  result.psram_free_bytes = ESP.getFreePsram();
  result.boot_count = storage.boot_count;
  result.crash_streak = storage.crash_streak;
  result.display_ready = display_.initialized();
  result.touch_configured = display_.touch_configured();
  result.nvs_ready = storage.nvs_ready;
  result.filesystem_ready = storage.filesystem_ready;
  result.coredump_partition_present = storage.coredump_partition_present;
  result.ui_task_running = ui_task_running_.load(std::memory_order_relaxed);
  return result;
}

}  // namespace opentag::diagnostics
