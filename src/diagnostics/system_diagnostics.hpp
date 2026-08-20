#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

#include "hardware/display/wt32_display.hpp"
#include "network/wifi_service.hpp"
#include "platform/storage/storage_service.hpp"
#include "services/scale_service.hpp"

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
  bool scale_task_running{false};
  services::ScaleState scale_state{services::ScaleState::uninitialized};
  bool scale_adc_ready{false};
  bool scale_calibrated{false};
  bool scale_persistence_available{true};
  bool scale_weight_available{false};
  bool scale_stable{false};
  bool scale_negative{false};
  bool scale_overload{false};
  bool scale_creep_warning{false};
  std::int32_t scale_raw_counts{0};
  std::int32_t scale_filtered_counts{0};
  std::int32_t scale_gross_milligrams{0};
  std::int32_t scale_zero_offset_counts{0};
  std::int32_t scale_factor_millicounts_per_gram{0};
  bool network_task_running{false};
  network::WifiState wifi_state{network::WifiState::uninitialized};
  bool wifi_configured{false};
  bool wifi_connected{false};
  bool wifi_scan_running{false};
  bool mdns_ready{false};
  bool ntp_ready{false};
  std::string wifi_ssid;
  std::int32_t wifi_rssi_dbm{0};
  std::string ip_address;
  std::string gateway;
  std::string dns_server;
  std::uint32_t wifi_reconnect_attempts{0U};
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
  void set_scale_task_running(bool running) {
    scale_task_running_.store(running, std::memory_order_relaxed);
  }
  void set_scale_status(
      const services::ScaleStatus& status,
      const std::optional<services::ScaleCalibration>& calibration);
  void set_network_task_running(bool running) {
    network_task_running_.store(running, std::memory_order_relaxed);
  }
  void set_network_status(const network::WifiStatus& status);
  [[nodiscard]] static const char* current_reset_reason();

 private:
  const hardware::display::Wt32Display& display_;
  const platform::storage::StorageService& storage_;
  std::atomic_bool ui_task_running_{false};
  std::atomic_bool scale_task_running_{false};
  std::atomic<std::uint8_t> scale_state_{
      static_cast<std::uint8_t>(services::ScaleState::uninitialized)};
  std::atomic_bool scale_adc_ready_{false};
  std::atomic_bool scale_calibrated_{false};
  std::atomic_bool scale_persistence_available_{true};
  std::atomic_bool scale_weight_available_{false};
  std::atomic_bool scale_stable_{false};
  std::atomic_bool scale_negative_{false};
  std::atomic_bool scale_overload_{false};
  std::atomic_bool scale_creep_warning_{false};
  std::atomic<std::int32_t> scale_raw_counts_{0};
  std::atomic<std::int32_t> scale_filtered_counts_{0};
  std::atomic<std::int32_t> scale_gross_milligrams_{0};
  std::atomic<std::int32_t> scale_zero_offset_counts_{0};
  std::atomic<std::int32_t> scale_factor_millicounts_per_gram_{0};
  std::atomic_bool network_task_running_{false};
  mutable std::mutex network_mutex_;
  network::WifiStatus network_status_;
};

}  // namespace opentag::diagnostics
