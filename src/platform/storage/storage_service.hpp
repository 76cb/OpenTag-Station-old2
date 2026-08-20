#pragma once

#include <cstdint>

#include <Preferences.h>

namespace opentag::platform::storage {

struct StorageStatus {
  bool nvs_ready{false};
  bool filesystem_ready{false};
  bool coredump_partition_present{false};
  std::uint32_t boot_count{0};
  std::uint8_t crash_streak{0};
  std::uint64_t filesystem_total_bytes{0};
  std::uint64_t filesystem_used_bytes{0};
};

class StorageService {
 public:
  bool initialize(std::uint32_t now_ms);
  void poll(std::uint32_t now_ms);
  [[nodiscard]] const StorageStatus& status() const { return status_; }

 private:
  static constexpr std::uint32_t healthy_boot_after_ms = 30000U;

  void mark_boot_healthy();

  Preferences preferences_;
  StorageStatus status_;
  std::uint32_t boot_started_ms_{0};
  bool boot_pending_{false};
};

}  // namespace opentag::platform::storage
