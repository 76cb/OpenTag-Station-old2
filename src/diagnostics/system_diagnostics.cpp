#include "diagnostics/system_diagnostics.hpp"

#include <Arduino.h>
#include <esp_system.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace opentag::diagnostics {
namespace {

std::int32_t bounded_int32(double value) {
  const auto bounded = std::clamp(
      value,
      static_cast<double>(std::numeric_limits<std::int32_t>::min()),
      static_cast<double>(std::numeric_limits<std::int32_t>::max()));
  return static_cast<std::int32_t>(std::llround(bounded));
}

}  // namespace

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
  result.scale_task_running = scale_task_running_.load(std::memory_order_relaxed);
  result.scale_state = static_cast<services::ScaleState>(
      scale_state_.load(std::memory_order_relaxed));
  result.scale_adc_ready = scale_adc_ready_.load(std::memory_order_relaxed);
  result.scale_calibrated = scale_calibrated_.load(std::memory_order_relaxed);
  result.scale_persistence_available =
      scale_persistence_available_.load(std::memory_order_relaxed);
  result.scale_weight_available =
      scale_weight_available_.load(std::memory_order_relaxed);
  result.scale_stable = scale_stable_.load(std::memory_order_relaxed);
  result.scale_negative = scale_negative_.load(std::memory_order_relaxed);
  result.scale_overload = scale_overload_.load(std::memory_order_relaxed);
  result.scale_creep_warning = scale_creep_warning_.load(std::memory_order_relaxed);
  result.scale_raw_counts = scale_raw_counts_.load(std::memory_order_relaxed);
  result.scale_filtered_counts = scale_filtered_counts_.load(std::memory_order_relaxed);
  result.scale_gross_milligrams =
      scale_gross_milligrams_.load(std::memory_order_relaxed);
  result.scale_zero_offset_counts =
      scale_zero_offset_counts_.load(std::memory_order_relaxed);
  result.scale_factor_millicounts_per_gram =
      scale_factor_millicounts_per_gram_.load(std::memory_order_relaxed);
  result.network_task_running =
      network_task_running_.load(std::memory_order_relaxed);
  {
    const std::lock_guard<std::mutex> lock(network_mutex_);
    result.wifi_state = network_status_.state;
    result.wifi_configured = network_status_.configured;
    result.wifi_connected = network_status_.connected;
    result.wifi_scan_running = network_status_.scan_running;
    result.mdns_ready = network_status_.mdns_ready;
    result.ntp_ready = network_status_.ntp_ready;
    result.wifi_ssid = network_status_.ssid;
    result.wifi_rssi_dbm = network_status_.rssi_dbm;
    result.ip_address = network_status_.ip_address;
    result.gateway = network_status_.gateway;
    result.dns_server = network_status_.dns_server;
    result.wifi_reconnect_attempts = network_status_.reconnect_attempts;
  }
  return result;
}

void SystemDiagnostics::set_scale_status(
    const services::ScaleStatus& status,
    const std::optional<services::ScaleCalibration>& calibration) {
  scale_state_.store(static_cast<std::uint8_t>(status.state), std::memory_order_relaxed);
  scale_adc_ready_.store(status.adc_ready, std::memory_order_relaxed);
  scale_calibrated_.store(calibration.has_value(), std::memory_order_relaxed);
  scale_persistence_available_.store(
      status.persistence_available, std::memory_order_relaxed);
  scale_stable_.store(status.sample.stable, std::memory_order_relaxed);
  scale_negative_.store(status.sample.negative, std::memory_order_relaxed);
  scale_overload_.store(status.sample.overload, std::memory_order_relaxed);
  scale_creep_warning_.store(status.sample.creep_warning, std::memory_order_relaxed);
  scale_raw_counts_.store(status.sample.raw_counts, std::memory_order_relaxed);
  scale_filtered_counts_.store(
      bounded_int32(status.sample.filtered_raw_counts), std::memory_order_relaxed);

  const bool weight_available = status.sample.gross_grams.has_value();
  scale_weight_available_.store(weight_available, std::memory_order_relaxed);
  scale_gross_milligrams_.store(
      weight_available ? bounded_int32(*status.sample.gross_grams * 1000.0) : 0,
      std::memory_order_relaxed);
  scale_zero_offset_counts_.store(
      calibration.has_value() ? calibration->zero_offset_counts : 0,
      std::memory_order_relaxed);
  scale_factor_millicounts_per_gram_.store(
      calibration.has_value()
          ? bounded_int32(calibration->counts_per_gram * 1000.0)
          : 0,
      std::memory_order_relaxed);
}

void SystemDiagnostics::set_network_status(const network::WifiStatus& status) {
  const std::lock_guard<std::mutex> lock(network_mutex_);
  network_status_ = status;
}

}  // namespace opentag::diagnostics
