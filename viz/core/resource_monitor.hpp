#pragma once
// 자원 모델: 보는 로봇의 SystemAgentNode "Resources" 진단 (CPU · RAM · swap · GPU · 온도) 과 로봇마다 최근 60 개 CPU · RAM 기록.
#include <cstddef>
#include <deque>
#include <map>
#include <optional>
#include <string>

#include "srf_system_agent/resources.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"

namespace srf_system_agent::viz {

class ResourceMonitor {
 public:
  static constexpr std::size_t kHistory = 60;

  explicit ResourceMonitor(srf_viz::core::Store& store);

  // 마지막으로 들은 값 (끊겨도 남는다). 없으면 nullopt
  [[nodiscard]] std::optional<ResourceSample> sample() const;
  // 4 초 넘게 소식이 없다
  [[nodiscard]] bool stale() const { return !status_.current().has_value(); }
  // 보는 로봇 (없으면 가장 최근에 보낸 로봇) 의 기록. 0~100
  [[nodiscard]] std::deque<double> cpu_history() const { return history(cpu_); }
  [[nodiscard]] std::deque<double> mem_history() const { return history(mem_); }

 private:
  using History = std::map<std::string, std::deque<double>>;
  [[nodiscard]] std::deque<double> history(const History& by_robot) const;

  srf_viz::core::Robots& robots_;
  srf_viz::core::DeviceStatus status_;
  History cpu_;
  History mem_;
  std::string newest_;  // 마지막으로 보낸 로봇
  srf_viz::core::Connection updated_;
};

}  // namespace srf_system_agent::viz
