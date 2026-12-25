#include "tui/resources_page.hpp"

#include "core/resource_monitor.hpp"
#include "core/resource_report.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_system_agent::viz {

ResourcesPage::ResourcesPage(const ResourceMonitor& monitor) : Menu(srf_viz::tr("Resources (CPU · RAM · GPU)"), Place::Main), monitor_(monitor) {}

srf_viz::tui::Lines ResourcesPage::center_lines() {
  const auto sample = monitor_.sample();
  if (!sample) return {{srf_viz::tr("Resources: none (no system_agent node on the robot, or nothing yet)"), srf_viz::core::Tone::Dim}};
  return ResourceReport(*sample, monitor_.stale(), monitor_.cpu_history(), monitor_.mem_history()).lines();
}

}  // namespace srf_system_agent::viz
