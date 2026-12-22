#pragma once
// 자원 값 → 화면 줄: 막대 (CPU · RAM · Swap · GPU · VRAM, 70 % 주의 · 90 % 위험 색) · 코어 블록 · 최근 60 개의 물결 · 세부.
#include <utility>
#include <vector>

#include "srf_system_agent/resources.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace srf_system_agent::viz {

class ResourceReport {
 public:
  ResourceReport(ResourceSample sample, bool stale, std::vector<double> cpu, std::vector<double> mem)
      : sample_(std::move(sample)), stale_(stale), cpu_(std::move(cpu)), mem_(std::move(mem)) {}
  [[nodiscard]] srf_viz::core::Lines lines() const;
  // "CPU  ████▏·····  42%" — 상태바 요약도 이것을 쓴다
  [[nodiscard]] static srf_viz::core::Line gauge(std::string label, double percent, std::string note = {});

 private:
  ResourceSample sample_;
  bool stale_;
  std::vector<double> cpu_;
  std::vector<double> mem_;
};

}  // namespace srf_system_agent::viz
