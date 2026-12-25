#include "core/resource_report.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include "srf_viz/core/i18n.hpp"

namespace srf_system_agent::viz {

using srf_viz::core::Line;
using srf_viz::core::Tone;

namespace {
std::string number(double value, const char* format = "%.0f") {
  char text[32];
  std::snprintf(text, sizeof(text), format, value);
  return text;
}

Tone tone(double percent) { return percent >= 90 ? Tone::Error : percent >= 70 ? Tone::Warn : Tone::Normal; }

// "CPU 최근  ▂▃▅▂▂  최고 61%"
Line wave(const std::string& label, const std::vector<double>& values) {
  const double top = values.empty() ? 0.0 : *std::max_element(values.begin(), values.end());
  return {.text = label, .figure = srf_viz::core::Wave{values, 100.0}, .value = srf_viz::i18n::text("srf-system-agent.resource_report.highest", number(top).c_str())};
}
}  // namespace

Line ResourceReport::gauge(std::string label, double percent, std::string note) {
  return {.text = std::move(label),
          .tone = tone(percent),
          .bold = true,
          .figure = srf_viz::core::Progress{percent / 100.0},
          .value = srf_viz::core::percent(percent / 100.0),
          .note = std::move(note)};
}

srf_viz::core::Lines ResourceReport::lines() const {
  const ResourceSample& s = sample_;
  srf_viz::core::Lines lines;
  lines.push_back({s.host + "  " + s.message + (stale_ ? std::string("  ") + srf_viz::tr("srf-system-agent.common.no_connection") : ""), stale_ ? Tone::Error : s.level >= 1 ? Tone::Warn : Tone::Good, true});
  lines.push_back({""});
  if (s.cpu >= 0) lines.push_back(gauge("CPU", s.cpu));
  if (!s.cores.empty()) {
    lines.push_back({.text = srf_viz::tr("srf-system-agent.common.cores"), .value = srf_viz::core::spark(s.cores, 0, 100.0) + "  " + std::to_string(s.cores.size())});
  }
  if (s.mem_percent >= 0) lines.push_back(gauge("RAM", s.mem_percent, number(s.mem_used_mb) + " / " + number(s.mem_total_mb) + " MB"));
  if (s.swap_total_mb > 0) {
    lines.push_back(gauge("Swap", 100.0 * s.swap_used_mb / s.swap_total_mb, number(s.swap_used_mb) + " / " + number(s.swap_total_mb) + " MB"));
  }
  if (s.has_gpu && s.gpu_percent >= 0) {
    lines.push_back(gauge("GPU", s.gpu_percent, number(s.gpu_temperature) + "°C"));
    if (s.gpu_mem_total_mb > 0) {
      lines.push_back(gauge("VRAM", 100.0 * s.gpu_mem_used_mb / s.gpu_mem_total_mb, number(s.gpu_mem_used_mb) + " / " + number(s.gpu_mem_total_mb) + " MB"));
    }
  }
  lines.push_back({""});
  lines.push_back(wave(srf_viz::tr("srf-system-agent.resource_report.cpu_recent"), cpu_));
  lines.push_back(wave(srf_viz::tr("srf-system-agent.resource_report.ram_recent"), mem_));
  std::string detail;
  if (s.temperature >= 0) detail += srf_viz::i18n::text("srf-system-agent.resource_report.temperature_c", s.temperature);
  if (s.process_cpu >= 0) detail += " · " + srf_viz::i18n::text("srf-system-agent.resource_report.this_process_cpu_one_core", s.process_cpu);
  if (s.process_rss_mb >= 0) detail += " · RSS " + number(s.process_rss_mb) + " MB";
  if (!s.load_avg.empty()) detail += " · load " + s.load_avg;
  if (s.has_gpu) detail += " · " + s.gpu_name;
  if (!detail.empty()) lines.push_back({detail, Tone::Dim});
  return lines;
}

}  // namespace srf_system_agent::viz
