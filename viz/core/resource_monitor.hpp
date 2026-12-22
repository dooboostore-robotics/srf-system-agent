#pragma once
// 자원 모델: 보는 로봇의 SystemAgentNode "Resources" 진단 (CPU · RAM · swap · GPU · 온도) 과 최근 CPU · RAM 기록 (DeviceStatus::history).
#include <optional>
#include <vector>

#include "srf_system_agent/resources.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"

namespace srf_system_agent::viz {

class ResourceMonitor {
 public:
  explicit ResourceMonitor(srf_viz::core::Store& store);

  // 마지막으로 들은 값 (끊겨도 남는다). 없으면 nullopt
  [[nodiscard]] std::optional<ResourceSample> sample() const;
  // 4 초 넘게 소식이 없다
  [[nodiscard]] bool stale() const { return !status_.current().has_value(); }
  // 보는 로봇 (없으면 가장 최근에 보낸 로봇) 의 기록. 0~100
  [[nodiscard]] std::vector<double> cpu_history() const { return status_.history("cpu_percent"); }
  [[nodiscard]] std::vector<double> mem_history() const { return status_.history("mem_percent"); }

 private:
  srf_viz::core::DeviceStatus status_;
};

}  // namespace srf_system_agent::viz
