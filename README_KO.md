[English](README.md) · 한국어

# srf-system-agent — 로봇 OS 위의 node: 상태, 명령, 터미널

`system_agent` node는 자기가 돌고 있는 머신(OS)을 돌본다. 이 머신(과 이 프로세스)의 **CPU, RAM, swap, 온도, load, GPU**를 주기적으로 `diagnostics`에 publish 한다. 센서와 로봇 상태가 각자 이 topic에 publish 하는 것과 같은 방식이라, 데이터가 viz의 Diagnostics 탭에 그대로 나온다. 전용 화면은 이 repo의 [`viz/`](#뷰어-플러그인)에 있는 `resources` 패널(web, TUI, Qt)이다. 또 머신에서 셸 명령과 PTY 터미널을 실행해 준다(`system/command`, `system/terminal/*`) — 웹 뷰어의 터미널이 이것을 쓴다.

[srf 패밀리](https://github.com/dooboostore-robotics/srf#the-srf-family)의 하나로, [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 위에 만든 static 라이브러리 하나, `srf_system_agent`(CMake target `srf_system_agent::srf_system_agent`)다. srf-engine에서 떼어 내면서 이름을 바꿨다(예전 이름은 `srf_engine::nodes::ResourceMonitor`, node `resource_monitor`).

```cpp
#include "srf_system_agent/nodes/system_agent_node.hpp"
srf_system_agent::SystemAgentNode agent(context, "diagnostics", /*period=*/1.0, /*terminal_idle_s=*/600.0);
```

| | |
|---|---|
| Node 이름 | `system_agent` |
| Publish | `diagnostics` (DiagnosticArray) — 항목 이름 `Resources`, `hardware_id` = 호스트 이름 |
| 주기 | 생성자 인자(기본 1초). GPU는 5번째 샘플마다 |
| 레벨 | WARN: CPU ≥ 90 %, RAM ≥ 90 %, 또는 온도 ≥ 80 °C. 메시지는 `cpu 45% mem 62% 67C` 같은 모양 |

## 값 (`status.values`)

`cpu_percent` · `cpu_cores_percent` (`"12,40,…"`) · `process_cpu_percent` (코어 하나 = 100; 스레드가 여럿이면 100을 넘는다) · `process_rss_mb` · `mem_percent` · `mem_used_mb` · `mem_total_mb` · `swap_used_mb` · `swap_total_mb` · `load_avg` (`"1min 5min 15min"`) · `temperature_c` (가장 높은 thermal zone) · `gpu_name` · `gpu_percent` · `gpu_mem_used_mb` · `gpu_mem_total_mb` · `gpu_temperature_c`

없는 값은 key가 빠진다(swap 없음, GPU 없음, …). 첫 샘플은 비교할 이전 CPU 값이 없어서 `cpu_*`가 빠진다.

## 읽는 쪽

`srf_system_agent::parse_resources(const srf_engine::msgs::DiagnosticArray&)`(`srf_system_agent/resources.hpp`)가 `Resources` 항목을 `ResourceSample`로 읽는다 — `viz/`의 Qt 패널과 터미널 패널이 이것을 쓰고, web 패널은 같은 key를 JS에서 읽는다.

값을 만드는 함수들도 `system_agent_node.hpp`에 public으로 있습니다: `run_command`(`system/command`가 실행하는 함수), `parse_proc_stat`, `cpu_percent`, `parse_meminfo`.

## 명령과 터미널

인증은 이 App의 토큰뿐이다: **그 토큰을 아는 사람은 누구나**, 다른 App을 거쳐서도 **셸을 쓸 수 있다.** 그래서 네트워크를 쓰면서 자기 토큰이 없는 App은 **셸을 주지 않는다**(`127.0.0.1`만 열어도 같다: 그 PC의 뷰어가 밖에서 온 명령을 넘긴다): `system/command`와 `system/terminal/*`를 만들지 않고, 까닭을 로그에 한 번 남기며, 뷰어는 터미널을 열 때 그 까닭을 보여 준다. 자원 표시(`diagnostics`)는 그대로다. 네트워크가 없는 App은 자기 프로세스만 부를 수 있으므로 그대로 있다. App 사이 통신은 암호화되지 않는다: 비밀번호는 믿는 망에서만 친다.

비밀값은 보이지 않게 한다: `system/command`는 명령의 길이와 종료 코드만 로그에 남긴다. 이름에 `TOKEN`, `KEY`, `PASSWORD`, `SECRET`이 든 환경 변수는 셸에 넘기지 않는다. 터미널 입출력은 이 App과 터미널을 연 App 사이에만 가고, `srf bag record -a`는 `system/terminal/*`를 담지 않는다. 실수로 보이는 것을 막는 것이지 셸을 가진 사람을 막는 것은 아니다: 같은 사용자의 셸은 엔진의 파일과 `/proc`을 읽을 수 있다.

| Service / topic | 요청 → 응답 |
|---|---|
| `system/command` | `{cmd, timeout_s=30}` → `{ok, exit_code, output (first 64 KB), ms, timed_out?, truncated?}`. `/bin/sh -c`로 실행한다. `timeout_s` 는 0.1–3600 으로 제한되고, 지나면 프로세스 그룹을 kill 한다 |
| `system/terminal/open` | `{cols, rows}` → `{ok, id, app}` — PTY 셸(`$HOME`에서 `$SHELL -l`, 없으면 `/bin/bash`, `/bin/sh`; `TERM=xterm-256color`). 동시에 8개까지; `cols` 10–500, `rows` 4–200 |
| `system/terminal/in` · `resize` · `close` | `{id, data}` · `{id, cols, rows}` · `{id}`. 입력은 topic `system/terminal/in`으로도 받는다(응답 없음; viz가 이것을 쓰고, open 응답의 `app`에게만 보낸다) |
| topic `system/terminal/out` | 40 ms마다 `{id, data}`, 셸이 끝나면 `{id, exit, reason?}`. 터미널을 연 App에게만 |

파라미터 `enable_diagnostics` · `enable_system_terminal_out` 으로 토픽을 실행 중에 끄고 켠다.

파라미터 `terminal_idle_s`(생성자 값이 기본값이고, 실행 중에 바꿀 수 있다): 그 시간 동안 입력이 없는 터미널은 닫힌다. 전송되는 문자열은 65535 바이트로 제한되므로 응답과 출력 조각은 그에 맞게 잘린다.

## 빌드

srf-engine을 이 repo 옆에 둔다(또는 `-DSRF_ENGINE_DIR=`를 준다. 둘 다 없으면 GitHub에서 한 번 받아 온다):

```bash
git clone https://github.com/dooboostore-robotics/srf-engine.git
git clone https://github.com/dooboostore-robotics/srf-system-agent.git && cd srf-system-agent
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure      # srf_system_agent_tests
```

내 프로젝트에서는 srf-engine 다음에: `add_subdirectory(../srf-system-agent srf_system_agent)`, 그리고 `target_link_libraries(my_robot PRIVATE srf_system_agent::srf_system_agent)`.

## 뷰어 플러그인

이 node용 패널은 여기 `viz/`에 있고(srf-nav와 같은 방식), srf-viz target이 있는 곳에서만 빌드된다:

| 뷰어 | Target | 등록 |
|---|---|---|
| Qt | `srf_system_agent::viz_qt` | `srf_system_agent::viz::register_qt_plugins(registry, {"resources"})` (`srf_system_agent_qt_plugins.hpp`) |
| Web | `srf_system_agent::viz_web` | `srf_system_agent::viz::register_web_plugins(registry, {"resources"})` — 패널, 웹 터미널, `system/*` RPC, `system/terminal/out` topic |
| 터미널 | `srf_system_agent::viz_tui` (`viz/tui/resources_plugin.hpp`) | `registry.add("resources", [] { return std::make_unique<srf_system_agent::viz::ResourcesTuiPlugin>(); })` |

앱 뷰어의 CMake에서(srf-viz 다음에): `add_subdirectory(<libs>/srf-system-agent ...)` — 라이브러리를 추가하면 `viz/`도 같이 들어온다 — 그다음 target을 링크한다. 패널은 `srf_system_agent::parse_resources`(`srf_system_agent/resources.hpp`)로 "Resources" 항목을 읽는다.

## 한계

- **Linux 와 macOS.** Linux 는 `/proc/stat`, `/proc/meminfo`, `/proc/self/*`, `/sys/class/thermal`을 읽고, macOS 는 Mach / sysctl 호출을 쓰며 `temperature_c` 가 없다.
- **NVIDIA GPU 전용**(`nvidia-smi`를 실행해서 파싱한다). 첫 시도가 실패하면 다시 시도하지 않는다(나중에 GPU를 꽂았다면 재시작한다).
- Raspberry Pi throttling 상태(`get_throttled`)는 아직 읽지 않는다.
- Qt Viz에서는 `VizModel`이 이름별 마지막 값을 들고 있어서 node가 죽은 뒤에도 마지막 값이 남는다(web과 TUI는 데이터 없이 4초가 지나면 "끊김"을 표시한다).

## 소스 위치

- [`include/srf_system_agent/nodes/system_agent_node.hpp`](include/srf_system_agent/nodes/system_agent_node.hpp) · [`src/nodes/system_agent_node.cpp`](src/nodes/system_agent_node.cpp)
- 테스트: [`tests/test_system_agent.cpp`](tests/test_system_agent.cpp)
