#include "application/application.hpp"

#include <Arduino.h>

#include "boards/wt32_sc01_plus_rev_a.hpp"
#include "diagnostics/build_info.hpp"
#include "hardware/nfc/st25r3916b/wiring_guard.hpp"

namespace opentag::application {

void Application::setup() {
  Serial.begin(115200);
  delay(150);

  const auto& build = diagnostics::build_info;
  Serial.println();
  Serial.println("OpenTag Station firmware foundation");
  Serial.printf("version=%s git=%s build=%s\n", build.project_version, build.git_sha, build.build_date);
  Serial.printf(
      "board=%s platform=%s framework=%s config_schema=%d\n",
      boards::Wt32Sc01PlusRevA::id,
      build.esp32_platform,
      build.arduino_framework,
      build.config_schema);
  Serial.printf(
      "openprinttag=%s rfal=%s\n",
      build.openprinttag_revision,
      build.rfal_revision);

  if (!hardware::nfc::st25r3916b_wiring_complete) {
    Serial.println("NFC=disabled (ST25R3916B wiring checkpoint unresolved)");
  }
  Serial.println("Display, touch, scale, network, storage, and OTA bring-up are not active in this milestone.");
}

void Application::loop() {
  // Intentionally non-blocking. Hardware workers and event dispatch arrive in
  // their bring-up phases; no backend or UI work is performed here.
  delay(10);
}

}  // namespace opentag::application
