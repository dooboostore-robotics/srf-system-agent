#pragma once

#include <memory>
#include <string>
#include <vector>

#include "resources_plugin.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

namespace srf_system_agent::viz {

// Adds the Qt viewer panels named in ids — like srf_viz::qt::register_core_plugins:
//   "resources" — this machine's CPU (per core), RAM, swap, GPU, temperatures (the "Resources" diagnostics item)
inline void register_qt_plugins(srf_viz::qt::VizPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    if (id == "resources") registry.add(id, [] { return std::make_unique<ResourcesPlugin>(); });
  }
}

}  // namespace srf_system_agent::viz
