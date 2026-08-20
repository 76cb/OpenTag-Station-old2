#pragma once

#include <atomic>
#include <cstdint>

#include "hardware/display/wt32_display.hpp"
#include "platform/storage/storage_service.hpp"

namespace opentag::diagnostics {

struct SystemSnapshot {
  const char* reset_reason{"unknown"};
  std::uint32_t uptime_ms{0};
  std::uint32_t free_heap_bytes{0};
  std::uint32_t minimum_free_heap_bytes{0};
  std::uint32_t psram_total_bytes{0};
  std::uint32_t psram_free_bytes{0};
  std::uint32_t boot_count{0};
  std::uint8_t crash_streak{0};
  bool display_ready{false};
  bool touch_configured{false};
  bool nvs_ready{false};
  bool filesystem_ready{false};
  bool coredump_partition_present{false};
  bool ui_task_running{false};
};

class SystemDiagnostics {
 public:
  SystemDiagnostics(
      const hardware::display::Wt32Display& display,
      const platform::storage::StorageService& storage)
      : display_(display), storage_(storage) {}

  [[nodiscard]] SystemSnapshot snapshot(std::uint32_t now_ms) const;
  void set_ui_task_running(bool running) {
    ui_task_running_.store(running, std::memory_order_relaxed);
  }
  [[nodiscard]] static const char* current_reset_reason();

 private:
  const hardware::display::Wt32Display& display_;
  const platform::storage::StorageService& storage_;
  std::atomic_bool ui_task_running_{false};
};

}  // namespace opentag::diagnostics
