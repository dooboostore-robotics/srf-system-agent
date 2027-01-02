#include "tui/resources_plugin.hpp"

#include <algorithm>
#include <utility>

#include "core/resource_monitor.hpp"
#include "core/resource_report.hpp"
#include "tui/resources_page.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/bars/state/text_state.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

namespace srf_system_agent::viz {

namespace core = srf_viz::core;
namespace tui = srf_viz::tui;

ResourcesTuiPlugin::ResourcesTuiPlugin(std::string menu_key) : menu_key_(std::move(menu_key)) {}
ResourcesTuiPlugin::~ResourcesTuiPlugin() = default;

void ResourcesTuiPlugin::install(tui::App& app) {
  app.add_lang(SRF_SYSTEM_AGENT_LANG);
  monitor_ = std::make_unique<ResourceMonitor>(app.store());
  const ResourceMonitor& monitor = *monitor_;
  app.navigator().route("resources", [&monitor](const core::Params&) { return std::make_unique<ResourcesPage>(monitor); });
  app.window().state_bar().add<tui::TextState>(
      1,
      [&monitor] {
        const auto s = monitor.sample();
        if (!s || s->cpu < 0) return std::string();  // 빈 글 = 칸 안 보임
        return "CPU " + std::to_string(static_cast<int>(s->cpu)) + "% RAM " + std::to_string(static_cast<int>(std::max(0.0, s->mem_percent))) + "%";
      },
      [&monitor] {
        const auto s = monitor.sample();
        const double top = s ? std::max(s->cpu, s->mem_percent) : 0.0;
        return monitor.stale() || top >= 90 ? core::Tone::Error : top >= 70 ? core::Tone::Warn : core::Tone::Normal;
      },
      [&app] { app.window().navigate("resources"); },
      [&monitor]() -> tui::Lines {  // 개요: 막대 둘
        const auto s = monitor.sample();
        if (!s || s->cpu < 0) return {};
        return {ResourceReport::gauge("CPU", s->cpu), ResourceReport::gauge("RAM", s->mem_percent)};
      });
  app.window().main_menu().add<tui::GoMenu>(menu_key_, srf_viz::i18n::tr_later("srf-system-agent.resources.resources_cpu_ram_gpu"), app.window(), [&app] { return app.navigator().make("resources"); });
}

}  // namespace srf_system_agent::viz
