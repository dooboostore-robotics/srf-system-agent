English · [한국어](README_KO.md)

# srf-system-agent — the node on the robot's OS: status, commands, terminal

**Hot, busy, out of memory: the robot tells you.** One node that watches the computer inside the robot, and gives you a terminal on it. [See it on the site](https://dooboostore-robotics.github.io/package/srf-system-agent).

```mermaid
flowchart LR
    OS["this machine<br/>CPU · RAM · GPU"] --> N["system_agent"]
    N -- "diagnostics<br/>item Resources" --> V["viewer panel<br/>resources"]
    V -- "system/command" --> N
    V -- "system/terminal/open<br/>in · resize · close" --> N
    N -- "system/terminal/out" --> V
    N --> C["/bin/sh -c"]
    N --> P["PTY shells<br/>up to 8"]
```

| Every second | A terminal from afar | Only for those you list |
|---|---|---|
| CPU, memory, temperature, load and GPU on `diagnostics`, with a warning when it gets tight. | Open a shell on the robot from a viewer, without SSH. | The shell exists only on a network with security on, for the Apps in `network.clients`. |

## Try it: this computer, now

Two readings, one second apart, on the laptop where this was written:

```text
cpu 61 %, memory 29 %, 58 C
cpu 58 %, memory 30 %, 58 C
```

```cpp
#include <cstdio>
#include <thread>
#include "srf_system_agent/nodes/system_agent_node.hpp"
#include "srf_system_agent/resources.hpp"

int main() {
  srf_engine::Context context;
  srf_engine::Node viewer(context, "viewer");
  using srf_engine::msgs::DiagnosticArray;
  viewer.subscribe<DiagnosticArray>("diagnostics", [](const DiagnosticArray& array) {
    const auto now = srf_system_agent::parse_resources(array);
    if (now && now->cpu >= 0)
      std::printf("cpu %.0f %%, memory %.0f %%, %.0f C\n", now->cpu, now->mem_percent,
                  now->temperature);
  });
  srf_system_agent::SystemAgentNode agent(context, "diagnostics", /*period=*/1.0);
  std::this_thread::sleep_for(std::chrono::milliseconds(3500));
}
```

Your numbers will differ. Build it as in [Build](#build).

## What is inside

The `system_agent` node looks after the machine (OS) it runs on. It periodically publishes this machine's (and this process's) **CPU, RAM, swap, temperature, load, and GPU** on `diagnostics`. It works the same way sensors and robot status each publish to that topic, so the data shows up in viz's Diagnostics tab as is; the dedicated view is the `resources` panel in this repo's [`viz/`](#viewer-plugins) (web, TUI, Qt). It also runs shell commands and PTY terminals on the machine (`system/command`, `system/terminal/*`) — the terminals of the web and Qt viewers use them.

Part of the [srf family](https://github.com/dooboostore-robotics/srf#the-srf-family): one static library, `srf_system_agent` (CMake target `srf_system_agent::srf_system_agent`), built on [srf-engine](https://github.com/dooboostore-robotics/srf-engine). Moved out of srf-engine and renamed (was `srf_engine::nodes::ResourceMonitor`, node `resource_monitor`).

```cpp
#include "srf_system_agent/nodes/system_agent_node.hpp"
srf_system_agent::SystemAgentNode agent(context, "diagnostics", /*period=*/1.0, /*terminal_idle_s=*/600.0);
```

| | |
|---|---|
| Node name | `system_agent` |
| Publishes | `diagnostics` (DiagnosticArray) — entry name `Resources`, `hardware_id` = host name |
| Period | Constructor argument (default 1 s). GPU every 5th sample |
| Level | WARN: CPU ≥ 90 %, RAM ≥ 90 %, or temperature ≥ 80 °C. Message looks like `cpu 45% mem 62% 67C` |

## Flow

Parts, threads and the course of a command and a terminal: [architecture](docs/architecture.md).

## Values (`status.values`)

`cpu_percent` · `cpu_cores_percent` (`"12,40,…"`) · `process_cpu_percent` (one core = 100; exceeds 100 with multiple threads) · `process_rss_mb` · `mem_percent` · `mem_used_mb` · `mem_total_mb` · `swap_used_mb` · `swap_total_mb` · `load_avg` (`"1min 5min 15min"`) · `temperature_c` (highest thermal zone) · `gpu_name` · `gpu_percent` · `gpu_mem_used_mb` · `gpu_mem_total_mb` · `gpu_temperature_c`

Missing values have their key omitted (no swap, no GPU, …). The first sample has no previous CPU reading to compare against, so `cpu_*` and `process_cpu_percent` are omitted.

## Reading side

`srf_system_agent::parse_resources(const srf_engine::msgs::DiagnosticArray&)` (`srf_system_agent/resources.hpp`) reads the `Resources` entry into a `ResourceSample` — the Qt and terminal panels in `viz/` use it; the web panel reads the same keys in JS.

The helpers behind the values are public in `system_agent_node.hpp` as well: `run_command` (what `system/command` runs), `parse_proc_stat`, `cpu_percent` and `parse_meminfo`.

## Commands and terminal

**Every App listed in this App's `network.clients` can use a shell**, also through other Apps. So an App on a network **without `network.security: true` gets no shell** (listening only on `127.0.0.1` counts too: a viewer on that machine passes on commands from outside): `system/command` and `system/terminal/*` are not created, the reason is logged once, and the viewers show it when a terminal is opened. Resources stay on `diagnostics`. An App without a network keeps them, since only its own process can call them. Connections confirmed by keys are encrypted, but an App in the middle (a router) can read what is typed: type passwords only through Apps you trust.

Secrets are kept out of sight: `system/command` logs only the length and exit code of a command; environment variables whose name contains `TOKEN`, `KEY`, `PASSWORD` or `SECRET` are not passed to shells; terminal input and output go only between this App and the App that opened the terminal, and `srf bag record -a` leaves `system/terminal/*` out. This hides them from accidental display, not from someone with a shell: a shell of the same user can still read the engine's files and `/proc`.

| Service / topic | Request → reply |
|---|---|
| `system/command` | `{cmd, timeout_s=30}` → `{ok, exit_code, output (first 64 KB), ms, timed_out?, truncated?}`; `ok` is true only when the command ended in time with exit code 0. `/bin/sh -c`; `timeout_s` is clamped to 0.1–3600; past it the process group is killed |
| `system/terminal/open` | `{cols, rows}` → `{ok, id, app}` — a PTY shell (`$SHELL -l` in `$HOME`, else `/bin/bash`, `/bin/sh`; `TERM=xterm-256color`). Up to 8 at once; `cols` 10–500, `rows` 4–200 |
| `system/terminal/in` · `resize` · `close` | `{id, data}` · `{id, cols, rows}` · `{id}` → `{ok}` (`in` adds `written`, the bytes taken). Input also on the topic `system/terminal/in` (no reply; viz uses this, published only to the `app` of the open reply) |
| topic `system/terminal/out` | `{id, data}` every 40 ms; `{id, exit, reason?}` when the shell ends. Only to the App that opened the terminal |

Parameters `enable_diagnostics` (`enable_` + the topic given to the constructor) and `enable_system_terminal_out` switch the topics off and on at run time.

Parameter `terminal_idle_s` (constructor value is the default, changeable at runtime): a terminal with no input for that long is closed. Strings on the wire are limited to 65535 bytes, so replies and output chunks are cut to fit.

## Build

Put srf-engine next to this repo (or pass `-DSRF_ENGINE_DIR=`; without either it is fetched from GitHub once):

```bash
git clone https://github.com/dooboostore-robotics/srf-engine.git
git clone https://github.com/dooboostore-robotics/srf-system-agent.git && cd srf-system-agent
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure      # srf_system_agent_tests
```

In your project, after srf-engine: `add_subdirectory(../srf-system-agent srf_system_agent)` and `target_link_libraries(my_robot PRIVATE srf_system_agent::srf_system_agent)`.

## Viewer plugins

The panels for this node live here in `viz/` (like srf-nav's), built only where the srf-viz targets exist:

| Viewer | Target | Register |
|---|---|---|
| Qt | `srf_system_agent::viz_qt` | `srf_system_agent::viz::register_qt_plugins(registry, {"resources"})` (`srf_system_agent_qt_plugins.hpp`) — the panel and a "명령 · 터미널" (commands · terminal) dock |
| Web | `srf_system_agent::viz_web` | `srf_system_agent::viz::register_web_plugins(registry, {"resources"})` — the panel, the web terminal, the `system/*` RPCs and the `system/terminal/out` topic |
| Terminal | `srf_system_agent::viz_tui` (`viz/tui/resources_plugin.hpp`) | `registry.add("resources", [] { return std::make_unique<srf_system_agent::viz::ResourcesTuiPlugin>(); })` |

In an app viewer's CMake (after srf-viz): `add_subdirectory(<libs>/srf-system-agent ...)` — adding the library brings `viz/` with it — then link the target. The panels read the "Resources" item with `srf_system_agent::parse_resources` (`srf_system_agent/resources.hpp`).

## Limitations

- **Linux and macOS.** Linux reads `/proc/stat`, `/proc/meminfo`, `/proc/self/*` and `/sys/class/thermal`; macOS uses the Mach / sysctl calls and has no `temperature_c`.
- **NVIDIA GPUs only** (spawns `nvidia-smi` and parses it). Once an attempt gives nothing it does not try again (restart if you plug in a GPU later).
- Raspberry Pi throttling status (`get_throttled`) is not read yet.
- After the node dies the viewers keep the last values on screen; all three show "끊김" ("disconnected") after 4 s without data.

## Source locations

- [`include/srf_system_agent/nodes/system_agent_node.hpp`](include/srf_system_agent/nodes/system_agent_node.hpp) · [`src/nodes/system_agent_node.cpp`](src/nodes/system_agent_node.cpp)
- Tests: [`tests/test_system_agent.cpp`](tests/test_system_agent.cpp)
