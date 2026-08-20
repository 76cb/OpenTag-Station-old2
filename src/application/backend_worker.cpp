#include "application/backend_worker.hpp"

#include <Arduino.h>
#include <WiFi.h>

#include <new>
#include <utility>

namespace opentag::application {
namespace {

core::Error wifi_offline_error() {
  return {
      core::ErrorCategory::network,
      "Wi-Fi is offline; backend requests are paused",
      true,
  };
}

bool same_settings(
    const config::SpoolmanSettings& left,
    const config::SpoolmanSettings& right) {
  return left.url == right.url &&
      left.authentication_token == right.authentication_token &&
      left.identity_field == right.identity_field &&
      left.nfc_uid_field == right.nfc_uid_field &&
      left.ca_certificate_pem == right.ca_certificate_pem;
}

bool same_settings(
    const config::FilaBridgeSettings& left,
    const config::FilaBridgeSettings& right) {
  return left.url == right.url &&
      left.authentication_token == right.authentication_token &&
      left.selected_printer_id == right.selected_printer_id &&
      left.ca_certificate_pem == right.ca_certificate_pem;
}

}  // namespace

bool BackendWorker::start() {
  if (task_ != nullptr) return true;
  constexpr UBaseType_t queue_depth = 12U;
  queue_ = xQueueCreate(queue_depth, sizeof(Command*));
  if (queue_ == nullptr) return false;
  constexpr std::uint32_t stack_bytes = 12288U;
  constexpr UBaseType_t priority = 1U;
  constexpr BaseType_t core = 0;
  if (xTaskCreatePinnedToCore(
          task_entry,
          "opentag-backend",
          stack_bytes,
          this,
          priority,
          &task_,
          core) != pdPASS) {
    vQueueDelete(queue_);
    queue_ = nullptr;
    return false;
  }
  return true;
}

bool BackendWorker::enqueue(Command* command) {
  if (command == nullptr || queue_ == nullptr) {
    delete command;
    return false;
  }
  pending_.fetch_add(1U, std::memory_order_relaxed);
  if (xQueueSend(queue_, &command, 0U) != pdTRUE) {
    pending_.fetch_sub(1U, std::memory_order_relaxed);
    delete command;
    return false;
  }
  return true;
}

bool BackendWorker::submit_identified_spool(
    const nfc::openprinttag::MaterialRecord& material,
    const nfc::nfcv::Uid& uid,
    domain::WeightReading physical_weight,
    domain::EmptyWeightCandidates supplemental_empty_weights) {
  auto* command = new (std::nothrow) Command;
  if (command == nullptr) return false;
  command->type = CommandType::identified_spool;
  command->material = material;
  command->uid = uid;
  command->physical_weight = physical_weight;
  command->supplemental_empty_weights = supplemental_empty_weights;
  return enqueue(command);
}

bool BackendWorker::submit_assignment(
    std::string printer_id,
    int backend_toolhead_id,
    bool replace_occupied_confirmed,
    bool advanced_active_print_override) {
  auto* command = new (std::nothrow) Command;
  if (command == nullptr) return false;
  command->type = CommandType::assign;
  command->printer_id = std::move(printer_id);
  command->backend_toolhead_id = backend_toolhead_id;
  command->replace_occupied_confirmed = replace_occupied_confirmed;
  command->advanced_active_print_override =
      advanced_active_print_override;
  return enqueue(command);
}

void BackendWorker::task_entry(void* context) {
  static_cast<BackendWorker*>(context)->run();
}

void BackendWorker::probe_backends() {
  if (WiFi.status() != WL_CONNECTED) {
    const auto error = wifi_offline_error();
    workflow_.set_spoolman_probe(false, error);
    workflow_.set_filabridge_probe(false, false, error);
    return;
  }

  const auto configured = configuration_.snapshot();
  spoolman_.configure(configured.spoolman);
  filabridge_.configure(configured.filabridge);
  resolver_.configure(configured.spoolman);
  applied_spoolman_settings_ = configured.spoolman;
  applied_filabridge_settings_ = configured.filabridge;

  const auto spoolman_status = spoolman_.probe();
  workflow_.set_spoolman_probe(
      spoolman_status.ok() && spoolman_status.value().healthy,
      spoolman_status.ok()
          ? std::optional<core::Error>{}
          : std::optional<core::Error>{spoolman_status.error()});

  const auto filabridge_status = filabridge_.probe();
  if (!filabridge_status.ok()) {
    workflow_.set_filabridge_probe(false, false, filabridge_status.error());
  } else {
    const auto capabilities = filabridge_.capabilities();
    const bool assignment_available =
        capabilities.has(integrations::BackendCapability::map_toolhead) &&
        capabilities.has(integrations::BackendCapability::unmap_toolhead);
    workflow_.set_filabridge_probe(
        true,
        assignment_available,
        filabridge_status.value().last_error);
    const auto refreshed = workflow_.refresh_printers();
    (void)refreshed;
  }
}

void BackendWorker::process(Command& command) {
  const auto configured = configuration_.snapshot();
  if (command.type == CommandType::identified_spool) {
    if (!applied_spoolman_settings_.has_value() ||
        !same_settings(*applied_spoolman_settings_, configured.spoolman)) {
      spoolman_.configure(configured.spoolman);
      resolver_.configure(configured.spoolman);
      applied_spoolman_settings_ = configured.spoolman;
    }
    const auto state = workflow_.accept_identified_spool(
        command.material,
        command.uid,
        command.physical_weight,
        command.supplemental_empty_weights,
        {configured.reconciliation.normal_tolerance_grams,
         configured.reconciliation.warning_tolerance_grams});
    (void)state;
    return;
  }
  if (command.type == CommandType::assign) {
    if (!applied_filabridge_settings_.has_value() ||
        !same_settings(*applied_filabridge_settings_, configured.filabridge)) {
      probe_backends();
    }
    const auto result = workflow_.assign(
        command.printer_id,
        command.backend_toolhead_id,
        command.replace_occupied_confirmed,
        command.advanced_active_print_override,
        configured.toolheads);
    (void)result;
    return;
  }
  probe_backends();
}

void BackendWorker::run() {
  last_probe_ms_ = millis() - probe_interval_ms;
  for (;;) {
    Command* command = nullptr;
    if (xQueueReceive(queue_, &command, pdMS_TO_TICKS(250U)) == pdTRUE &&
        command != nullptr) {
      process(*command);
      delete command;
      pending_.fetch_sub(1U, std::memory_order_relaxed);
    }
    const auto now_ms = millis();
    if (static_cast<std::uint32_t>(now_ms - last_probe_ms_) >=
        probe_interval_ms) {
      probe_backends();
      last_probe_ms_ = now_ms;
    }
  }
}

}  // namespace opentag::application
