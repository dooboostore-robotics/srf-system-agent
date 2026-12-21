#include "core/resource_monitor.hpp"

#include <chrono>

#include "srf_viz/core/store.hpp"

namespace srf_system_agent::viz {

namespace msgs = srf_engine::msgs;

namespace {
std::optional<ResourceSample> parse(const msgs::DiagnosticStatus& status) {
  msgs::DiagnosticArray array;
  array.status.push_back(status);
  return parse_resources(array);
}

void push(std::deque<double>& list, double value) {
  if (value < 0) return;  // 없는 값
  list.push_back(value);
  if (list.size() > ResourceMonitor::kHistory) list.pop_front();
}
}  // namespace

ResourceMonitor::ResourceMonitor(srf_viz::core::Store& store)
    : robots_(store.robots()),
      status_(store, "Resources", std::chrono::seconds(4)),
      updated_(status_.updated.connect([this](const std::string& robot, const msgs::DiagnosticStatus& status) {
        const auto s = parse(status);
        if (!s) return;
        newest_ = robot;
        push(cpu_[robot], s->cpu);
        push(mem_[robot], s->mem_percent);
      })) {}

std::optional<ResourceSample> ResourceMonitor::sample() const {
  const auto seen = status_.last();
  return seen ? parse(seen->status) : std::nullopt;
}

std::deque<double> ResourceMonitor::history(const History& by_robot) const {
  const std::string focus = robots_.focus();
  const auto found = by_robot.find(focus.empty() ? newest_ : focus);
  return found == by_robot.end() ? std::deque<double>{} : found->second;
}

}  // namespace srf_system_agent::viz
