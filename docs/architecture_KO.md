[English](architecture.md) · 한국어

# 구조

> **요약**: 노드 하나, `system_agent`. 타이머가 컴퓨터를 재서 `diagnostics`에 낸다. 서비스 두 묶음이 그 컴퓨터에서 셸 명령과 PTY 터미널을 돌린다. 값, 서비스, 파라미터는 [README](../README_KO.md)에 있다.

## 부품

```mermaid
flowchart LR
    subgraph N["system_agent"]
        S["sample<br/>period마다"]
        C["run_command<br/>부를 때마다 프로세스 하나"]
        T["터미널<br/>많아야 8개"]
        P["pump<br/>40 ms마다"]
    end
    OS["/proc · /sys<br/>nvidia-smi"] --> S
    S --> D["diagnostics<br/>항목 Resources"]
    RC["system/command"] --> C
    RT["system/terminal/open<br/>in · resize · close"] --> T
    T --> P
    P --> O["system/terminal/out"]
```

| 부품 | 코드 | 하는 일 |
|---|---|---|
| 재기 | `sample` | CPU, 메모리, 부하, 온도를 읽고, 5번에 한 번은 GPU도 읽어서 `Resources` 항목 하나로 낸다 |
| 명령 | `run_command` | `/bin/sh -c`를 자기 프로세스 그룹에서 돌리고 출력을 모은다. 제한 시간이 지나면 그 그룹을 죽인다 |
| 터미널 | `terminal_call` | PTY 위에 셸을 열고, 입력을 써 넣고, 크기를 바꾸고, 닫을 것으로 표시한다 |
| pump | `pump_terminals` | 모든 터미널의 출력을 읽어서 낸다. 끝났거나, 닫혔거나, `terminal_idle_s` 동안 입력이 없던 것을 끝낸다 |
| 읽는 쪽 | `parse_resources` (`resources.hpp`) | `Resources` 항목을 다시 숫자로 바꾼다. 뷰어가 쓴다 |
| 뷰어 패널 | `viz/core`, `viz/qt`, `viz/web`, `viz/tui` | 세 뷰어의 `resources` 패널 |

macOS에서는 `/proc` 대신 Mach와 sysctl 호출로 값을 얻는다.

## 스레드

노드가 띄우는 스레드는 없다. 셸은 저마다 따로 있는 프로세스다.

- **노드의 줄에서** (srf-engine의 executor 위): `sample`, `pump_terminals`, 토픽 `system/terminal/in`. 서로 겹치지 않는다. 그래서 `nvidia-smi`가 도는 동안 터미널 출력은 기다린다.
- **부른 쪽의 스레드에서**: 서비스. `system/command`는 명령이 끝나거나 죽어야 돌아온다. 다른 App에서 부르면 그 스레드는 원격 호출을 처리하는 하나뿐인 스레드라서, 이 App으로 온 다른 원격 호출은 그동안 기다린다.

터미널 목록은 서비스와 노드의 줄이 함께 쓰므로 mutex 하나가 지킨다.

## 흐름

명령 하나:

```mermaid
sequenceDiagram
    participant A as 부른 쪽
    participant N as system_agent
    participant P as /bin/sh -c
    A->>N: system/command (cmd, timeout_s)
    N->>P: 자기 프로세스 그룹에서 시작
    P-->>N: 출력, 처음 64 KB만 남긴다
    alt 제때 끝난다
        P-->>N: 종료 코드
        N-->>A: ok, exit_code, output, ms
    else timeout_s가 지났다
        N->>P: 그룹에 SIGKILL
        N-->>A: ok false, timed_out, 그때까지의 출력
    end
```

터미널 하나:

```mermaid
sequenceDiagram
    participant V as 뷰어
    participant N as system_agent
    participant P as PTY 위의 셸
    V->>N: system/terminal/open (cols, rows)
    alt 이미 8개가 열려 있다
        N-->>V: ok false, error
    else
        N->>P: 시작
        N-->>V: ok, id, app
        loop 열려 있는 동안
            V->>N: system/terminal/in (id, data)
            N->>P: 입력
            P-->>N: 출력
            N-->>V: system/terminal/out (id, data), 40 ms마다
        end
        alt 셸이 끝난다
            P-->>N: 종료 코드
            N-->>V: id, exit
        else 닫기, 또는 terminal_idle_s 동안 입력 없음
            N->>P: SIGKILL
            N-->>V: id, exit, reason
        end
    end
```

## 메시지

이 저장소는 메시지 타입을 새로 정의하지 않는다. `diagnostics`는 `DiagnosticArray`이고, 서비스와 터미널 토픽은 `String`에 JSON을 담는다. 둘 다 [srf-engine](https://github.com/dooboostore-robotics/srf-engine)(`srf_engine/msgs.hpp`)의 것이다. JSON은 [README](../README_KO.md#명령과-터미널)에 있다.
