#pragma once

#include <cmath>
#include <optional>

#include "domain/weight.hpp"

namespace opentag::services {

enum class ReconciliationDecision {
  unavailable,
  within_tolerance,
  confirmation_required,
};

struct ReconciliationResult {
  ReconciliationDecision decision{ReconciliationDecision::unavailable};
  std::optional<float> measured_remaining_grams;
  std::optional<float> spoolman_difference_grams;
  std::optional<float> tag_difference_grams;
};

class WeightReconciler {
 public:
  static ReconciliationResult compare(
      const domain::WeightSnapshot& snapshot,
      float tolerance_grams) {
    ReconciliationResult result;
    result.measured_remaining_grams = snapshot.physical_remaining_grams();
    if (!result.measured_remaining_grams.has_value() || tolerance_grams < 0.0F) {
      return result;
    }

    bool outside_tolerance = false;
    if (snapshot.spoolman_remaining_grams.has_value()) {
      result.spoolman_difference_grams =
          *result.measured_remaining_grams - *snapshot.spoolman_remaining_grams;
      outside_tolerance |= std::fabs(*result.spoolman_difference_grams) > tolerance_grams;
    }
    if (snapshot.tag_remaining_grams.has_value()) {
      result.tag_difference_grams =
          *result.measured_remaining_grams - *snapshot.tag_remaining_grams;
      outside_tolerance |= std::fabs(*result.tag_difference_grams) > tolerance_grams;
    }

    result.decision = outside_tolerance
                          ? ReconciliationDecision::confirmation_required
                          : ReconciliationDecision::within_tolerance;
    return result;
  }
};

}  // namespace opentag::services
