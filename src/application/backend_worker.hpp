#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "config/configuration_service.hpp"
#include "domain/weight.hpp"
#include "integrations/filabridge/filabridge_adapter.hpp"
#include "integrations/spoolman/spoolman_adapter.hpp"
#include "nfc/formats/openprinttag/codec.hpp"
#include "nfc/protocols/nfcv/tag.hpp"
#include "services/spool_identity_resolver.hpp"
#include "services/station_workflow.hpp"

namespace opentag::application {

class BackendWorker final {
 public:
  BackendWorker(
      config::ConfigurationService& configuration,
      integrations::spoolman::SpoolmanAdapter& spoolman,
      integrations::filabridge::FilaBridgeAdapter& filabridge,
      services::SpoolIdentityResolver& resolver,
      services::StationWorkflow& workflow)
      : configuration_(configuration),
        spoolman_(spoolman),
        filabridge_(filabridge),
        resolver_(resolver),
        workflow_(workflow) {}

  [[nodiscard]] bool start();
  [[nodiscard]] bool submit_identified_spool(
      const nfc::openprinttag::MaterialRecord& material,
      const nfc::nfcv::Uid& uid,
      domain::WeightReading physical_weight,
      domain::EmptyWeightCandidates supplemental_empty_weights = {});
  [[nodiscard]] bool submit_assignment(
      std::string printer_id,
      int backend_toolhead_id,
      bool replace_occupied_confirmed,
      bool advanced_active_print_override);
  [[nodiscard]] std::size_t pending() const {
    return pending_.load(std::memory_order_relaxed);
  }

 private:
  enum class CommandType : std::uint8_t {
    identified_spool,
    assign,
    refresh,
  };

  struct Command {
    CommandType type{CommandType::refresh};
    nfc::openprinttag::MaterialRecord material;
    nfc::nfcv::Uid uid;
    domain::WeightReading physical_weight;
    domain::EmptyWeightCandidates supplemental_empty_weights;
    std::string printer_id;
    int backend_toolhead_id{0};
    bool replace_occupied_confirmed{false};
    bool advanced_active_print_override{false};
  };

  static void task_entry(void* context);
  void run();
  void probe_backends();
  void process(Command& command);
  [[nodiscard]] bool enqueue(Command* command);

  static constexpr std::uint32_t probe_interval_ms = 30000U;
  config::ConfigurationService& configuration_;
  integrations::spoolman::SpoolmanAdapter& spoolman_;
  integrations::filabridge::FilaBridgeAdapter& filabridge_;
  services::SpoolIdentityResolver& resolver_;
  services::StationWorkflow& workflow_;
  QueueHandle_t queue_{nullptr};
  TaskHandle_t task_{nullptr};
  std::atomic_size_t pending_{0U};
  std::uint32_t last_probe_ms_{0U};
  std::optional<config::SpoolmanSettings> applied_spoolman_settings_;
  std::optional<config::FilaBridgeSettings> applied_filabridge_settings_;
};

}  // namespace opentag::application
