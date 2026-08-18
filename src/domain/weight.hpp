#pragma once

#include <optional>

namespace opentag::domain {

enum class EmptyWeightSource {
  openprinttag,
  spoolman_spool,
  package_default,
  vendor_default,
  manual,
  unavailable,
};

struct WeightReading {
  float gross_grams{0.0F};
  bool stable{false};
};

struct WeightSnapshot {
  WeightReading physical;
  std::optional<float> empty_spool_grams;
  EmptyWeightSource empty_weight_source{EmptyWeightSource::unavailable};
  std::optional<float> spoolman_remaining_grams;
  std::optional<float> tag_remaining_grams;

  [[nodiscard]] std::optional<float> physical_remaining_grams() const {
    if (!physical.stable || !empty_spool_grams.has_value()) {
      return std::nullopt;
    }
    return physical.gross_grams - *empty_spool_grams;
  }
};

}  // namespace opentag::domain
