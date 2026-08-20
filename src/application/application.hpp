#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "application/state_machine.hpp"
#include "boards/wt32_sc01_plus_rev_a.hpp"
#include "diagnostics/system_diagnostics.hpp"
#include "hardware/display/wt32_display.hpp"
#include "hardware/scale/nau7802_device.hpp"
#include "platform/storage/storage_service.hpp"
#include "services/scale_service.hpp"
#include "ui/ui_service.hpp"

namespace opentag::application {

class Application {
 public:
  void setup();
  void loop();

 private:
  static void ui_task_entry(void* context);
  static void scale_task_entry(void* context);
  bool start_ui_task();
  bool start_scale_task();

  hardware::display::Wt32Display display_;
  platform::storage::StorageService storage_;
  hardware::scale::Nau7802Device scale_adc_{
      Wire1,
      {boards::Wt32Sc01PlusRevA::scale_sda,
       boards::Wt32Sc01PlusRevA::scale_scl}};
  services::ScaleService scale_{scale_adc_, storage_};
  diagnostics::SystemDiagnostics diagnostics_{display_, storage_};
  ui::UiService ui_{display_, diagnostics_};
  ApplicationStateMachine state_machine_;
  TaskHandle_t ui_task_handle_{nullptr};
  TaskHandle_t scale_task_handle_{nullptr};
  std::uint32_t last_serial_diagnostics_ms_{0};
};

}  // namespace opentag::application
