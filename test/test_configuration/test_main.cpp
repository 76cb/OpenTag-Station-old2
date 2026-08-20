#include <unity.h>

#include <optional>
#include <string>

#include "config/configuration_service.hpp"
#include "core/error.hpp"
#include "core/result.hpp"
#include "services/first_run_setup.hpp"

namespace {

using opentag::config::Configuration;
using opentag::config::ConfigurationService;
using opentag::config::IConfigurationDocumentStore;
using opentag::core::ErrorCategory;
using opentag::core::Result;
using opentag::services::FirstRunSetup;
using opentag::services::IScaleCalibrationStore;
using opentag::services::ScaleCalibration;
using opentag::services::SetupStep;

class MemoryDocumentStore final : public IConfigurationDocumentStore {
 public:
  std::optional<std::string> document;
  std::optional<std::string> backup_document;
  bool load_fails{false};
  bool save_fails{false};
  std::size_t save_count{0U};

  Result<std::optional<std::string>> load_configuration_document() override {
    if (load_fails) {
      return Result<std::optional<std::string>>::failure(
          {ErrorCategory::storage, "document load failed", false});
    }
    return Result<std::optional<std::string>>::success(document);
  }

  Result<std::optional<std::string>>
  load_configuration_backup_document() override {
    if (load_fails) {
      return Result<std::optional<std::string>>::failure(
          {ErrorCategory::storage, "backup load failed", false});
    }
    return Result<std::optional<std::string>>::success(backup_document);
  }

  Result<void> save_configuration_document(const std::string& value) override {
    ++save_count;
    if (save_fails) {
      return Result<void>::failure(
          {ErrorCategory::storage, "document save failed", false});
    }
    document = value;
    return Result<void>::success();
  }
};

class LegacyScaleStore final : public IScaleCalibrationStore {
 public:
  std::optional<ScaleCalibration> calibration;
  bool load_fails{false};
  bool save_fails{false};
  std::size_t save_count{0U};

  Result<std::optional<ScaleCalibration>> load_scale_calibration() override {
    if (load_fails) {
      return Result<std::optional<ScaleCalibration>>::failure(
          {ErrorCategory::storage, "legacy load failed", false});
    }
    return Result<std::optional<ScaleCalibration>>::success(calibration);
  }

  Result<void> save_scale_calibration(const ScaleCalibration& value) override {
    ++save_count;
    if (save_fails) {
      return Result<void>::failure(
          {ErrorCategory::storage, "legacy save failed", false});
    }
    calibration = value;
    return Result<void>::success();
  }
};

ScaleCalibration valid_scale() {
  ScaleCalibration result;
  result.zero_offset_counts = 12345;
  result.counts_per_gram = -42.5;
  result.reference_grams = 500.0F;
  result.load_cell_capacity_grams = 2000.0F;
  return result;
}

const char* schema_one_document = R"json({
  "schema_version": 1,
  "hardware_id": "wt32-sc01-plus-rev-a",
  "device": {"hostname": "legacy-station"},
  "wifi": {},
  "spoolman": {},
  "filabridge": {},
  "reconciliation": {"normal_tolerance_grams": 7.0},
  "future_section": {"preserve_me": 42}
})json";

const char* schema_two_document = R"json({
  "schema_version": 2,
  "hardware_id": "wt32-sc01-plus-rev-a",
  "device": {},
  "wifi": {},
  "spoolman": {"identity_field":"legacy_uuid"},
  "filabridge": {},
  "toolheads": [],
  "reconciliation": {},
  "setup": {},
  "future_section": {"preserve_me": 43}
})json";

}  // namespace

void setUp() {}
void tearDown() {}

void test_missing_document_creates_current_schema_defaults() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  TEST_ASSERT_TRUE(service.status().initialized);
  TEST_ASSERT_TRUE(service.status().persistence_available);
  TEST_ASSERT_EQUAL_UINT32(Configuration::current_schema, service.snapshot().schema_version);
  TEST_ASSERT_EQUAL_STRING("opentag-station", service.snapshot().device.hostname.c_str());
  TEST_ASSERT_EQUAL_UINT(1U, documents.save_count);
  TEST_ASSERT_TRUE(documents.document.has_value());
}

void test_legacy_scale_calibration_is_migrated_and_mirrored() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  legacy.calibration = valid_scale();
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  TEST_ASSERT_TRUE(service.snapshot().scale_calibration.has_value());
  TEST_ASSERT_EQUAL_INT32(
      12345, service.snapshot().scale_calibration->zero_offset_counts);

  auto changed = valid_scale();
  changed.zero_offset_counts = 54321;
  TEST_ASSERT_TRUE(service.save_scale_calibration(changed).ok());
  TEST_ASSERT_EQUAL_UINT(1U, legacy.save_count);
  TEST_ASSERT_EQUAL_INT32(54321, legacy.calibration->zero_offset_counts);
  TEST_ASSERT_EQUAL_INT32(
      54321, service.load_scale_calibration().value()->zero_offset_counts);
}

void test_schema_one_migrates_additively_and_preserves_unknown_fields() {
  MemoryDocumentStore documents;
  documents.document = schema_one_document;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  TEST_ASSERT_TRUE(service.status().migrated);
  TEST_ASSERT_EQUAL_UINT32(1U, service.status().loaded_schema);
  TEST_ASSERT_EQUAL_UINT32(Configuration::current_schema, service.snapshot().schema_version);
  TEST_ASSERT_EQUAL_STRING("stable", service.snapshot().device.update_channel.c_str());
  TEST_ASSERT_FLOAT_WITHIN(
      0.01F, 20.0F, service.snapshot().reconciliation.warning_tolerance_grams);

  const auto exported = service.export_json(false);
  TEST_ASSERT_TRUE(exported.ok());
  TEST_ASSERT_NOT_EQUAL(
      std::string::npos, exported.value().find("future_section"));
  TEST_ASSERT_NOT_EQUAL(
      std::string::npos, exported.value().find("preserve_me"));
}

void test_schema_two_migrates_identity_defaults_and_preserves_unknown_fields() {
  MemoryDocumentStore documents;
  documents.document = schema_two_document;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);

  TEST_ASSERT_TRUE(service.initialize().ok());
  TEST_ASSERT_TRUE(service.status().migrated);
  TEST_ASSERT_EQUAL_UINT32(2U, service.status().loaded_schema);
  TEST_ASSERT_EQUAL_STRING("legacy_uuid", service.snapshot().spoolman.identity_field.c_str());
  TEST_ASSERT_EQUAL_STRING("nfc_uid", service.snapshot().spoolman.nfc_uid_field.c_str());
  TEST_ASSERT_EQUAL_UINT(0U, service.snapshot().spool_identity_mappings.size());
  const auto exported = service.export_json(false);
  TEST_ASSERT_TRUE(exported.ok());
  TEST_ASSERT_NOT_EQUAL(std::string::npos, exported.value().find("future_section"));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, exported.value().find("preserve_me"));
}

void test_corrupt_primary_recovers_valid_backup_transactionally() {
  MemoryDocumentStore documents;
  documents.document = "{corrupt";
  documents.backup_document = schema_one_document;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);

  TEST_ASSERT_TRUE(service.initialize().ok());
  TEST_ASSERT_TRUE(service.status().recovered_from_backup);
  TEST_ASSERT_TRUE(service.status().migrated);
  TEST_ASSERT_EQUAL_STRING(
      "legacy-station", service.snapshot().device.hostname.c_str());
  TEST_ASSERT_EQUAL_UINT(1U, documents.save_count);
  TEST_ASSERT_NOT_EQUAL(
      std::string::npos, documents.document->find("legacy-station"));
}

void test_invalid_import_is_transactional_and_wrong_hardware_is_rejected() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  const auto original = *documents.document;

  TEST_ASSERT_FALSE(service.import_json("{bad json", false).ok());
  TEST_ASSERT_EQUAL_STRING(original.c_str(), documents.document->c_str());

  std::string wrong_hardware = *documents.document;
  const auto position = wrong_hardware.find("wt32-sc01-plus-rev-a");
  TEST_ASSERT_NOT_EQUAL(std::string::npos, position);
  wrong_hardware.replace(position, 21U, "different-hardware");
  TEST_ASSERT_FALSE(service.import_json(wrong_hardware, true).ok());
  TEST_ASSERT_EQUAL_STRING(original.c_str(), documents.document->c_str());
}

void test_default_export_redacts_all_credentials_and_ssid() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  auto configured = service.snapshot();
  configured.wifi.ssid = "private-network";
  configured.wifi.password = "wifi-secret";
  configured.spoolman.authentication_token = "spoolman-secret";
  configured.spoolman.ca_certificate_pem = "private-ca";
  configured.filabridge.authentication_token = "filabridge-secret";
  configured.filabridge.ca_certificate_pem = "private-filabridge-ca";
  TEST_ASSERT_TRUE(service.replace(configured).ok());

  const auto redacted = service.export_json(false);
  TEST_ASSERT_TRUE(redacted.ok());
  TEST_ASSERT_EQUAL(std::string::npos, redacted.value().find("private-network"));
  TEST_ASSERT_EQUAL(std::string::npos, redacted.value().find("wifi-secret"));
  TEST_ASSERT_EQUAL(std::string::npos, redacted.value().find("spoolman-secret"));
  TEST_ASSERT_EQUAL(std::string::npos, redacted.value().find("filabridge-secret"));
  TEST_ASSERT_EQUAL(std::string::npos, redacted.value().find("private-ca"));
  TEST_ASSERT_EQUAL(
      std::string::npos, redacted.value().find("private-filabridge-ca"));
  TEST_ASSERT_NOT_EQUAL(
      std::string::npos, redacted.value().find("credentials_configured"));

  const auto complete = service.export_json(true);
  TEST_ASSERT_NOT_EQUAL(std::string::npos, complete.value().find("private-network"));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, complete.value().find("wifi-secret"));
}

void test_noncredential_import_preserves_current_secrets_and_network() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  auto configured = service.snapshot();
  configured.wifi.ssid = "existing-network";
  configured.wifi.password = "existing-password";
  configured.spoolman.authentication_token = "existing-token";
  TEST_ASSERT_TRUE(service.replace(configured).ok());

  auto imported = configured;
  imported.device.hostname = "imported-station";
  imported.wifi.ssid = "untrusted-network";
  imported.wifi.password = "untrusted-password";
  imported.spoolman.authentication_token = "untrusted-token";
  MemoryDocumentStore source;
  LegacyScaleStore source_legacy;
  ConfigurationService source_service(source, source_legacy);
  TEST_ASSERT_TRUE(source_service.initialize().ok());
  TEST_ASSERT_TRUE(source_service.replace(imported).ok());
  const auto payload = source_service.export_json(true);

  TEST_ASSERT_TRUE(service.import_json(payload.value(), false).ok());
  const auto result = service.snapshot();
  TEST_ASSERT_EQUAL_STRING("imported-station", result.device.hostname.c_str());
  TEST_ASSERT_EQUAL_STRING("existing-network", result.wifi.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("existing-password", result.wifi.password.c_str());
  TEST_ASSERT_EQUAL_STRING(
      "existing-token", result.spoolman.authentication_token.c_str());
}

void test_failed_save_does_not_replace_live_configuration() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService service(documents, legacy);
  TEST_ASSERT_TRUE(service.initialize().ok());
  auto changed = service.snapshot();
  changed.device.hostname = "should-not-stick";
  documents.save_fails = true;
  TEST_ASSERT_FALSE(service.replace(changed).ok());
  TEST_ASSERT_EQUAL_STRING("opentag-station", service.snapshot().device.hostname.c_str());
  TEST_ASSERT_FALSE(service.status().persistence_available);
}

void test_validation_rejects_invalid_urls_and_duplicate_toolheads() {
  Configuration configuration;
  configuration.spoolman.url = "ftp://not-supported";
  TEST_ASSERT_FALSE(configuration.validate().ok());
  configuration.spoolman.url = "http://user@example.com";
  TEST_ASSERT_FALSE(configuration.validate().ok());
  configuration.spoolman.url = "https://example.com:0";
  TEST_ASSERT_FALSE(configuration.validate().ok());
  configuration.spoolman.url.clear();
  configuration.toolheads = {
      {0, "T1", 0.4F, true},
      {0, "Duplicate", 0.6F, true},
  };
  TEST_ASSERT_FALSE(configuration.validate().ok());
}

void test_complete_toolhead_profile_round_trips() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService writer(documents, legacy);
  TEST_ASSERT_TRUE(writer.initialize().ok());
  auto configured = writer.snapshot();
  configured.toolheads = {
      {2, "T3", 0.6F, true, "ObXidian", 300U, "Abrasive filament"},
  };
  TEST_ASSERT_TRUE(writer.replace(configured).ok());

  ConfigurationService reader(documents, legacy);
  TEST_ASSERT_TRUE(reader.initialize().ok());
  const auto restored = reader.snapshot();
  TEST_ASSERT_EQUAL_UINT(1U, restored.toolheads.size());
  const auto& profile = restored.toolheads.front();
  TEST_ASSERT_EQUAL_STRING("ObXidian", profile.nozzle_material.c_str());
  TEST_ASSERT_EQUAL_UINT16(300U, profile.maximum_temperature_c);
  TEST_ASSERT_EQUAL_STRING("Abrasive filament", profile.notes.c_str());
}

void test_confirmed_spool_mapping_round_trips_and_conflicts_are_rejected() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService writer(documents, legacy);
  TEST_ASSERT_TRUE(writer.initialize().ok());
  opentag::domain::ConfirmedSpoolMapping mapping;
  mapping.spool_id = 17;
  mapping.instance_uuid = "00112233-4455-6677-8899-aabbccddeeff";
  mapping.nfc_uid = "E004010203040506";
  TEST_ASSERT_TRUE(writer.confirm_spool_identity_mapping(mapping).ok());

  ConfigurationService reader(documents, legacy);
  TEST_ASSERT_TRUE(reader.initialize().ok());
  const auto restored = reader.load_spool_identity_mappings();
  TEST_ASSERT_TRUE(restored.ok());
  TEST_ASSERT_EQUAL_UINT(1U, restored.value().size());
  TEST_ASSERT_EQUAL_INT32(17, restored.value().front().spool_id);
  TEST_ASSERT_EQUAL_STRING(
      "E004010203040506", restored.value().front().nfc_uid->c_str());

  mapping.spool_id = 18;
  TEST_ASSERT_FALSE(reader.confirm_spool_identity_mapping(mapping).ok());
  TEST_ASSERT_EQUAL_UINT(
      1U, reader.load_spool_identity_mappings().value().size());
}

void test_first_run_navigation_allows_incomplete_steps_and_persists_progress() {
  MemoryDocumentStore documents;
  LegacyScaleStore legacy;
  ConfigurationService configuration(documents, legacy);
  TEST_ASSERT_TRUE(configuration.initialize().ok());
  FirstRunSetup setup(configuration);

  TEST_ASSERT_TRUE(setup.go_to(SetupStep::scale_calibration).ok());
  TEST_ASSERT_EQUAL_INT(
      static_cast<int>(SetupStep::scale_calibration),
      static_cast<int>(setup.current()));
  TEST_ASSERT_FALSE(setup.complete());
  TEST_ASSERT_TRUE(setup.mark_complete(SetupStep::wifi).ok());
  TEST_ASSERT_TRUE(setup.step_complete(SetupStep::wifi));
  TEST_ASSERT_TRUE(setup.go_to(SetupStep::ready).ok());
  TEST_ASSERT_TRUE(setup.mark_complete(SetupStep::ready).ok());
  TEST_ASSERT_TRUE(setup.complete());
  TEST_ASSERT_FALSE(setup.next().ok());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_missing_document_creates_current_schema_defaults);
  RUN_TEST(test_legacy_scale_calibration_is_migrated_and_mirrored);
  RUN_TEST(test_schema_one_migrates_additively_and_preserves_unknown_fields);
  RUN_TEST(test_schema_two_migrates_identity_defaults_and_preserves_unknown_fields);
  RUN_TEST(test_corrupt_primary_recovers_valid_backup_transactionally);
  RUN_TEST(test_invalid_import_is_transactional_and_wrong_hardware_is_rejected);
  RUN_TEST(test_default_export_redacts_all_credentials_and_ssid);
  RUN_TEST(test_noncredential_import_preserves_current_secrets_and_network);
  RUN_TEST(test_failed_save_does_not_replace_live_configuration);
  RUN_TEST(test_validation_rejects_invalid_urls_and_duplicate_toolheads);
  RUN_TEST(test_complete_toolhead_profile_round_trips);
  RUN_TEST(test_confirmed_spool_mapping_round_trips_and_conflicts_are_rejected);
  RUN_TEST(test_first_run_navigation_allows_incomplete_steps_and_persists_progress);
  return UNITY_END();
}
