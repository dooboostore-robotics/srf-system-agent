English · [한국어](architecture_KO.md)

# Architecture

> **Summary**: One node, `system_agent`. A timer measures the machine and publishes it on `diagnostics`. Two groups of services run shell commands and PTY terminals on it. The values, services and parameters are in the [README](../README.md).

## Parts

```mermaid
flowchart LR
    subgraph N["system_agent"]
        S["sample<br/>every period"]
        C["run_command<br/>one process per call"]
        T["terminals<br/>up to 8"]
        P["pump<br/>every 40 ms"]
    end
    OS["/proc · /sys<br/>nvidia-smi"] --> S
    S --> D["diagnostics<br/>item Resources"]
    RC["system/command"] --> C
    RT["system/terminal/open<br/>in · resize · close"] --> T
    T --> P
    P --> O["system/terminal/out"]
```

| Part | Code | What it does |
|---|---|---|
| sample | `sample` | Reads CPU, memory, load and temperature, every 5th time also the GPU, and publishes one `Resources` item |
| command | `run_command` | Runs `/bin/sh -c` in its own process group, collects the output, and kills the group after the timeout |
| terminals | `terminal_call` | Opens a shell on a PTY, writes the input to it, changes its size, marks it for closing |
| pump | `pump_terminals` | Reads the output of every terminal and publishes it; ends the ones that exited, were closed, or had no input for `terminal_idle_s` |
| reading side | `parse_resources` (`resources.hpp`) | Turns the `Resources` item back into numbers, for the viewers |
| viewer panels | `viz/core`, `viz/qt`, `viz/web`, `viz/tui` | The `resources` panel of the three viewers |

On macOS the numbers come from Mach and sysctl calls instead of `/proc`.

## Threads

The node starts no thread; the shells are processes of their own.

- **On the node's queue**, on the executor of srf-engine: `sample`, `pump_terminals` and the topic `system/terminal/in`. They never overlap, so while `nvidia-smi` runs, terminal output waits.
- **On the thread of the caller**: the services. `system/command` returns only when the command has ended or was killed. For a call from another App that thread is the single one that serves remote calls, so other remote calls to this App wait meanwhile.

One mutex guards the list of terminals, because services and the queue both use it.

## Flow

A command:

```mermaid
sequenceDiagram
    participant A as caller
    participant N as system_agent
    participant P as /bin/sh -c
    A->>N: system/command (cmd, timeout_s)
    N->>P: start, in its own process group
    P-->>N: output, the first 64 KB are kept
    alt it ends in time
        P-->>N: exit code
        N-->>A: ok, exit_code, output, ms
    else timeout_s passed
        N->>P: SIGKILL to the group
        N-->>A: ok false, timed_out, the output so far
    end
```

A terminal:

```mermaid
sequenceDiagram
    participant V as viewer
    participant N as system_agent
    participant P as shell on a PTY
    V->>N: system/terminal/open (cols, rows)
    alt 8 are open already
        N-->>V: ok false, error
    else
        N->>P: start
        N-->>V: ok, id, app
        loop while it is open
            V->>N: system/terminal/in (id, data)
            N->>P: input
            P-->>N: output
            N-->>V: system/terminal/out (id, data), every 40 ms
        end
        alt the shell exits
            P-->>N: exit code
            N-->>V: id, exit
        else close, or no input for terminal_idle_s
            N->>P: SIGKILL
            N-->>V: id, exit, reason
        end
    end
```

## Messages

This repository defines no message type. `diagnostics` is a `DiagnosticArray`, and the services and the terminal topics carry JSON in a `String`, both from [srf-engine](https://github.com/dooboostore-robotics/srf-engine) (`srf_engine/msgs.hpp`). The JSON is listed in the [README](../README.md#commands-and-terminal).
