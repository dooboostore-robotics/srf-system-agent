// Moved from srf-engine's test_nodes.cpp along with the node (was ResourceMonitor).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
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
