// 자원 화면 시험: 진짜 diagnostics "Resources" 항목 → 막대 · 기록 · 상태바 칸
#include <chrono>
#include <thread>

#include "tui/resources_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

SRF_TEST(resources_screen_shows_gauges_history_and_state) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<srf_system_agent::viz::ResourcesTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);

  drive.press("p");  // 탭 글자 = 바로 그 탭
  CHECK(drive.shows("Main › Resources (CPU · RAM · GPU)"));
  CHECK(drive.shows("Resources: none"));

  msgs::DiagnosticStatus status;
  status.name = "Resources";
  status.message = "OK";
  status.hardware_id = "pc1";
  status.values = {{"host", "pc1"}, {"cpu_percent", "95"}, {"mem_percent", "50"}, {"mem_used_mb", "4000"}, {"mem_total_mb", "8000"}};
  msgs::DiagnosticArray array;
  array.status = {status};
  for (int i = 0; i < 100 && !drive.shows("4000 / 8000 MB"); ++i) {
    robot.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
    std::this_thread::sleep_for(10ms);
    drive.draw();
  }
  CHECK(drive.shows("4000 / 8000 MB"));
  CHECK(drive.shows("95%"));
  CHECK(drive.shows("·█  highest 95%"));    // 최근 기록: 95 % → 맨 위 칸
  CHECK(drive.shows("CPU 95% RAM 50%"));    // 상태바 칸
}
