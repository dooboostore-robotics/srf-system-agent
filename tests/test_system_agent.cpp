// Moved from srf-engine's test_nodes.cpp along with the node (was ResourceMonitor).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/service.hpp"
#include "srf_engine/time/time.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_system_agent/nodes/system_agent_node.hpp"
#include "srf_system_agent/resources.hpp"
#include "core/terminal_text.hpp"

#include "test_framework.hpp"

SRF_TEST(system_agent_cpu_percent_from_proc_stat) {
  using namespace srf_system_agent;
  // user nice system idle iowait irq softirq steal
  const auto before = parse_proc_stat("cpu  100 0 100 700 100 0 0 0 0 0\ncpu0 50 0 50 350 50 0 0 0 0 0\ncpu1 50 0 50 350 50 0 0 0 0 0\nintr 1\n");
  const auto after = parse_proc_stat("cpu  200 0 200 750 150 0 0 0 0 0\ncpu0 100 0 100 375 75 0 0 0 0 0\ncpu1 100 0 100 375 75 0 0 0 0 0\nintr 2\n");
  CHECK_EQ(static_cast<std::size_t>(3), before.size());  // 전체 + 코어 2
  // 전체: total +300, idle(+iowait) +100 → busy 200 → 66.7 %
  CHECK_NEAR(66.67, cpu_percent(before[0], after[0]), 0.01);
  CHECK_NEAR(0.0, cpu_percent(after[0], after[0]), 1e-9);  // 시간이 안 흘렀으면 0
}

SRF_TEST(system_agent_parses_meminfo) {
  const auto mem = srf_system_agent::parse_meminfo("MemTotal:  4096000 kB\nMemFree: 100 kB\nMemAvailable:  1024000 kB\nSwapTotal: 2048000 kB\nSwapFree: 2048000 kB\n");
  CHECK_NEAR(4000.0, mem.total_mb, 1e-6);
  CHECK_NEAR(1000.0, mem.available_mb, 1e-6);
  CHECK_NEAR(2000.0, mem.swap_total_mb, 1e-6);
  CHECK_NEAR(2000.0, mem.swap_free_mb, 1e-6);
}

SRF_TEST(system_agent_publishes_resources_diagnostics) {
  auto time_source = std::make_shared<srf_engine::SimulatedTimeSource>();
  srf_engine::Context::Options options;
  options.time_source = time_source;
  srf_engine::Context context(options);
  std::vector<srf_engine::msgs::DiagnosticStatus> got;
  auto subscription = context.topics().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics", [&](const srf_engine::msgs::DiagnosticArray& array) { for (const auto& s : array.status) got.push_back(s); });
  srf_system_agent::SystemAgentNode monitor(context, "diagnostics", 0.1);
  time_source->set(0.1);  // 첫 샘플: CPU 비교 대상이 아직 없다
  time_source->set(0.2);  // 둘째부터 cpu 값이 나온다
  CHECK(got.size() >= 2);
  const auto& status = got.back();
  CHECK_EQ(std::string("Resources"), status.name);
  bool has_mem = false, has_cpu = false;
  for (const auto& kv : status.values) {
    has_mem = has_mem || kv.key == "mem_percent";
    has_cpu = has_cpu || kv.key == "cpu_percent";
  }
#ifdef __linux__
  CHECK(has_mem);
  CHECK(has_cpu);
#endif
  // viz(TUI · Qt)가 쓰는 파서: 노드가 낸 항목을 그대로 읽는다
  const auto sample = srf_system_agent::parse_resources(srf_engine::msgs::DiagnosticArray{{}, {status}});
  CHECK(sample.has_value());
  CHECK_EQ(status.hardware_id, sample->host);
#ifdef __linux__
  CHECK(sample->mem_percent > 0 && sample->mem_total_mb > 0);
  CHECK(!sample->cores.empty());
#endif
  // 실행 중에 끄고 켜기
  monitor.set_parameter("enable_diagnostics", false);
  got.clear();
  time_source->set(0.3);
  time_source->set(0.4);
  CHECK(got.empty());
  monitor.set_parameter("enable_diagnostics", true);
  time_source->set(0.5);
  CHECK(!got.empty() && got.back().name == "Resources");
  CHECK(context.parameters().declared("system_agent").count("enable_system_terminal_out") == 1);
}

SRF_TEST(system_command_exit_code_timeout_and_truncation) {
  using srf_system_agent::run_command;
  const auto done = run_command("echo hi; echo err >&2; exit 3", 5.0);
  CHECK_EQ(3, done.exit_code);
  CHECK_EQ(std::string("hi\nerr\n"), done.output);
  CHECK(!done.timed_out && !done.truncated);
  const auto slow = run_command("sleep 5", 0.3);
  CHECK(slow.timed_out);
  CHECK(slow.ms < 2000.0);
  const auto big = run_command("head -c 100000 /dev/zero | tr '\\0' a", 5.0, 1000);
  CHECK_EQ(static_cast<std::size_t>(1000), big.output.size());
  CHECK(big.truncated);
  CHECK_EQ(0, big.exit_code);
#ifdef __linux__
  int leak[2];
  CHECK_EQ(0, pipe(leak));  // CLOEXEC 아닌 fd (엔진의 소켓처럼) 가 셸에 새지 않는다
  const auto fds = run_command("[ -e /proc/$$/fd/" + std::to_string(leak[0]) + " ] && echo leaked || echo clean", 5.0);
  CHECK_EQ(std::string("clean\n"), fds.output);
  close(leak[0]);
  close(leak[1]);
#endif
  {  // 서비스 응답도 선 위 문자열 한계 (65535) 안으로 — 넘으면 잘려 JSON 이 깨진다
    srf_engine::Context context;
    srf_system_agent::SystemAgentNode monitor(context, "diagnostics", 1.0);
    const auto reply = context.services().call<srf_engine::msgs::String, srf_engine::msgs::String>(
        "system/command", srf_engine::msgs::String{R"({"cmd":"head -c 100000 /dev/zero | tr '\\0' '\\033'"})"});
    CHECK(reply.data.size() < 65535);
    const auto json = srf_engine::Json::parse(reply.data);
    CHECK(json.has_value() && (*json)["truncated"].as_bool());
  }
  const auto background = run_command("sleep 3 & echo started", 5.0);  // 뒤로 돌린 자식이 출력 파이프를 쥐고 있어도 sh 가 끝나면 돌아온다
  CHECK(background.ms < 1500.0);
  CHECK_EQ(std::string("started\n"), background.output);
}

SRF_TEST(system_terminal_echo_read_close_and_idle) {
  auto time_source = std::make_shared<srf_engine::SimulatedTimeSource>();
  srf_engine::Context::Options options;
  options.time_source = time_source;
  srf_engine::Context context(options);
  std::mutex mutex;
  std::map<int, std::string> output;
  std::map<int, srf_engine::Json> exits;
  std::size_t biggest = 0;  // 출력 메시지 하나의 최대 바이트
  auto subscription = context.topics().subscribe<srf_engine::msgs::String>("system/terminal/out", [&](const srf_engine::msgs::String& message) {
    const auto json = srf_engine::Json::parse(message.data);
    std::lock_guard<std::mutex> lock(mutex);
    biggest = std::max(biggest, message.data.size());
    const int id = static_cast<int>((*json)["id"].as_int());
    if (json->contains("exit")) exits[id] = *json; else output[id] += (*json)["data"].as_string();
  }, srf_engine::QOS_KEEP_ALL);  // 큰 출력은 한 번에 여러 조각 — 버리지 않게 (viz-web 도 깊게 받는다)
  // 유휴 종료 30 s 로 에코 · 읽기 · 큰 출력을 본다: 200 kB 가 pty 로 오는 데 1 초 넘게 걸릴 수 있어, 1 s 로 두면 출력 중간에 닫혔다.
  // 유휴 종료 자체는 아래에서 파라미터 terminal_idle_s 를 1 s 로 바꿔 본다
  srf_system_agent::SystemAgentNode monitor(context, "diagnostics", 1.0, 30.0);
  const auto call = [&](const std::string& name, const std::string& body) {
    return *srf_engine::Json::parse(context.services().call<srf_engine::msgs::String, srf_engine::msgs::String>("system/terminal/" + name, srf_engine::msgs::String{body}).data);
  };
  double t = 0;
  const auto wait_for = [&](const std::function<bool()>& done) {
    for (int i = 0; i < 200; ++i) {
      time_source->set(t += 0.05);
      { std::lock_guard<std::mutex> lock(mutex); if (done()) return true; }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
  };
  const auto opened = call("open", R"({"cols":100,"rows":30})");
  CHECK(opened["ok"].as_bool());
  const int id = static_cast<int>(opened["id"].as_int());
  CHECK(call("in", R"({"id":)" + std::to_string(id) + R"(,"data":"echo hi$((40+2))\n"})")["ok"].as_bool());
  CHECK(wait_for([&] { return output[id].find("hi42") != std::string::npos; }));
  call("in", R"({"id":)" + std::to_string(id) + R"(,"data":"read x; echo got-$x\n"})");
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  call("in", R"({"id":)" + std::to_string(id) + R"(,"data":"abc\n"})");
  CHECK(wait_for([&] { return output[id].find("got-abc") != std::string::npos; }));
  // viz 는 입력을 토픽으로 보낸다 (응답 없음)
  context.topics().publish<srf_engine::msgs::String>("system/terminal/in", srf_engine::msgs::String{R"({"id":)" + std::to_string(id) + R"(,"data":"echo topic$((6*7))\n"})"});
  CHECK(wait_for([&] { return output[id].find("topic42") != std::string::npos; }));
  // 큰 출력은 선 위 문자열 한계 (65535) 안의 조각으로 나뉘어 빠짐없이 온다
  call("in", R"({"id":)" + std::to_string(id) + R"(,"data":"head -c 200000 /dev/zero | tr '\\0' a; echo; echo big-$((1+1))-done\n"})");
  CHECK(wait_for([&] { return output[id].find("big-2-done") != std::string::npos; }));  // 입력 메아리에는 없는 글자 — 명령이 끝났다
  const auto as = std::count(output[id].begin(), output[id].end(), 'a');
  if (as < 200000) std::printf("    'a' %ld 개만 왔다\n", static_cast<long>(as));
  CHECK(as >= 200000);
  CHECK(biggest < 65535);
  CHECK(call("resize", R"({"id":)" + std::to_string(id) + R"(,"cols":120,"rows":40})")["ok"].as_bool());
  CHECK(call("close", R"({"id":)" + std::to_string(id) + "}")["ok"].as_bool());
  CHECK(wait_for([&] { return exits.count(id) != 0; }));
  CHECK_EQ(std::string("close"), exits[id]["reason"].as_string());
  CHECK(!call("in", R"({"id":)" + std::to_string(id) + R"(,"data":"x"})")["ok"].as_bool());  // 닫힌 id
  // 입력이 없으면 (terminal_idle_s = 1) 닫힌다
  context.parameters().set("system_agent", "terminal_idle_s", srf_engine::ParamValue{1.0});
  const int idle = static_cast<int>(call("open", "{}")["id"].as_int());
  CHECK(wait_for([&] { return exits.count(idle) != 0; }));
  CHECK_EQ(std::string("idle"), exits[idle]["reason"].as_string());
}


SRF_TEST(parse_resources_reads_all_keys) {
  srf_engine::msgs::DiagnosticStatus status;
  status.name = "Resources";
  status.hardware_id = "pak";
  status.level = 1;
  status.message = "cpu 91%";
  status.values = {{"cpu_percent", "91.5"}, {"cpu_cores_percent", "100,50,0"}, {"mem_percent", "60.0"}, {"mem_used_mb", "2400"},
                   {"mem_total_mb", "4000"}, {"gpu_name", "RTX"}, {"gpu_percent", "7"}, {"load_avg", "1 2 3"}};
  srf_engine::msgs::DiagnosticArray array;
  array.status = {srf_engine::msgs::DiagnosticStatus{}, status};  // 다른 항목이 섞여 있어도
  const auto sample = srf_system_agent::parse_resources(array);
  CHECK(sample.has_value());
  CHECK_NEAR(91.5, sample->cpu, 1e-9);
  CHECK_EQ(static_cast<std::size_t>(3), sample->cores.size());
  CHECK_NEAR(50.0, sample->cores[1], 1e-9);
  CHECK(sample->has_gpu);
  CHECK_NEAR(7.0, sample->gpu_percent, 1e-9);
  CHECK_NEAR(-1.0, sample->swap_total_mb, 1e-9);  // 없는 값
  CHECK_EQ(std::string("1 2 3"), sample->load_avg);
  CHECK_EQ(1, sample->level);
  CHECK(!srf_system_agent::parse_resources(srf_engine::msgs::DiagnosticArray{}).has_value());
}

// ---- 비밀값이 보이지 않는다 · 토큰 없이는 셸을 주지 않는다 ----
namespace {

using srf_engine::Json;
using srf_engine::msgs::String;

bool wait_until(const std::function<bool()>& done, double seconds = 10.0) {
  for (int i = 0; i < seconds * 50; ++i) {
    if (done()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return done();
}

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path);
  return {std::istreambuf_iterator<char>(in), {}};
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// 토픽 하나에서 받은 글을 모두 잇는다. Context 보다 먼저 만든다 (Context 의 스레드가 마지막까지 부른다)
struct Heard {
  std::mutex mutex;
  std::string text;
  srf_engine::Subscription<String> subscription;
  void listen(srf_engine::Context& context, const std::string& topic) {
    subscription = context.topics().subscribe<String>(topic, [this](const String& message) {
      std::lock_guard<std::mutex> lock(mutex);
      text += message.data;
    }, srf_engine::QOS_KEEP_ALL);
  }
  std::string get() {
    std::lock_guard<std::mutex> lock(mutex);
    return text;
  }
};

const std::string kKey = srf_engine::net::new_secret_key();  // 시험의 App 들이 같이 쓴다

srf_engine::Context::Options network_app(const std::string& name, bool keyed, bool listen, std::uint16_t server = 0) {
  srf_engine::Context::Options options;
  options.name = name;
  options.network.announce = false;
  options.network.security = keyed;
  if (keyed) options.network.secret_key = kKey;
  if (listen) options.network.host = "127.0.0.1";
  if (keyed) {
    options.network.add_client("/.*/", srf_engine::net::public_key_of(kKey));
    for (const char* other : {"viewer", "spy"}) if (name != other) options.network.add_app(other, srf_engine::net::public_key_of(kKey));
  }
  if (server != 0) options.network.add_server("127.0.0.1", server, keyed ? srf_engine::net::public_key_of(kKey) : "");
  return options;
}

}  // namespace

SRF_TEST(shells_do_not_inherit_secret_environment) {
  setenv("SRF_TEST_TOKEN", "s3cret-token", 1);
  setenv("OPENAI_API_KEY", "s3cret-key", 1);
  setenv("srf_test_password", "s3cret-password", 1);
  setenv("SRF_TEST_SECRET", "s3cret-secret", 1);
  setenv("SRF_TEST_PLAIN", "plain-value", 1);
  const auto env = srf_system_agent::run_command("env", 5.0);
  CHECK(has(env.output, "plain-value"));
  CHECK(!has(env.output, "s3cret"));

  Heard out;
  srf_engine::Context context;
  out.listen(context, "system/terminal/out");
  srf_system_agent::SystemAgentNode agent(context);
  const auto opened = Json::parse(context.services().call<String, String>("system/terminal/open", String{"{}"}).data);
  const std::string id = std::to_string((*opened)["id"].as_int());
  context.services().call<String, String>("system/terminal/in", String{R"({"id":)" + id + R"(,"data":"env; echo end$((40+2))\n"})"});
  CHECK(wait_until([&] { return has(out.get(), "end42"); }));
  CHECK(has(out.get(), "plain-value"));
  CHECK(!has(out.get(), "s3cret"));
  for (const char* name : {"SRF_TEST_TOKEN", "OPENAI_API_KEY", "srf_test_password", "SRF_TEST_SECRET", "SRF_TEST_PLAIN"}) unsetenv(name);
}

SRF_TEST(system_command_log_has_no_command_text) {
  std::string log;
  srf_engine::Context context;
  auto subscription = context.topics().subscribe<srf_engine::msgs::Log>("rosout", [&](const srf_engine::msgs::Log& line) { log += line.msg + "\n"; }, srf_engine::QOS_KEEP_ALL);
  std::vector<srf_engine::msgs::ServiceEvent> events;
  auto calls = context.topics().subscribe<srf_engine::msgs::ServiceEvent>("system/command/_service_event", [&](const srf_engine::msgs::ServiceEvent& event) { events.push_back(event); }, srf_engine::QOS_KEEP_ALL);
  srf_system_agent::SystemAgentNode agent(context);
  context.services().call<String, String>("system/command", String{R"({"cmd":"echo s3cret-password >/dev/null; exit 7"})"});
  CHECK_EQ(2u, events.size());  // 불렸다는 것은 알리지만 내용은 없다
  for (const auto& event : events) CHECK(event.contents == srf_engine::msgs::ServiceEvent::WITHHELD && event.data.empty());
  CHECK(has(log, "명령 39 바이트"));
  CHECK(has(log, "exit 7"));
  CHECK(!has(log, "s3cret"));
}

// 터미널 입출력은 로봇과 터미널을 연 App 사이에만 간다: 같은 로봇에 붙어 두 토픽을 구독한 App 도 못 본다
SRF_TEST(terminal_topics_reach_only_the_robot_and_the_opener) {
  Heard out, spy_in, spy_out, marker;
  auto robot_options = network_app("robot", true, true);
  robot_options.network.relay.enabled = true;  // viewer 와 spy 를 잇는다
  srf_engine::Context robot(robot_options);
  srf_system_agent::SystemAgentNode agent(robot);
  srf_engine::Context viewer(network_app("viewer", true, false, robot.peer_network()->port()));
  srf_engine::Context spy(network_app("spy", true, false, robot.peer_network()->port()));
  out.listen(viewer, "system/terminal/out");
  spy_in.listen(spy, "system/terminal/in");
  spy_out.listen(spy, "system/terminal/out");
  marker.listen(spy, "marker");
  std::string reply;
  CHECK(wait_until([&] {
    try {
      reply = viewer.services().call<String, String>("system/terminal/open", String{"{}"}).data;
      return true;
    } catch (const std::exception&) {  // 아직 붙는 중
      return false;
    }
  }));
  const auto opened = Json::parse(reply);
  CHECK((*opened)["ok"].as_bool());
  const auto app = srf_engine::net::parse_app((*opened)["app"].as_string());
  CHECK(app.matches(robot.id()));
  const std::string id = std::to_string((*opened)["id"].as_int());
  viewer.topics().publish<String>("system/terminal/in", String{R"({"id":)" + id + R"(,"data":"echo s3cret-$((40+2))\n"})"}, srf_engine::QOS_KEEP_ALL, app);
  CHECK(wait_until([&] { return has(out.get(), "s3cret-42"); }));
  // spy 가 붙어 있고 늦게 오는 것이 없는지: 보통 토픽은 두 쪽에서 모두 온다
  CHECK(wait_until([&] {
    robot.topics().publish<String>("marker", String{"from-robot "});
    viewer.topics().publish<String>("marker", String{"from-viewer "});
    return has(marker.get(), "from-robot") && has(marker.get(), "from-viewer");
  }));
  CHECK_EQ(std::string(), spy_in.get());
  CHECK_EQ(std::string(), spy_out.get());
}

// 다른 App 이 붙을 수 있는데 (listen · 나가는 연결) 보안을 껐으면 셸을 내지 않는다. 자원 표시는 그대로
SRF_TEST(no_shell_with_security_off) {
  const auto offers_shell = [](srf_engine::Context& context) {
    struct Seen {
      std::atomic<int> diagnostics{0};
      std::mutex mutex;
      std::string log;
    };
    const auto seen = std::make_shared<Seen>();  // 구독이 같이 쥔다: Context 가 이 람다보다 오래 산다
    context.topics().subscribe<srf_engine::msgs::Log>("rosout", [seen](const srf_engine::msgs::Log& message) {
      std::lock_guard<std::mutex> lock(seen->mutex);
      seen->log += message.msg;
    }, srf_engine::QOS_KEEP_ALL);
    context.topics().subscribe<srf_engine::msgs::DiagnosticArray>("diagnostics", [seen](const srf_engine::msgs::DiagnosticArray& array) {
      for (const auto& status : array.status) if (status.name == "Resources") ++seen->diagnostics;
    });
    srf_system_agent::SystemAgentNode agent(context, "diagnostics", 0.05);
    const bool command = context.services().has_service("system/command");
    CHECK_EQ(command, context.services().has_service("system/terminal/open"));
    CHECK_EQ(command, context.services().has_service("system/terminal/in"));
    CHECK(wait_until([&] { return seen->diagnostics > 0; }));
    std::lock_guard<std::mutex> lock(seen->mutex);
    CHECK_EQ(command, !has(seen->log, srf_engine::i18n::english(srf_system_agent::SHELL_NEEDS_CLIENTS)));  // 까닭과 켜는 법을 알린다
    return command;
  };
  srf_engine::Context alone;
  CHECK(offers_shell(alone));  // 네트워크가 없다: 밖에서 못 부른다
  srf_engine::Context open_listen(network_app("a", false, true));
  CHECK(!offers_shell(open_listen));  // 127.0.0.1 만 열어도 — 이 PC 의 viz 가 밖의 명령을 중계한다
  srf_engine::Context::Options unsaid;
  unsaid.network.host = "127.0.0.1", unsaid.network.announce = false;
  srf_engine::Context by_default(unsaid);
  CHECK(!offers_shell(by_default));  // 말이 없으면 끔이다
  srf_engine::Context open_dial(network_app("b", false, false, open_listen.peer_network()->port()));
  CHECK(!offers_shell(open_dial));  // 나가는 연결로도 명령이 들어온다
  auto middle = network_app("m", true, true);
  middle.network.relay.enabled = true;
  srf_engine::Context hub(middle);
  auto robot = network_app("d", true, true, hub.peer_network()->port());
  robot.network.clients = {{{"c"}, {srf_engine::net::public_key_of(kKey)}}};
  srf_engine::Context behind(robot);
  srf_system_agent::SystemAgentNode agent(behind);
  auto unlisted = network_app("e", true, false, hub.peer_network()->port());
  unlisted.network.add_app("d", srf_engine::net::public_key_of(kKey));
  srf_engine::Context outside(unlisted);
  srf_engine::Node stranger(outside, "stranger");
  bool refused = false;
  for (int i = 0; i < 100 && !refused; ++i) {  // 가운데 App 을 거쳐 들어온, 목록에 없는 App 의 호출은 거절된다
    try {
      (void)stranger.call_service<srf_engine::msgs::String, srf_engine::msgs::String>("system/command", srf_engine::msgs::String{"{\"cmd\":\"true\"}"});
      break;
    } catch (const std::exception& error) {
      refused = has(error.what(), "이 App 을 받지 않는다");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  CHECK(refused);
  srf_engine::Context listed(network_app("c", true, true));
  CHECK(offers_shell(listed));
}

#ifdef __linux__
// 다시 켜기: 가짜 엔진 (비밀이 환경과 명령줄에) 을 끄고 같은 환경 · 명령줄로 다시 켠다. 화면에 찍히는 글에는 비밀이 없다
SRF_TEST(restart_engine_keeps_the_token_and_does_not_show_it) {
  const std::string js = read_file(SRF_SYSTEM_AGENT_SOURCE_DIR "/viz/web/www/plugins/resources.js");
  std::string web;  // web 의 RESTART_ENGINE: 문자열 조각들을 이어 푼다
  const auto begin = js.find("const RESTART_ENGINE = ");
  bool quoted = false;
  for (std::size_t i = begin; i < js.size() && (quoted || js[i] != ';'); ++i) {
    if (js[i] == '"') quoted = !quoted;
    else if (quoted) web += js[i] == '\\' ? js[++i] : js[i];
  }
  CHECK_EQ(std::string(srf_system_agent::viz::RESTART_ENGINE), web);

  const auto dir = std::filesystem::temp_directory_path() / ("srf_restart_test_" + std::to_string(getpid()));
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "command") << web;
  std::ofstream(dir / "engine.sh") << "cd " << dir.string() << R"sh(
echo "$SRF_TEST_TOKEN $*" >>runs; echo $$ >pid
[ "$(wc -l <runs)" = 1 ] && env -u SRF_TEST_TOKEN /bin/sh -c "$(cat command)" >shown 2>&1
for i in $(seq 100); do sleep 0.1; done
)sh";
  CHECK_EQ(0, std::system(("SRF_TEST_TOKEN=s3cret-env bash " + (dir / "engine.sh").string() + " --token s3cret-arg >" + (dir / "log").string() + " 2>&1 &").c_str()));
  const std::string once = "s3cret-env --token s3cret-arg\n";
  CHECK(wait_until([&] { return read_file(dir / "runs") == once + once; }));
  const std::string shown = read_file(dir / "shown");
  CHECK(has(shown, "Engine pid "));
  CHECK(!has(shown, "s3cret"));
  CHECK_EQ(0, std::system(("kill $(cat " + (dir / "pid").string() + ")").c_str()));
  std::filesystem::remove_all(dir);
}
#endif

SRF_TEST(saved_command_buttons_warn_about_passwords) {  // web 과 Qt 가 같은 문구
  for (const char* path : {"/viz/web/www/plugins/resources.js", "/viz/qt/terminal_panel.cpp"})
    CHECK(has(read_file(std::string(SRF_SYSTEM_AGENT_SOURCE_DIR) + path), "srf-system-agent.common.do_not_put_in_passwords"));
}
