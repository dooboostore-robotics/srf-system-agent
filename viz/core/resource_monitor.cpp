#include "core/resource_monitor.hpp"

#include <chrono>

#include "srf_viz/core/store.hpp"

namespace srf_system_agent::viz {

ResourceMonitor::ResourceMonitor(srf_viz::core::Store& store) : status_(store, "Resources", std::chrono::seconds(4)) {}

std::optional<ResourceSample> ResourceMonitor::sample() const {
  const auto seen = status_.last();
  if (!seen) return std::nullopt;
  srf_engine::msgs::DiagnosticArray array;
  array.status.push_back(seen->status);
  return parse_resources(array);
}

}  // namespace srf_system_agent::viz
