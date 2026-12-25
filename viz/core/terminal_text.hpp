#pragma once

// 명령 · 터미널 독 (Qt) 의 Qt 없는 부분: 셸 출력에서 화면 제어 글자 걸러 내기, 사용자 버튼 [{title, cmd}] 읽고 쓰기 (web 의 localStorage 와 같은 모양), 엔진 다시 켜기 명령.
#include <string>
#include <vector>

#include "srf_engine/util/json.hpp"

namespace srf_system_agent::viz {

// 셸 출력 → 보일 글. ESC 로 시작하는 제어 (CSI 색 · 커서, OSC 창 제목, 문자셋) 와 \r · 벨 같은 제어 글자를 버리고 \n · \t · \b 는 남긴다
// (\b 는 화면 쪽이 앞 글자를 지운다). 조각 끝에서 잘린 ESC 는 pending 에 두었다가 다음 조각 앞에 붙인다.
// shortcut: 줄 단위 셸만 맞게 보인다 (\r 로 덮어쓰는 진행 막대 · top · vim 같은 전체 화면은 깨진다), 그런 것이 필요하면 VT 에뮬레이터 (libvterm · QTermWidget) 로 바꾼다
inline std::string terminal_text(std::string& pending, const std::string& data) {
  const std::string in = pending + data;
  pending.clear();
  std::string out;
  out.reserve(in.size());
  for (std::size_t i = 0; i < in.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(in[i]);
    if (c != 0x1b) {
      if (c >= 0x20 || c == '\n' || c == '\t' || c == '\b') out += static_cast<char>(c);
      continue;
    }
    std::size_t end = i + 1;  // 시퀀스의 마지막 글자 다음
    if (end >= in.size()) {
      pending = in.substr(i);
      break;
    }
    const char kind = in[end];
    if (kind == '[') {  // CSI: 매개 글자들 + 끝 글자 0x40..0x7e
      ++end;
      while (end < in.size() && !(in[end] >= 0x40 && in[end] <= 0x7e)) ++end;
      if (end >= in.size()) {
        pending = in.substr(i);
        break;
      }
      ++end;
    } else if (kind == ']') {  // OSC: BEL 또는 ESC \ 까지
      const std::size_t bel = in.find('\a', end);
      const std::size_t st = in.find("\x1b\\", end);
      if (bel == std::string::npos && st == std::string::npos) {
        pending = in.substr(i);
        break;
      }
      end = bel < st ? bel + 1 : st + 2;
    } else if (kind == '(' || kind == ')') {  // 문자셋: ESC ( B
      if (end + 1 >= in.size()) {
        pending = in.substr(i);
        break;
      }
      end += 2;
    } else {
      ++end;  // ESC = · ESC > 같은 두 글자
    }
    i = end - 1;
  }
  return out;
}

// 엔진 다시 켜기: 엔진 (pid $PPID) 의 환경 · 명령줄 · 작업 폴더 · 표준 출력 파일을 읽어 두고, 분리된 (setsid) 셸이 끄고 같은 것으로 다시 켠다.
// 명령줄은 화면에 찍지 않는다 (토큰이 들 수 있다). 자식 셸에는 비밀 환경 변수가 없어 (SRF_TOKEN …) 엔진 것을 도로 읽는다 — 못 읽으면 끄지 않는다
// (토큰 없이 켜지면 안 된다). NUL 로 나뉜 것을 읽느라 bash. web 의 RESTART_ENGINE 과 같은 글이다 (시험이 견준다)
inline constexpr const char* RESTART_ENGINE =
    R"sh(setsid -f bash -c '{ while IFS= read -r -d "" e; do export "$e"; done; true; } </proc/$1/environ || exit 1; )sh"
    R"sh(p=$1; c=$(mktemp) && cat /proc/$p/cmdline >$c || exit 1; d=$(readlink /proc/$p/cwd); )sh"
    R"sh(l=$(readlink /proc/$p/fd/1); case "$l" in /*) ;; *) l=/dev/null ;; esac; sleep 1; kill $p; )sh"
    R"sh(for i in $(seq 50); do readlink /proc/$p/exe >/dev/null || break; sleep 0.2; done; kill -9 $p 2>/dev/null; )sh"
    R"sh(cd "$d" && exec <$c && rm -f $c && exec xargs -0 env >"$l" 2>&1' bash $PPID </dev/null >/dev/null 2>&1; )sh"
    R"sh(echo "Engine pid $PPID: stops in 1 s and starts again with the same command")sh";

struct SavedCommand {
  std::string title;
  std::string cmd;
};

inline std::vector<SavedCommand> parse_commands(const std::string& text) {
  std::vector<SavedCommand> out;
  const auto json = srf_engine::Json::parse(text);
  if (!json || !json->is_array()) return out;
  for (const auto& item : json->as_array()) {
    if (!item.is_object() || item["title"].as_string().empty() || item["cmd"].as_string().empty()) continue;
    out.push_back({item["title"].as_string(), item["cmd"].as_string()});
  }
  return out;
}

inline std::string dump_commands(const std::vector<SavedCommand>& commands) {
  srf_engine::Json array = srf_engine::Json::array();
  for (const auto& command : commands) {
    srf_engine::Json item = srf_engine::Json::object();
    item["title"] = command.title;
    item["cmd"] = command.cmd;
    array.push(std::move(item));
  }
  return array.dump();
}

}  // namespace srf_system_agent::viz
