#include "platform/storage/storage_service.hpp"

#include <LittleFS.h>
#include <esp_partition.h>

#include <cstddef>
#include <limits>
#include <mutex>
#include <string>

namespace opentag::platform::storage {
namespace {

constexpr char scale_calibration_key[] = "scaleCal";
constexpr std::uint32_t scale_calibration_magic = 0x5343414CU;  // SCAL
constexpr char configuration_path[] = "/configuration.json";
constexpr char configuration_staging_path[] = "/configuration.new";
constexpr char configuration_backup_path[] = "/configuration.bak";
constexpr std::size_t maximum_configuration_bytes = 16384U;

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

core::Result<std::optional<std::string>> read_document_file(const char* path) {
  if (!LittleFS.exists(path)) {
    return core::Result<std::optional<std::string>>::success(std::nullopt);
  }
  auto file = LittleFS.open(path, FILE_READ);
  if (!file || file.isDirectory() || file.size() == 0U ||
      file.size() > maximum_configuration_bytes) {
    if (file) file.close();
    return core::Result<std::optional<std::string>>::failure(
        storage_error("configuration file has an invalid size or type"));
  }
  std::string document(file.size(), '\0');
  const auto bytes_read = file.read(
      reinterpret_cast<std::uint8_t*>(&document[0]), document.size());
  file.close();
  if (bytes_read != document.size()) {
    return core::Result<std::optional<std::string>>::failure(
        storage_error("configuration file could not be read completely"));
  }
  return core::Result<std::optional<std::string>>::success(std::move(document));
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

core::Result<std::optional<std::string>>
StorageService::load_configuration_document() {
  if (!status_.filesystem_ready) {
    return core::Result<std::optional<std::string>>::failure(
        storage_error("LittleFS is unavailable for configuration"));
  }
  const std::lock_guard<std::mutex> lock(preferences_mutex_);
  return read_document_file(configuration_path);
}

core::Result<std::optional<std::string>>
StorageService::load_configuration_backup_document() {
  if (!status_.filesystem_ready) {
    return core::Result<std::optional<std::string>>::failure(
        storage_error("LittleFS is unavailable for configuration backup"));
  }
  const std::lock_guard<std::mutex> lock(preferences_mutex_);
  return read_document_file(configuration_backup_path);
}

core::Result<void> StorageService::save_configuration_document(
    const std::string& document) {
  if (!status_.filesystem_ready) {
    return core::Result<void>::failure(
        storage_error("LittleFS is unavailable for configuration"));
  }
  if (document.empty() || document.size() > maximum_configuration_bytes) {
    return core::Result<void>::failure(
        storage_error("configuration document size is invalid"));
  }

  const std::lock_guard<std::mutex> lock(preferences_mutex_);
  auto staging = LittleFS.open(configuration_staging_path, FILE_WRITE);
  if (!staging || staging.write(
          reinterpret_cast<const std::uint8_t*>(document.data()),
          document.size()) != document.size()) {
    if (staging) staging.close();
    return core::Result<void>::failure(
        storage_error("configuration staging write failed"));
  }
  staging.flush();
  staging.close();
  const auto verified = read_document_file(configuration_staging_path);
  if (!verified.ok() || !verified.value().has_value() ||
      *verified.value() != document) {
    return core::Result<void>::failure(
        storage_error("configuration staging verification failed"));
  }

  if (LittleFS.exists(configuration_backup_path) &&
      !LittleFS.remove(configuration_backup_path)) {
    return core::Result<void>::failure(
        storage_error("previous configuration backup could not be replaced"));
  }
  const bool had_primary = LittleFS.exists(configuration_path);
  if (had_primary &&
      !LittleFS.rename(configuration_path, configuration_backup_path)) {
    return core::Result<void>::failure(
        storage_error("configuration backup could not be created"));
  }
  if (!LittleFS.rename(configuration_staging_path, configuration_path)) {
    if (had_primary) {
      LittleFS.rename(configuration_backup_path, configuration_path);
    }
    return core::Result<void>::failure(
        storage_error("configuration commit failed"));
  }
  return core::Result<void>::success();
}

}  // namespace opentag::platform::storage
