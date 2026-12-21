#pragma once
// 자원 탭 (Menu): 가운데 큰 보기 = 보는 로봇의 CPU · RAM · swap · GPU 막대와 최근 60 개 그래프 (ResourceReport).
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_system_agent::viz {

class ResourceMonitor;

class ResourcesPage final : public srf_viz::tui::Menu {
 public:
  explicit ResourcesPage(const ResourceMonitor& monitor);
  [[nodiscard]] srf_viz::tui::Lines center_lines() override;

 private:
  const ResourceMonitor& monitor_;
};

}  // namespace srf_system_agent::viz
