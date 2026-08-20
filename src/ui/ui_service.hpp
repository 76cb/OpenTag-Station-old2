#pragma once

#include <cstddef>
#include <cstdint>

#include <lvgl.h>

#include "diagnostics/system_diagnostics.hpp"
#include "hardware/display/wt32_display.hpp"

namespace opentag::ui {

class UiService {
 public:
  UiService(
      hardware::display::Wt32Display& display,
      diagnostics::SystemDiagnostics& diagnostics)
      : display_(display), diagnostics_(diagnostics) {}

  bool initialize();
  void run_once(std::uint32_t now_ms);
  [[nodiscard]] bool buffers_in_psram() const { return buffers_in_psram_; }

 private:
  static constexpr std::uint16_t primary_buffer_rows = 40U;
  static constexpr std::uint16_t fallback_buffer_rows = 20U;
  static constexpr std::uint32_t refresh_interval_ms = 1000U;
  static constexpr std::uint32_t dim_after_ms = 120000U;
  static constexpr std::uint32_t sleep_after_ms = 300000U;

  static void flush_callback(
      lv_disp_drv_t* driver,
      const lv_area_t* area,
      lv_color_t* colors);
  static void touch_callback(lv_indev_drv_t* driver, lv_indev_data_t* data);
  static void brightness_callback(lv_event_t* event);
  static void sleep_callback(lv_event_t* event);

  bool allocate_buffers();
  void build_diagnostics_screen();
  void refresh_diagnostics(std::uint32_t now_ms);
  void note_interaction(std::uint32_t now_ms);

  hardware::display::Wt32Display& display_;
  diagnostics::SystemDiagnostics& diagnostics_;
  lv_color_t* buffer_one_{nullptr};
  lv_color_t* buffer_two_{nullptr};
  std::size_t buffer_pixels_{0};
  bool buffers_in_psram_{false};
  bool initialized_{false};
  bool dimmed_{false};
  std::uint32_t last_tick_ms_{0};
  std::uint32_t last_refresh_ms_{0};
  std::uint32_t last_interaction_ms_{0};
  lv_disp_draw_buf_t draw_buffer_{};
  lv_disp_drv_t display_driver_{};
  lv_indev_drv_t input_driver_{};
  lv_obj_t* system_label_{nullptr};
  lv_obj_t* memory_label_{nullptr};
  lv_obj_t* storage_label_{nullptr};
  lv_obj_t* touch_label_{nullptr};
  lv_obj_t* brightness_slider_{nullptr};
};

}  // namespace opentag::ui
