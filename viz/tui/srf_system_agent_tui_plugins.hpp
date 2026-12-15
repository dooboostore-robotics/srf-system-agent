#pragma once

#include "srf_viz/tui/tui_plugin.hpp"

namespace srf_system_agent::viz {

// Adds the terminal viewer tab "resources" (CPU, RAM, swap, GPU, temperatures, 60-second block graph) —
// call after srf_viz::tui::register_core_tui_plugins.
void register_tui_plugins(srf_viz::tui::TuiPluginRegistry& registry);

}  // namespace srf_system_agent::viz
