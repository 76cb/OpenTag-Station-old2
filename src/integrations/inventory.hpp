#pragma once

#include <string>
#include <vector>

#include "core/result.hpp"
#include "domain/spool.hpp"
#include "integrations/backend_capabilities.hpp"

namespace opentag::integrations {

class ISpoolInventory {
 public:
  virtual ~ISpoolInventory() = default;
  virtual core::Result<std::vector<domain::Spool>> list_spools() = 0;
  virtual core::Result<domain::Spool> get_spool(domain::SpoolId id) = 0;
  virtual core::Result<void> set_remaining_weight(domain::SpoolId id, float grams) = 0;
  virtual core::Result<std::vector<std::string>> list_locations() = 0;
  [[nodiscard]] virtual BackendCapabilities capabilities() const = 0;
};

}  // namespace opentag::integrations
