// Qt "명령 · 터미널" 독 (offscreen, 진짜 연결 건너의 로봇 둘): 명령은 확인 창이 이름을 댄 App 하나로만 간다 — 그 사이 ★ 가 바뀌어도.
//   로봇은 시험용이다: 셸도 명령도 돌리지 않고 온 것을 적기만 한다. 웹의 test_web.mjs 와 같은 차례
#include <QApplication>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_system_agent_qt_plugins.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_window.hpp"
#include "support/check.hpp"

namespace {
namespace msgs = srf_engine::msgs;
using Sent = std::vector<std::string>;

srf_engine::Context::Options options(const char* name) {
  srf_engine::Context::Options o;
  o.name = o.network.name = name, o.network.host = "127.0.0.1", o.network.port = 0, o.network.announce = false, o.network.security = false;
  return o;
}

std::mutex mutex;
Sent sent;  // "로봇 무엇"
std::atomic<int> slow{0};  // 셸을 여는 데 걸리는 시간 (ms)

struct Robot {
  explicit Robot(const char* name) : context(options(name)) {
    const auto got = [name = std::string(name)](const std::string& what) {
      std::lock_guard<std::mutex> lock(mutex);
      sent.push_back(name + " " + what);
    };
    node.create_service<msgs::String, msgs::String>("system/terminal/open", [this, got](const msgs::String&) {
      got("open");
      std::this_thread::sleep_for(std::chrono::milliseconds(slow));
      return msgs::String{R"({"ok":true,"id":1,"app":")" + srf_engine::net::app_tag(context.name(), context.id(), 16) + R"("})"};
    });
    node.create_service<msgs::String, msgs::String>("system/terminal/resize", [](const msgs::String&) { return msgs::String{R"({"ok":true})"}; });
    node.create_service<msgs::String, msgs::String>("system/terminal/close", [](const msgs::String&) { return msgs::String{R"({"ok":false})"}; });
    node.create_service<msgs::String, msgs::String>("system/command", [got](const msgs::String&) { got("command"); return msgs::String{R"({"ok":true,"output":""})"}; });
    node.subscribe<msgs::String>("system/terminal/in", [got](const msgs::String& message) {
      const std::string typed = (*srf_engine::Json::parse(message.data))["data"].as_string();
      got(typed.substr(0, typed.find('\r')));
    });
    node.create_timer(0.1, [this] { node.publish("odom", msgs::Odometry{}); });
  }
  srf_engine::Context context;
  srf_engine::Node node{context, "system_agent"};
};

template <class Pred>
bool until(Pred pred, int ms = 8000) {
  for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); std::chrono::steady_clock::now() < end; std::this_thread::sleep_for(std::chrono::milliseconds(5))) {
    QApplication::processEvents();
    if (pred()) return true;
  }
  return false;
}
// 그동안 로봇들에 온 것
Sent went() {
  (void)until([] { return false; }, 400);
  std::lock_guard<std::mutex> lock(mutex);
  return std::exchange(sent, {});
}
}  // namespace

TEST(qt_commands_go_to_the_app_of_the_question) {
  Robot a("robot_a"), b("robot_b");
  auto o = options("viz");
  for (auto* robot : {&a, &b}) o.network.add_server("127.0.0.1", robot->context.peer_network()->port());
  srf_engine::Context viz(o);
  srf_viz::qt::VizWindow window(viz);
  window.model().prefer_targets({}, "");
  srf_viz::qt::VizPluginRegistry registry;
  srf_system_agent::viz::register_qt_plugins(registry, {"resources"});
  window.load_plugins(registry, {"resources"});
  window.show();
  const auto star = [&](const std::string& name) { window.model().set_focus_robot(name); };
  const auto find = [&](const QString& start) -> QPushButton* {
    for (auto* one : window.findChildren<QPushButton*>()) if (one->text().startsWith(start)) return one;
    return nullptr;
  };
  // 누르고 확인 창에 답한다. meanwhile: 창이 떠 있는 동안. 돌려주는 것: 창의 글
  const auto press = [&](const QString& label, bool yes = true, const std::function<void()>& meanwhile = [] {}) {
    QString asked;
    QTimer::singleShot(0, &window, [&] {
      auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (box == nullptr) return;
      asked = box->text();
      meanwhile();
      box->button(yes ? QMessageBox::Yes : QMessageBox::No)->click();
    });
    find(label)->click();
    return asked;
  };
  CHECK(until([&] { return window.model().robots().size() == 2 && window.model().app_label("robot_a") != "robot_a" && window.model().app_label("robot_b") != "robot_b"; }));
  const QString on_a = "Runs on: " + QString::fromStdString(window.model().app_label("robot_a")) + "\n", on_b = "Runs on: " + QString::fromStdString(window.model().app_label("robot_b")) + "\n";
  const auto toggle = [&](const QString& text) { return until([&] { return find("Open terminal") != nullptr ? find("Open terminal")->text() == text : find("Close terminal")->text() == text; }, 3000); };

  // 셸이 없고, 확인 창이 떠 있는 동안 ★ 가 바뀐다
  star("robot_a");
  CHECK(press("Restart the engine", true, [&] { star("robot_b"); }).startsWith(on_a));
  CHECK((went() == Sent{"robot_a open", "robot_a command"}));
  CHECK(toggle("Close terminal (" + QString::fromStdString(window.model().app_label("robot_a")) + ")"));

  // 셸은 A 에, ★ 는 B
  for (const char* label : {"Reboot", "Power off", "Restart the engine"}) CHECK(press(label).startsWith(on_a));
  auto three = went();  // 입력은 토픽, 명령은 서비스라 서로의 차례는 정해지지 않는다
  std::sort(three.begin(), three.end());
  CHECK((three == Sent{"robot_a command", "robot_a sudo reboot", "robot_a sudo shutdown -h now"}));
  for (const char* label : {"Reboot", "Power off", "Restart the engine"}) (void)press(label, false);
  CHECK(went().empty());
  star("robot_a");
  CHECK(toggle("Close terminal"));
  star("robot_b");

  // 닫고 B 에 여는 사이 ★ 가 A 로
  find("Close terminal")->click();
  CHECK(toggle("Open terminal"));
  slow = 400;
  CHECK(press("Restart the engine").startsWith(on_b));
  star("robot_a");
  CHECK(press("Reboot").startsWith(on_b));
  (void)until([] { return false; }, 800);
  auto last = went();
  std::sort(last.begin(), last.end());
  CHECK((last == Sent{"robot_b command", "robot_b open", "robot_b sudo reboot"}));
}

int main(int argc, char** argv) {
  setenv("LC_ALL", "C", 1);
  setenv("XDG_CONFIG_HOME", "/tmp/srf_system_agent_viz_qt_tests_config", 1);  // 사용자의 설정 (~/.config/srf/viz.conf) 을 안 쓴다
  setenv("QT_QPA_PLATFORM", "offscreen", 1);
  QApplication app(argc, argv);
  return srf_viz::testing::run_all(argc > 1 ? argv[1] : "") == 0 ? 0 : 1;
}
