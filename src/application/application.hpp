#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "application/backend_worker.hpp"
#include "application/state_machine.hpp"
#include "application/configuration_worker.hpp"
#include "boards/wt32_sc01_plus_rev_a.hpp"
#include "config/configuration_service.hpp"
#include "diagnostics/system_diagnostics.hpp"
#include "hardware/display/wt32_display.hpp"
#include "hardware/scale/nau7802_device.hpp"
#include "integrations/filabridge/filabridge_adapter.hpp"
#include "integrations/spoolman/spoolman_adapter.hpp"
#include "network/http_transport.hpp"
#include "network/wifi_service.hpp"
#include "platform/storage/storage_service.hpp"
#include "services/first_run_setup.hpp"
#include "services/scale_service.hpp"
#include "services/spool_identity_resolver.hpp"
#include "services/station_workflow.hpp"
#include "ui/ui_service.hpp"

namespace opentag::application {

class Application {
 public:
  void setup();
  void loop();

 private:
  static void ui_task_entry(void* context);
  static void scale_task_entry(void* context);
  static void network_task_entry(void* context);
  bool start_ui_task();
  bool start_scale_task();
  bool start_network_task();

  hardware::display::Wt32Display display_;
  platform::storage::StorageService storage_;
  config::ConfigurationService configuration_{storage_, storage_};
  hardware::scale::Nau7802Device scale_adc_{
      Wire1,
      {boards::Wt32Sc01PlusRevA::scale_sda,
       boards::Wt32Sc01PlusRevA::scale_scl}};
  services::ScaleService scale_{scale_adc_, configuration_};
  services::FirstRunSetup first_run_setup_{configuration_};
  network::WifiService network_;
  network::HttpTransport http_transport_;
  integrations::spoolman::SpoolmanAdapter spoolman_{http_transport_, {}};
  integrations::filabridge::FilaBridgeAdapter filabridge_{http_transport_, {}};
  services::SpoolIdentityResolver spool_resolver_{
      spoolman_, configuration_, {}};
  services::StationWorkflow workflow_{spool_resolver_, filabridge_};
  ConfigurationWorker configuration_worker_{configuration_, network_};
  BackendWorker backend_worker_{
      configuration_, spoolman_, filabridge_, spool_resolver_, workflow_};
  diagnostics::SystemDiagnostics diagnostics_{display_, storage_};
  ui::UiService ui_{
      display_,
      diagnostics_,
      configuration_,
      first_run_setup_,
      network_,
      configuration_worker_,
      workflow_,
      backend_worker_};
  ApplicationStateMachine state_machine_;
  TaskHandle_t ui_task_handle_{nullptr};
  TaskHandle_t scale_task_handle_{nullptr};
  TaskHandle_t network_task_handle_{nullptr};
  std::uint32_t last_serial_diagnostics_ms_{0};
};

}  // namespace opentag::application
