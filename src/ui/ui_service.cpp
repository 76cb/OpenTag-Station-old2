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

  const auto configured = configuration_.snapshot();
  normal_brightness_percent_ = configured.device.brightness_percent;
  display_.set_brightness(normal_brightness_percent_);
  dim_after_ms_ = configured.device.dim_after_ms;
  sleep_after_ms_ = configured.device.sleep_after_ms;
  showing_setup_ = !first_run_setup_.complete();
  build_current_screen();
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
  self->normal_brightness_percent_ = static_cast<std::uint8_t>(value);
  self->display_.set_brightness(self->normal_brightness_percent_);
  self->dimmed_ = false;
  self->note_interaction(millis());
}

void UiService::sleep_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  self->display_.sleep();
}

void UiService::build_current_screen() {
  auto* screen = lv_scr_act();
  lv_obj_clean(screen);
  system_label_ = nullptr;
  memory_label_ = nullptr;
  storage_label_ = nullptr;
  touch_label_ = nullptr;
  brightness_slider_ = nullptr;
  setup_progress_label_ = nullptr;
  setup_body_label_ = nullptr;
  setup_status_label_ = nullptr;
  setup_input_one_ = nullptr;
  setup_input_two_ = nullptr;
  setup_network_dropdown_ = nullptr;
  setup_keyboard_ = nullptr;
  if (showing_setup_) {
    build_setup_screen();
    refresh_setup();
  } else {
    build_diagnostics_screen();
  }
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

  auto* setup_button = lv_btn_create(screen);
  lv_obj_set_size(setup_button, 92, 38);
  lv_obj_align(setup_button, LV_ALIGN_BOTTOM_RIGHT, -120, -16);
  lv_obj_add_event_cb(
      setup_button, setup_toggle_callback, LV_EVENT_CLICKED, this);
  auto* setup_label = lv_label_create(setup_button);
  lv_label_set_text(setup_label, "Setup");
  lv_obj_center(setup_label);
}

lv_obj_t* UiService::create_setup_textarea(
    std::int16_t y,
    const char* placeholder,
    const std::string& value,
    std::size_t maximum_length,
    bool password) {
  auto* input = lv_textarea_create(lv_scr_act());
  lv_obj_set_size(input, 280, 38);
  lv_obj_align(input, LV_ALIGN_TOP_LEFT, 18, y);
  lv_textarea_set_one_line(input, true);
  lv_textarea_set_placeholder_text(input, placeholder);
  lv_textarea_set_max_length(input, maximum_length);
  lv_textarea_set_password_mode(input, password);
  lv_textarea_set_text(input, value.c_str());
  lv_obj_add_event_cb(input, setup_textarea_callback, LV_EVENT_FOCUSED, this);
  return input;
}

void UiService::build_setup_screen() {
  auto* screen = lv_scr_act();
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x101820), 0);
  lv_obj_set_style_text_color(screen, lv_color_hex(0xE8F1F5), 0);

  auto* title = lv_label_create(screen);
  lv_label_set_text(title, "OpenTag Station  |  First-run setup");
  lv_obj_set_style_text_color(title, lv_color_hex(0x4FD1C5), 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 18, 10);

  setup_progress_label_ = lv_label_create(screen);
  lv_obj_align(setup_progress_label_, LV_ALIGN_TOP_RIGHT, -18, 10);
  setup_body_label_ = lv_label_create(screen);
  lv_obj_set_width(setup_body_label_, 444);
  lv_obj_align(setup_body_label_, LV_ALIGN_TOP_LEFT, 18, 43);
  setup_status_label_ = lv_label_create(screen);
  lv_obj_set_width(setup_status_label_, 444);
  lv_obj_align(setup_status_label_, LV_ALIGN_TOP_LEFT, 18, 220);
  lv_obj_set_style_text_color(setup_status_label_, lv_color_hex(0xF6C85F), 0);

  const auto configured = configuration_.snapshot();
  const auto step = first_run_setup_.current();
  if (step == services::SetupStep::wifi) {
    setup_network_dropdown_ = lv_dropdown_create(screen);
    lv_obj_set_size(setup_network_dropdown_, 150, 38);
    lv_obj_align(setup_network_dropdown_, LV_ALIGN_TOP_RIGHT, -18, 90);
    const auto networks = network_.scan_results();
    std::string options = networks.empty() ? "Scan results" : "";
    for (const auto& network : networks) {
      if (!options.empty()) options += '\n';
      options += network.ssid;
    }
    lv_dropdown_set_options(setup_network_dropdown_, options.c_str());
    lv_obj_add_event_cb(
        setup_network_dropdown_, setup_network_callback, LV_EVENT_VALUE_CHANGED, this);
    setup_input_one_ = create_setup_textarea(
        90, "Wi-Fi network name", configured.wifi.ssid, 32U, false);
    setup_input_two_ = create_setup_textarea(
        136, "Wi-Fi password", configured.wifi.password, 64U, true);
  } else if (step == services::SetupStep::spoolman) {
    setup_input_one_ = create_setup_textarea(
        90, "Spoolman URL", configured.spoolman.url, 256U, false);
    setup_input_two_ = create_setup_textarea(
        136,
        "Authentication token (optional)",
        configured.spoolman.authentication_token,
        512U,
        true);
  } else if (step == services::SetupStep::filabridge) {
    setup_input_one_ = create_setup_textarea(
        90, "FilaBridge URL", configured.filabridge.url, 256U, false);
    setup_input_two_ = create_setup_textarea(
        136,
        "Authentication token (optional)",
        configured.filabridge.authentication_token,
        512U,
        true);
  } else if (step == services::SetupStep::printer_selection) {
    setup_input_one_ = create_setup_textarea(
        90,
        "Stable printer ID",
        configured.filabridge.selected_printer_id,
        128U,
        false);
  }

  const auto make_button = [this, screen](
                               const char* text,
                               std::int16_t x,
                               lv_event_cb_t callback) {
    auto* button = lv_btn_create(screen);
    lv_obj_set_size(button, 100, 42);
    lv_obj_align(button, LV_ALIGN_BOTTOM_LEFT, x, -12);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, this);
    auto* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
  };
  make_button("Back", 18, setup_back_callback);
  make_button("Diagnostics", 190, setup_toggle_callback);
  make_button(
      step == services::SetupStep::ready ? "Finish" : "Next",
      362,
      setup_next_callback);
  if (setup_input_one_ != nullptr) {
    auto* save_button = lv_btn_create(screen);
    lv_obj_set_size(save_button, 150, 38);
    lv_obj_align(
        save_button,
        LV_ALIGN_TOP_RIGHT,
        -18,
        step == services::SetupStep::wifi ? 180 : 90);
    lv_obj_add_event_cb(
        save_button, setup_save_callback, LV_EVENT_CLICKED, this);
    auto* save_label = lv_label_create(save_button);
    lv_label_set_text(save_label, "Save");
    lv_obj_center(save_label);
  }
  if (step == services::SetupStep::wifi) {
    auto* scan_button = lv_btn_create(screen);
    lv_obj_set_size(scan_button, 150, 38);
    lv_obj_align(scan_button, LV_ALIGN_TOP_RIGHT, -18, 136);
    lv_obj_add_event_cb(
        scan_button, setup_scan_callback, LV_EVENT_CLICKED, this);
    auto* scan_label = lv_label_create(scan_button);
    lv_label_set_text(scan_label, "Scan");
    lv_obj_center(scan_label);
  }

  setup_keyboard_ = lv_keyboard_create(screen);
  lv_obj_set_size(setup_keyboard_, 480, 180);
  lv_obj_align(setup_keyboard_, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_add_flag(setup_keyboard_, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(setup_keyboard_, setup_keyboard_callback, LV_EVENT_ALL, this);
}

void UiService::setup_back_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  self->setup_feedback_.clear();
  const auto result = self->first_run_setup_.previous();
  if (result.ok()) self->build_current_screen();
}

void UiService::setup_next_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  const auto step = self->first_run_setup_.current();
  const auto configured = self->configuration_.snapshot();
  const bool complete =
      step == services::SetupStep::welcome ||
      (step == services::SetupStep::wifi && !configured.wifi.ssid.empty()) ||
      (step == services::SetupStep::spoolman && !configured.spoolman.url.empty()) ||
      (step == services::SetupStep::filabridge && !configured.filabridge.url.empty()) ||
      (step == services::SetupStep::printer_selection &&
       !configured.filabridge.selected_printer_id.empty()) ||
      (step == services::SetupStep::scale_calibration &&
       configured.scale_calibration.has_value()) ||
      step == services::SetupStep::nfc_status ||
      step == services::SetupStep::ready;
  if (complete) {
    if (!self->configuration_worker_.submit_setup_completion(step)) {
      self->setup_feedback_ = "Configuration queue is unavailable";
    }
  }
  if (step == services::SetupStep::ready) {
    self->showing_setup_ = false;
    self->build_current_screen();
    self->refresh_diagnostics(millis());
    return;
  }
  const auto advanced = self->first_run_setup_.next();
  if (advanced.ok()) {
    self->setup_feedback_.clear();
    self->build_current_screen();
  }
}

void UiService::setup_toggle_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  self->showing_setup_ = !self->showing_setup_;
  self->setup_feedback_.clear();
  self->build_current_screen();
  if (!self->showing_setup_) self->refresh_diagnostics(millis());
}

void UiService::setup_save_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  auto updated = self->configuration_.snapshot();
  const auto step = self->first_run_setup_.current();
  const std::string first = self->setup_input_one_ != nullptr
                                ? lv_textarea_get_text(self->setup_input_one_)
                                : "";
  const std::string second = self->setup_input_two_ != nullptr
                                 ? lv_textarea_get_text(self->setup_input_two_)
                                 : "";
  if (step == services::SetupStep::wifi) {
    updated.wifi.ssid = first;
    updated.wifi.password = second;
  } else if (step == services::SetupStep::spoolman) {
    updated.spoolman.url = first;
    updated.spoolman.authentication_token = second;
  } else if (step == services::SetupStep::filabridge) {
    updated.filabridge.url = first;
    updated.filabridge.authentication_token = second;
  } else if (step == services::SetupStep::printer_selection) {
    updated.filabridge.selected_printer_id = first;
  }
  updated.setup.completed_steps |=
      1U << static_cast<std::uint8_t>(step);
  if (!self->configuration_worker_.submit_replace(updated)) {
    self->setup_feedback_ = "Configuration queue is unavailable";
  } else {
    self->setup_feedback_ = "Save queued";
  }
  self->refresh_setup();
}

void UiService::setup_scan_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  self->network_.request_scan();
  self->setup_feedback_ = "Scanning asynchronously...";
  self->refresh_setup();
}

void UiService::setup_network_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  if (self->setup_network_dropdown_ == nullptr ||
      self->setup_input_one_ == nullptr) {
    return;
  }
  char selected[40]{};
  lv_dropdown_get_selected_str(
      self->setup_network_dropdown_, selected, sizeof(selected));
  if (std::string(selected) != "Scan results") {
    lv_textarea_set_text(self->setup_input_one_, selected);
  }
}

void UiService::setup_textarea_callback(lv_event_t* event) {
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  if (self->setup_keyboard_ == nullptr) return;
  lv_keyboard_set_textarea(
      self->setup_keyboard_, static_cast<lv_obj_t*>(lv_event_get_target(event)));
  lv_obj_clear_flag(self->setup_keyboard_, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(self->setup_keyboard_);
}

void UiService::setup_keyboard_callback(lv_event_t* event) {
  const auto code = lv_event_get_code(event);
  if (code != LV_EVENT_READY && code != LV_EVENT_CANCEL) return;
  auto* self = static_cast<UiService*>(lv_event_get_user_data(event));
  lv_keyboard_set_textarea(self->setup_keyboard_, nullptr);
  lv_obj_add_flag(self->setup_keyboard_, LV_OBJ_FLAG_HIDDEN);
}

void UiService::refresh_setup() {
  if (!showing_setup_ || setup_progress_label_ == nullptr) return;
  if (setup_feedback_ == "Save queued" &&
      configuration_worker_.pending() == 0U) {
    setup_feedback_ = configuration_worker_.last_operation_succeeded()
                          ? "Saved"
                          : "Save failed; configuration was not changed";
  }
  const auto step = first_run_setup_.current();
  const auto step_number = static_cast<unsigned>(step) + 1U;
  lv_label_set_text_fmt(
      setup_progress_label_, "Step %u of 8", step_number);

  const char* body = "Review this step, save when applicable, or continue incomplete.";
  switch (step) {
    case services::SetupStep::welcome:
      body = "WELCOME\nConfigure this station in order. Every step remains accessible, and offline services never require a reset.";
      break;
    case services::SetupStep::wifi:
      body = "WI-FI\nSelect a scan result or enter the network manually. Credentials stay in the local configuration document.";
      break;
    case services::SetupStep::spoolman:
      body = "SPOOLMAN\nEnter the base HTTP(S) URL. HTTPS remains disabled until a CA certificate is imported.";
      break;
    case services::SetupStep::filabridge:
      body = "FILABRIDGE\nEnter the sargonas/filabridge service URL. Temporary backend outages do not block setup.";
      break;
    case services::SetupStep::printer_selection:
      body = "PRINTER SELECTION\nEnter a stable printer ID now or select from live discovery when the adapter phase is installed.";
      break;
    case services::SetupStep::scale_calibration:
      body = "SCALE CALIBRATION\nTare and known-weight calibration are implemented. Physical calibration awaits the connected load cell.";
      break;
    case services::SetupStep::nfc_status:
      body = "NFC STATUS\nST25R3916B software is guarded. Exact module wiring and RFAL licensing are still required before RF can be enabled.";
      break;
    case services::SetupStep::ready:
      body = "READY\nFinish to enter diagnostics. Incomplete steps stay available from the Setup button.";
      break;
  }
  lv_label_set_text(setup_body_label_, body);

  const auto configured = configuration_.snapshot();
  const auto network = diagnostics_.snapshot(millis());
  std::string status;
  switch (step) {
    case services::SetupStep::wifi:
      status = std::string("State: ") + network::to_string(network.wifi_state) +
          "  scan results: " + std::to_string(network_.scan_results().size());
      if (network.wifi_connected) status += "  IP: " + network.ip_address;
      break;
    case services::SetupStep::spoolman:
      status = configured.spoolman.url.empty() ? "Not configured" : "URL saved";
      break;
    case services::SetupStep::filabridge:
      status = configured.filabridge.url.empty() ? "Not configured" : "URL saved";
      break;
    case services::SetupStep::printer_selection:
      status = configured.filabridge.selected_printer_id.empty()
                   ? "No printer selected"
                   : "Printer ID saved";
      break;
    case services::SetupStep::scale_calibration:
      status = configured.scale_calibration.has_value()
                   ? "Calibration loaded"
                   : "Calibration required";
      break;
    case services::SetupStep::nfc_status:
      status = "NFC disabled by wiring guard";
      break;
    case services::SetupStep::ready:
      status = first_run_setup_.complete()
                   ? "Setup previously confirmed"
                   : "You may finish with incomplete steps";
      break;
    case services::SetupStep::welcome:
      status = "Configuration schema " +
          std::to_string(configured.schema_version);
      break;
  }
  if (!setup_feedback_.empty()) status += "\n" + setup_feedback_;
  lv_label_set_text(setup_status_label_, status.c_str());
}

void UiService::refresh_diagnostics(std::uint32_t now_ms) {
  if (showing_setup_) {
    refresh_setup();
    return;
  }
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
      "SYSTEM\nReset: %s\nUptime: %lus\nBoots: %lu  crash streak: %u\n"
      "Storage: NVS %s / FS %s  Setup: %s",
      status.reset_reason,
      static_cast<unsigned long>(status.uptime_ms / 1000U),
      static_cast<unsigned long>(status.boot_count),
      status.crash_streak,
      status.nvs_ready ? "OK" : "ERR",
      status.filesystem_ready ? "OK" : "ERR",
      first_run_setup_.complete() ? "ready" : "incomplete");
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
      "NETWORK\nWi-Fi: %s\nSSID: %s  RSSI: %ld\nIP: %s\nGateway: %s\n"
      "DNS: %s\nmDNS: %s  NTP: %s",
      network::to_string(status.wifi_state),
      status.wifi_ssid.empty() ? "-" : status.wifi_ssid.c_str(),
      static_cast<long>(status.wifi_rssi_dbm),
      status.ip_address.empty() ? "-" : status.ip_address.c_str(),
      status.gateway.empty() ? "-" : status.gateway.c_str(),
      status.dns_server.empty() ? "-" : status.dns_server.c_str(),
      status.mdns_ready ? "ready" : "pending",
      status.ntp_ready ? "ready" : "pending");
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
    display_.set_brightness(normal_brightness_percent_);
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
  if (idle_ms >= sleep_after_ms_) {
    display_.sleep();
  } else if (idle_ms >= dim_after_ms_ && !dimmed_) {
    display_.set_brightness(
        normal_brightness_percent_ > 20U ? 20U : normal_brightness_percent_);
    dimmed_ = true;
  }
  lv_timer_handler();
}

}  // namespace opentag::ui
