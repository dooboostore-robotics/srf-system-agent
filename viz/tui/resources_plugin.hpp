#pragma once
// srf-system-agent 자원 기능 (터미널): 경로 "resources" 로 ResourcesPage, 메인 메뉴 한 줄, 상태바에 CPU · RAM 칸.
#include <memory>
#include <string>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/plugin.hpp"

namespace srf_system_agent::viz {

class ResourceMonitor;

class ResourcesTuiPlugin final : public srf_viz::tui::Plugin {
 public:
  explicit ResourcesTuiPlugin(std::string menu_key = "p");
  ~ResourcesTuiPlugin() override;
  [[nodiscard]] srf_viz::tui::PluginInfo info() const override { return {"resources", srf_viz::tr("srf-system-agent.resources.resources_cpu_ram_gpu")}; }
  void install(srf_viz::tui::App& app) override;

 private:
  std::string menu_key_;
  std::unique_ptr<ResourceMonitor> monitor_;
};

}  // namespace srf_system_agent::viz
