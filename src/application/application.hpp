#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "application/state_machine.hpp"
#include "diagnostics/system_diagnostics.hpp"
#include "hardware/display/wt32_display.hpp"
#include "platform/storage/storage_service.hpp"
#include "ui/ui_service.hpp"

namespace opentag::application {

class Application {
 public:
  void setup();
  void loop();

 private:
  static void ui_task_entry(void* context);
  bool start_ui_task();

  hardware::display::Wt32Display display_;
  platform::storage::StorageService storage_;
  diagnostics::SystemDiagnostics diagnostics_{display_, storage_};
  ui::UiService ui_{display_, diagnostics_};
  ApplicationStateMachine state_machine_;
  TaskHandle_t ui_task_handle_{nullptr};
  std::uint32_t last_serial_diagnostics_ms_{0};
};

}  // namespace opentag::application
