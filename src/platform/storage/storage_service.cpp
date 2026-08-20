#include "platform/storage/storage_service.hpp"

#include <LittleFS.h>
#include <esp_partition.h>

#include <limits>

namespace opentag::platform::storage {

bool StorageService::initialize(std::uint32_t now_ms) {
  boot_started_ms_ = now_ms;
  status_.nvs_ready = preferences_.begin("opentag", false);
  if (status_.nvs_ready) {
    const bool previous_boot_pending = preferences_.getBool("bootPending", false);
    const auto previous_crash_streak = preferences_.getUChar("crashStreak", 0U);
    status_.boot_count = preferences_.getULong("bootCount", 0U) + 1U;
    status_.crash_streak = previous_boot_pending
                               ? static_cast<std::uint8_t>(
                                     previous_crash_streak <
                                             std::numeric_limits<std::uint8_t>::max()
                                         ? previous_crash_streak + 1U
                                         : previous_crash_streak)
                               : 0U;
    preferences_.putULong("bootCount", status_.boot_count);
    preferences_.putUChar("crashStreak", status_.crash_streak);
    preferences_.putBool("bootPending", true);
    boot_pending_ = true;
  }

  status_.filesystem_ready = LittleFS.begin(false);
  const bool filesystem_was_provisioned =
      status_.nvs_ready && preferences_.getBool("fsProvisioned", false);
  if (!status_.filesystem_ready && status_.nvs_ready &&
      !filesystem_was_provisioned) {
    // A factory-blank partition needs one initial format. Once provisioned, a
    // mount failure is surfaced instead of silently destroying recoverable data.
    status_.filesystem_ready = LittleFS.begin(true);
    if (status_.filesystem_ready && status_.nvs_ready) {
      preferences_.putBool("fsProvisioned", true);
    }
  }
  if (status_.filesystem_ready) {
    status_.filesystem_total_bytes = LittleFS.totalBytes();
    status_.filesystem_used_bytes = LittleFS.usedBytes();
  }

  status_.coredump_partition_present =
      esp_partition_find_first(
          ESP_PARTITION_TYPE_DATA,
          ESP_PARTITION_SUBTYPE_DATA_COREDUMP,
          nullptr) != nullptr;
  return status_.nvs_ready && status_.filesystem_ready;
}

void StorageService::poll(std::uint32_t now_ms) {
  if (boot_pending_ &&
      static_cast<std::uint32_t>(now_ms - boot_started_ms_) >= healthy_boot_after_ms) {
    mark_boot_healthy();
  }
}

void StorageService::mark_boot_healthy() {
  if (!status_.nvs_ready || !boot_pending_) {
    return;
  }
  preferences_.putBool("bootPending", false);
  preferences_.putUChar("crashStreak", 0U);
  boot_pending_ = false;
}

}  // namespace opentag::platform::storage
