#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace opentag::domain {

using SpoolId = std::int32_t;

struct Color {
  std::uint8_t red{0};
  std::uint8_t green{0};
  std::uint8_t blue{0};
  std::uint8_t alpha{255};
};

struct Spool {
  SpoolId id{0};
  std::string display_name;
  std::string vendor;
  std::string material;
  std::string subtype;
  Color primary_color;
  float remaining_grams{0.0F};
  std::optional<float> empty_spool_grams;
  std::optional<std::string> location;
  std::optional<std::string> openprinttag_instance_uuid;
  std::optional<std::string> nfc_uid;
};

}  // namespace opentag::domain
