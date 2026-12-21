#include "tui/resources_page.hpp"

#include "core/resource_monitor.hpp"
#include "core/resource_report.hpp"

namespace srf_system_agent::viz {

ResourcesPage::ResourcesPage(const ResourceMonitor& monitor) : Menu("자원 (CPU · RAM · GPU)", Place::Main), monitor_(monitor) {}

srf_viz::tui::Lines ResourcesPage::center_lines() {
  const auto sample = monitor_.sample();
  if (!sample) return {{"자원 없음 (로봇에 system_agent 노드가 없거나 아직 안 왔다)", srf_viz::core::Tone::Dim}};
  return ResourceReport(*sample, monitor_.stale(), monitor_.cpu_history(), monitor_.mem_history()).lines();
}

}  // namespace srf_system_agent::viz
