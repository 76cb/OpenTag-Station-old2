#include "ui/ui_service.hpp"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cstdio>

#include "boards/wt32_sc01_plus_rev_a.hpp"
#include "diagnostics/build_info.hpp"

namespace opentag::ui {
namespace {

void format_milli(char* output, std::size_t size, std::int32_t value) {
  const auto wide = static_cast<std::int64_t>(value);
  const auto absolute = wide < 0 ? -wide : wide;
  std::snprintf(
      output,
      size,
      "%s%lld.%03lld",
      wide < 0 ? "-" : "",
      static_cast<long long>(absolute / 1000),
      static_cast<long long>(absolute % 1000));
}

}  // namespace

using Board = boards::Wt32Sc01PlusRevA;

bool UiService::allocate_buffers() {
  buffer_pixels_ = static_cast<std::size_t>(Board::display_width) * primary_buffer_rows;
  const std::size_t bytes = buffer_pixels_ * sizeof(lv_color_t);
  buffer_one_ = static_cast<lv_color_t*>(
      heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  buffer_two_ = static_cast<lv_color_t*>(
      heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  buffers_in_psram_ = buffer_one_ != nullptr;

  if (buffer_one_ == nullptr) {
    if (buffer_two_ != nullptr) {
      heap_caps_free(buffer_two_);
      buffer_two_ = nullptr;
    }
    buffer_pixels_ = static_cast<std::size_t>(Board::display_width) * fallback_buffer_rows;
    buffer_one_ = static_cast<lv_color_t*>(heap_caps_malloc(
        buffer_pixels_ * sizeof(lv_color_t),
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    buffers_in_psram_ = false;
  }

  // A single draw buffer is valid. Keep rendering if the optional second PSRAM
  // allocation failed instead of consuming another large internal block.
  return buffer_one_ != nullptr;
}

bool UiService::initialize() {
  if (!display_.initialized() || !allocate_buffers()) {
    return false;
  }

  lv_init();
  lv_disp_draw_buf_init(&draw_buffer_, buffer_one_, buffer_two_, buffer_pixels_);

  lv_disp_drv_init(&display_driver_);
  display_driver_.hor_res = Board::display_width;
  display_driver_.ver_res = Board::display_height;
  display_driver_.flush_cb = flush_callback;
  display_driver_.draw_buf = &draw_buffer_;
  display_driver_.user_data = this;
  lv_disp_drv_register(&display_driver_);

  lv_indev_drv_init(&input_driver_);
  input_driver_.type = LV_INDEV_TYPE_POINTER;
  input_driver_.read_cb = touch_callback;
  input_driver_.user_data = this;
  lv_indev_drv_register(&input_driver_);

  build_diagnostics_screen();
  const auto now_ms = millis();
  last_tick_ms_ = now_ms;
  last_refresh_ms_ = now_ms - refresh_interval_ms;
  last_interaction_ms_ = now_ms;
  initialized_ = true;
  diagnostics_.set_ui_task_running(true);
  refresh_diagnostics(now_ms);
  return true;
}

void UiService::flush_callback(
    lv_disp_drv_t* driver,
    const lv_area_t* area,
    lv_color_t* colors) {
  auto* self = static_cast<UiService*>(driver->user_data);
  const auto width = area->x2 - area->x1 + 1;
  const auto height = area->y2 - area->y1 + 1;
  self->display_.push_pixels(
      area->x1,
      area->y1,
      width,
      height,
      reinterpret_cast<const std::uint16_t*>(colors));
  lv_disp_flush_ready(driver);
}

void UiService::touch_callback(lv_indev_drv_t* driver, lv_indev_data_t* data) {
  auto* self = static_cast<UiService*>(driver->user_data);
  const auto now_ms = millis();
  const auto point = self->display_.read_touch(now_ms);
  if (point.pressed) {
    if (self->display_.sleeping()) {
      self->display_.wake();
      self->dimmed_ = false;
      self->note_interaction(now_ms);
      lv_obj_invalidate(lv_scr_act());
      data->state = LV_INDEV_STATE_RELEASED;
      return;
    }
    self->note_interaction(now_ms);
    data->point.x = static_cast<lv_coord_t>(point.x);
    data->point.y = static_cast<lv_coord_t>(point.y);
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

void UiService::brightness_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  const auto value = lv_slider_get_value(self->brightness_slider_);
  self->display_.set_brightness(static_cast<std::uint8_t>(value));
  self->dimmed_ = false;
  self->note_interaction(millis());
}

void UiService::sleep_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  self->display_.sleep();
}

void UiService::build_diagnostics_screen() {
  auto* screen = lv_scr_act();
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x101820), 0);
  lv_obj_set_style_text_color(screen, lv_color_hex(0xE8F1F5), 0);

  auto* title = lv_label_create(screen);
  lv_label_set_text(title, "OpenTag Station  |  Hardware diagnostics");
  lv_obj_set_style_text_color(title, lv_color_hex(0x4FD1C5), 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 18, 12);

  auto* version = lv_label_create(screen);
  lv_label_set_text_fmt(
      version,
      "v%s  %s",
      diagnostics::build_info.project_version,
      diagnostics::build_info.git_sha);
  lv_obj_align(version, LV_ALIGN_TOP_RIGHT, -18, 12);

  system_label_ = lv_label_create(screen);
  lv_obj_set_width(system_label_, 220);
  lv_obj_align(system_label_, LV_ALIGN_TOP_LEFT, 18, 55);

  memory_label_ = lv_label_create(screen);
  lv_obj_set_width(memory_label_, 220);
  lv_obj_align(memory_label_, LV_ALIGN_TOP_RIGHT, -18, 55);

  storage_label_ = lv_label_create(screen);
  lv_obj_set_width(storage_label_, 220);
  lv_obj_align(storage_label_, LV_ALIGN_TOP_LEFT, 18, 148);

  touch_label_ = lv_label_create(screen);
  lv_obj_set_width(touch_label_, 220);
  lv_obj_align(touch_label_, LV_ALIGN_TOP_RIGHT, -18, 148);

  auto* brightness_label = lv_label_create(screen);
  lv_label_set_text(brightness_label, "Brightness");
  lv_obj_align(brightness_label, LV_ALIGN_BOTTOM_LEFT, 18, -31);

  brightness_slider_ = lv_slider_create(screen);
  lv_obj_set_size(brightness_slider_, 240, 18);
  lv_slider_set_range(brightness_slider_, 5, 100);
  lv_slider_set_value(brightness_slider_, display_.brightness(), LV_ANIM_OFF);
  lv_obj_align(brightness_slider_, LV_ALIGN_BOTTOM_LEFT, 105, -30);
  lv_obj_add_event_cb(
      brightness_slider_, brightness_callback, LV_EVENT_VALUE_CHANGED, this);

  auto* sleep_button = lv_btn_create(screen);
  lv_obj_set_size(sleep_button, 92, 38);
  lv_obj_align(sleep_button, LV_ALIGN_BOTTOM_RIGHT, -18, -16);
  lv_obj_add_event_cb(sleep_button, sleep_callback, LV_EVENT_CLICKED, this);
  auto* sleep_label = lv_label_create(sleep_button);
  lv_label_set_text(sleep_label, "Sleep");
  lv_obj_center(sleep_label);
}

void UiService::refresh_diagnostics(std::uint32_t now_ms) {
  const auto status = diagnostics_.snapshot(now_ms);
  char weight[24] = "not calibrated";
  if (status.scale_weight_available) {
    format_milli(weight, sizeof(weight), status.scale_gross_milligrams);
  }
  char factor[24] = "n/a";
  if (status.scale_calibrated) {
    format_milli(
        factor, sizeof(factor), status.scale_factor_millicounts_per_gram);
  }
  const char* scale_quality = status.scale_overload
                                  ? "OVERLOAD"
                                  : status.scale_negative
                                        ? "NEGATIVE"
                                        : status.scale_creep_warning
                                              ? "CREEP"
                                              : status.scale_stable ? "stable" : "moving";
  lv_label_set_text_fmt(
      system_label_,
      "SYSTEM\nReset: %s\nUptime: %lus\nBoots: %lu  crash streak: %u",
      status.reset_reason,
      static_cast<unsigned long>(status.uptime_ms / 1000U),
      static_cast<unsigned long>(status.boot_count),
      status.crash_streak);
  lv_label_set_text_fmt(
      memory_label_,
      "MEMORY\nHeap: %lu KiB (min %lu)\nPSRAM: %lu / %lu KiB\nLVGL buffers: %s",
      static_cast<unsigned long>(status.free_heap_bytes / 1024U),
      static_cast<unsigned long>(status.minimum_free_heap_bytes / 1024U),
      static_cast<unsigned long>(status.psram_free_bytes / 1024U),
      static_cast<unsigned long>(status.psram_total_bytes / 1024U),
      buffers_in_psram_ ? "PSRAM" : "internal fallback");
  lv_label_set_text_fmt(
      storage_label_,
      "STORAGE\nNVS: %s\nLittleFS: %s\nCoredump partition: %s",
      status.nvs_ready ? "ready" : "ERROR",
      status.filesystem_ready ? "ready" : "ERROR",
      status.coredump_partition_present ? "present" : "missing");
  lv_label_set_text_fmt(
      touch_label_,
      "HARDWARE\nDisplay: %s  Touch: %s\nScale: %s (%s)\n"
      "ADC: %ld / %ld\nGross: %s g  %s\nCal: z=%ld f=%s",
      status.display_ready ? "ST7796 ready" : "ERROR",
      status.touch_configured ? "FT6336 ready" : "ERROR",
      services::to_string(status.scale_state),
      status.scale_persistence_available ? "saved" : "not saved",
      static_cast<long>(status.scale_raw_counts),
      static_cast<long>(status.scale_filtered_counts),
      weight,
      scale_quality,
      static_cast<long>(status.scale_zero_offset_counts),
      factor);
}

void UiService::note_interaction(std::uint32_t now_ms) {
  last_interaction_ms_ = now_ms;
  if (dimmed_) {
    display_.set_brightness(
        static_cast<std::uint8_t>(lv_slider_get_value(brightness_slider_)));
    dimmed_ = false;
  }
}

void UiService::run_once(std::uint32_t now_ms) {
  if (!initialized_) {
    return;
  }
  const auto elapsed = static_cast<std::uint32_t>(now_ms - last_tick_ms_);
  if (elapsed > 0U) {
    lv_tick_inc(elapsed);
    last_tick_ms_ = now_ms;
  }

  if (static_cast<std::uint32_t>(now_ms - last_refresh_ms_) >= refresh_interval_ms) {
    refresh_diagnostics(now_ms);
    last_refresh_ms_ = now_ms;
  }

  const auto idle_ms = static_cast<std::uint32_t>(now_ms - last_interaction_ms_);
  if (idle_ms >= sleep_after_ms) {
    display_.sleep();
  } else if (idle_ms >= dim_after_ms && !dimmed_) {
    const auto normal = lv_slider_get_value(brightness_slider_);
    display_.set_brightness(static_cast<std::uint8_t>(normal > 20 ? 20 : normal));
    dimmed_ = true;
  }
  lv_timer_handler();
}

}  // namespace opentag::ui
