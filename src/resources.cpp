#include "srf_system_agent/resources.hpp"

#include <cstdlib>
#include <map>
#include <sstream>

namespace srf_system_agent {

std::optional<ResourceSample> parse_resources(const srf_engine::msgs::DiagnosticArray& array) {
  for (const auto& status : array.status) {
    if (status.name != "Resources") continue;
    std::map<std::string, std::string> v;
    for (const auto& kv : status.values) v[kv.key] = kv.value;
    const auto number = [&](const char* key) {
      const auto found = v.find(key);
      return found == v.end() || found->second.empty() ? -1.0 : std::atof(found->second.c_str());
    };
    const auto text = [&](const char* key) {
      const auto found = v.find(key);
      return found == v.end() ? std::string{} : found->second;
    };
    ResourceSample s;
    s.host = status.hardware_id;
    s.message = status.message;
    s.level = status.level;
    s.cpu = number("cpu_percent");
    std::stringstream cores(text("cpu_cores_percent"));
    for (std::string part; std::getline(cores, part, ',');) {
      if (!part.empty()) s.cores.push_back(std::atof(part.c_str()));
    }
    s.process_cpu = number("process_cpu_percent");
    s.process_rss_mb = number("process_rss_mb");
    s.mem_percent = number("mem_percent");
    s.mem_used_mb = number("mem_used_mb");
    s.mem_total_mb = number("mem_total_mb");
    s.swap_used_mb = number("swap_used_mb");
    s.swap_total_mb = number("swap_total_mb");
    s.temperature = number("temperature_c");
    s.load_avg = text("load_avg");
    s.gpu_name = text("gpu_name");
    s.has_gpu = !s.gpu_name.empty();
    s.gpu_percent = number("gpu_percent");
    s.gpu_mem_used_mb = number("gpu_mem_used_mb");
    s.gpu_mem_total_mb = number("gpu_mem_total_mb");
    s.gpu_temperature = number("gpu_temperature_c");
    return s;
  }
  return std::nullopt;
}

}  // namespace srf_system_agent
