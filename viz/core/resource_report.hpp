#pragma once
// 자원 값 → 화면 줄: 막대 (CPU · RAM · Swap · GPU · VRAM, 70 % 주의 · 90 % 위험 색) · 코어 블록 · 최근 60 개 블록 그래프 · 세부.
#include <deque>
#include <utility>

#include "srf_system_agent/resources.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace srf_system_agent::viz {

class ResourceReport {
 public:
  ResourceReport(ResourceSample sample, bool stale, std::deque<double> cpu, std::deque<double> mem)
      : sample_(std::move(sample)), stale_(stale), cpu_(std::move(cpu)), mem_(std::move(mem)) {}
  [[nodiscard]] srf_viz::core::Lines lines() const;

  // ▁▂▃▄▅▆▇█ 한 칸 = 값 하나 (0~100)
  [[nodiscard]] static std::string blocks(const std::deque<double>& values);
  // "██████░░░░" width 칸
  [[nodiscard]] static std::string bar(double percent, int width);

 private:
  ResourceSample sample_;
  bool stale_;
  std::deque<double> cpu_;
  std::deque<double> mem_;
};

}  // namespace srf_system_agent::viz
