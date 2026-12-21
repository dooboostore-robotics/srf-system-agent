#include "core/resource_report.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace srf_system_agent::viz {

using srf_viz::core::Line;
using srf_viz::core::Tone;

namespace {
std::string number(double value, const char* format = "%.0f") {
  char text[32];
  std::snprintf(text, sizeof(text), format, value);
  return text;
}

Tone tone(double percent) { return percent >= 90 ? Tone::Error : percent >= 70 ? Tone::Warn : Tone::Good; }

// "CPU    ████████░░░░░░░░░░░░  42 %"
Line gauge(const std::string& label, double percent, const std::string& value) {
  std::string head = label;
  head.resize(std::max<std::size_t>(head.size(), 7), ' ');
  return {head + ResourceReport::bar(percent, 24) + "  " + value, tone(percent), true};
}
}  // namespace

std::string ResourceReport::blocks(const std::deque<double>& values) {
  static const char* kBlocks[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
  std::string out;
  for (const double v : values) out += kBlocks[std::clamp(static_cast<int>(v / 100.0 * 7.999), 0, 7)];
  return out;
}

std::string ResourceReport::bar(double percent, int width) {
  const int full = std::clamp(static_cast<int>(percent / 100.0 * width + 0.5), 0, width);
  std::string out;
  for (int i = 0; i < width; ++i) out += i < full ? "█" : "░";
  return out;
}

srf_viz::core::Lines ResourceReport::lines() const {
  const ResourceSample& s = sample_;
  srf_viz::core::Lines lines;
  lines.push_back({s.host + "  " + s.message + (stale_ ? "  끊김" : ""), stale_ ? Tone::Error : s.level >= 1 ? Tone::Warn : Tone::Good, true});
  lines.push_back({""});
  if (s.cpu >= 0) lines.push_back(gauge("CPU", s.cpu, number(s.cpu) + " %"));
  if (!s.cores.empty()) {
    lines.push_back({"코어   " + blocks(std::deque<double>(s.cores.begin(), s.cores.end())) + "  " + std::to_string(s.cores.size()) + "개", tone(s.cpu)});
  }
  if (s.mem_percent >= 0) lines.push_back(gauge("RAM", s.mem_percent, number(s.mem_used_mb) + " / " + number(s.mem_total_mb) + " MB"));
  if (s.swap_total_mb > 0) {
    lines.push_back(gauge("Swap", 100.0 * s.swap_used_mb / s.swap_total_mb, number(s.swap_used_mb) + " / " + number(s.swap_total_mb) + " MB"));
  }
  if (s.has_gpu && s.gpu_percent >= 0) {
    lines.push_back(gauge("GPU", s.gpu_percent, number(s.gpu_percent) + " % · " + number(s.gpu_temperature) + "°C"));
    if (s.gpu_mem_total_mb > 0) {
      lines.push_back(gauge("VRAM", 100.0 * s.gpu_mem_used_mb / s.gpu_mem_total_mb, number(s.gpu_mem_used_mb) + " / " + number(s.gpu_mem_total_mb) + " MB"));
    }
  }
  lines.push_back({""});
  lines.push_back({"CPU 최근 60개  " + blocks(cpu_), Tone::Good});
  lines.push_back({"RAM 최근 60개  " + blocks(mem_), Tone::Warn});
  std::string detail;
  if (s.temperature >= 0) detail += "온도 " + number(s.temperature, "%.1f") + "°C";
  if (s.process_cpu >= 0) detail += " · 이 프로세스 CPU " + number(s.process_cpu, "%.1f") + "% (코어 1개=100)";
  if (s.process_rss_mb >= 0) detail += " · RSS " + number(s.process_rss_mb) + " MB";
  if (!s.load_avg.empty()) detail += " · load " + s.load_avg;
  if (s.has_gpu) detail += " · " + s.gpu_name;
  if (!detail.empty()) lines.push_back({detail, Tone::Dim});
  return lines;
}

}  // namespace srf_system_agent::viz
