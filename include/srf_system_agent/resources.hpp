#pragma once

#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"

namespace srf_system_agent {

// The "Resources" item of diagnostics: SystemAgentNode publishes it, the viewer panels (viz/) read it with parse_resources.
// diagnostics 의 "Resources" 항목을 읽은 값. 노드가 내는 키를 viz(web 은 JS 로 따로, TUI · Qt 는 이것)가 같이 쓴다.
// 없는 값은 음수(또는 빈 문자열)다. 퍼센트는 0~100, 메모리는 MB, 온도는 °C.
struct ResourceSample {
  std::string host;
  std::string message;
  int level = 0;  // 0 OK, 1 WARN, 2 ERROR, 3 STALE
  double cpu = -1;
  std::vector<double> cores;
  double process_cpu = -1;  // 코어 1개 = 100 (스레드가 여럿이면 100 을 넘는다)
  double process_rss_mb = -1;
  double mem_percent = -1, mem_used_mb = -1, mem_total_mb = -1;
  double swap_used_mb = -1, swap_total_mb = -1;
  double temperature = -1;
  std::string load_avg;
  bool has_gpu = false;
  std::string gpu_name;
  double gpu_percent = -1, gpu_mem_used_mb = -1, gpu_mem_total_mb = -1, gpu_temperature = -1;
};
// DiagnosticArray 안의 "Resources" 항목. 없으면 nullopt.
[[nodiscard]] std::optional<ResourceSample> parse_resources(const srf_engine::msgs::DiagnosticArray& array);

}  // namespace srf_system_agent
