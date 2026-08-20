#include "application/configuration_worker.hpp"

#include <new>

namespace opentag::application {
namespace {

bool wifi_changed(
    const config::Configuration& before,
    const config::Configuration& after) {
  return before.device.hostname != after.device.hostname ||
      before.wifi.ssid != after.wifi.ssid ||
      before.wifi.password != after.wifi.password ||
      before.wifi.auto_reconnect != after.wifi.auto_reconnect ||
      before.wifi.connect_timeout_ms != after.wifi.connect_timeout_ms ||
      before.wifi.reconnect_initial_ms != after.wifi.reconnect_initial_ms ||
      before.wifi.reconnect_max_ms != after.wifi.reconnect_max_ms;
}

}  // namespace

bool ConfigurationWorker::start() {
  if (task_ != nullptr) return true;
  constexpr UBaseType_t queue_depth = 8U;
  queue_ = xQueueCreate(queue_depth, sizeof(Command*));
  if (queue_ == nullptr) return false;
  constexpr std::uint32_t stack_bytes = 8192U;
  constexpr UBaseType_t priority = 1U;
  constexpr BaseType_t core = 0;
  if (xTaskCreatePinnedToCore(
          task_entry,
          "opentag-config",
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

bool ConfigurationWorker::enqueue(Command* command) {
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

bool ConfigurationWorker::submit_replace(
    const config::Configuration& configuration) {
  auto* command = new (std::nothrow) Command;
  if (command == nullptr) return false;
  command->type = CommandType::replace;
  command->configuration = configuration;
  return enqueue(command);
}

bool ConfigurationWorker::submit_setup_completion(services::SetupStep step) {
  auto* command = new (std::nothrow) Command;
  if (command == nullptr) return false;
  command->type = CommandType::complete_setup_step;
  command->setup_step = step;
  return enqueue(command);
}

void ConfigurationWorker::task_entry(void* context) {
  static_cast<ConfigurationWorker*>(context)->run();
}

void ConfigurationWorker::run() {
  for (;;) {
    Command* command = nullptr;
    if (xQueueReceive(queue_, &command, portMAX_DELAY) != pdTRUE ||
        command == nullptr) {
      continue;
    }
    const auto before = configuration_.snapshot();
    auto proposed = before;
    if (command->type == CommandType::replace) {
      proposed = command->configuration;
    } else {
      proposed.setup.completed_steps |=
          1U << static_cast<std::uint8_t>(command->setup_step);
      if (command->setup_step == services::SetupStep::ready) {
        proposed.setup.ready_confirmed = true;
      }
    }
    const auto saved = configuration_.replace(proposed);
    last_operation_succeeded_.store(saved.ok(), std::memory_order_relaxed);
    if (saved.ok() && wifi_changed(before, proposed)) {
      network_.request_reconfigure(proposed.device, proposed.wifi);
    }
    delete command;
    pending_.fetch_sub(1U, std::memory_order_relaxed);
  }
}

}  // namespace opentag::application
