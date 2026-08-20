#include "platform/storage/storage_service.hpp"

#include <LittleFS.h>
#include <esp_partition.h>

#include <cstddef>
#include <limits>
#include <mutex>

namespace opentag::platform::storage {
namespace {

constexpr char scale_calibration_key[] = "scaleCal";
constexpr std::uint32_t scale_calibration_magic = 0x5343414CU;  // SCAL

struct StoredScaleCalibration {
  std::uint32_t magic;
  std::uint32_t schema_version;
  std::int32_t zero_offset_counts;
  float reference_grams;
  double counts_per_gram;
  float load_cell_capacity_grams;
  std::uint32_t checksum;
};

static_assert(sizeof(StoredScaleCalibration) == 32U);
static_assert(offsetof(StoredScaleCalibration, checksum) == 28U);

std::uint32_t crc32(const void* data, std::size_t size) {
  auto crc = 0xFFFFFFFFU;
  const auto* bytes = static_cast<const std::uint8_t*>(data);
  for (std::size_t index = 0U; index < size; ++index) {
    crc ^= bytes[index];
    for (std::uint8_t bit = 0U; bit < 8U; ++bit) {
      crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
  }
  return ~crc;
}

core::Error storage_error(const char* message) {
  return {core::ErrorCategory::storage, message, false};
}

}  // namespace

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
  const std::lock_guard<std::mutex> lock(preferences_mutex_);
  preferences_.putBool("bootPending", false);
  preferences_.putUChar("crashStreak", 0U);
  boot_pending_ = false;
}

core::Result<std::optional<services::ScaleCalibration>>
StorageService::load_scale_calibration() {
  if (!status_.nvs_ready) {
    return core::Result<std::optional<services::ScaleCalibration>>::failure(
        storage_error("NVS is unavailable for scale calibration"));
  }
  const std::lock_guard<std::mutex> lock(preferences_mutex_);
  const auto stored_size = preferences_.getBytesLength(scale_calibration_key);
  if (stored_size == 0U) {
    return core::Result<std::optional<services::ScaleCalibration>>::success(std::nullopt);
  }
  if (stored_size != sizeof(StoredScaleCalibration)) {
    return core::Result<std::optional<services::ScaleCalibration>>::failure(
        storage_error("stored scale calibration has an invalid size"));
  }

  StoredScaleCalibration stored{};
  if (preferences_.getBytes(scale_calibration_key, &stored, sizeof(stored)) !=
      sizeof(stored)) {
    return core::Result<std::optional<services::ScaleCalibration>>::failure(
        storage_error("stored scale calibration could not be read"));
  }
  if (stored.magic != scale_calibration_magic ||
      stored.checksum != crc32(&stored, offsetof(StoredScaleCalibration, checksum))) {
    return core::Result<std::optional<services::ScaleCalibration>>::failure(
        storage_error("stored scale calibration failed integrity validation"));
  }

  services::ScaleCalibration calibration;
  calibration.schema_version = stored.schema_version;
  calibration.zero_offset_counts = stored.zero_offset_counts;
  calibration.counts_per_gram = stored.counts_per_gram;
  calibration.reference_grams = stored.reference_grams;
  calibration.load_cell_capacity_grams = stored.load_cell_capacity_grams;
  const auto valid = calibration.validate();
  if (!valid.ok()) {
    return core::Result<std::optional<services::ScaleCalibration>>::failure(
        storage_error("stored scale calibration is invalid"));
  }
  return core::Result<std::optional<services::ScaleCalibration>>::success(calibration);
}

core::Result<void> StorageService::save_scale_calibration(
    const services::ScaleCalibration& calibration) {
  const auto valid = calibration.validate();
  if (!valid.ok()) return core::Result<void>::failure(valid.error());
  if (!status_.nvs_ready) {
    return core::Result<void>::failure(
        storage_error("NVS is unavailable for scale calibration"));
  }

  StoredScaleCalibration stored{};
  stored.magic = scale_calibration_magic;
  stored.schema_version = calibration.schema_version;
  stored.zero_offset_counts = calibration.zero_offset_counts;
  stored.reference_grams = calibration.reference_grams;
  stored.counts_per_gram = calibration.counts_per_gram;
  stored.load_cell_capacity_grams = calibration.load_cell_capacity_grams;
  stored.checksum = crc32(&stored, offsetof(StoredScaleCalibration, checksum));

  const std::lock_guard<std::mutex> lock(preferences_mutex_);
  if (preferences_.putBytes(scale_calibration_key, &stored, sizeof(stored)) !=
      sizeof(stored)) {
    return core::Result<void>::failure(
        storage_error("scale calibration could not be persisted"));
  }
  return core::Result<void>::success();
}

}  // namespace opentag::platform::storage
