#pragma once

#include <QWidget>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "srf_engine/net/origin.hpp"

class QGridLayout;
class QPushButton;
class QTimer;

namespace srf_engine {
class Json;
class Node;
}  // namespace srf_engine

namespace srf_system_agent::viz {

class TerminalView;

// "명령 · 터미널" 독 — web 의 resources.js initTerminal 과 같은 일: [터미널 열기/닫기] · 장비 명령 프리셋 · 직접 만든 버튼 (+ 버튼, 우클릭 = 지우기,
// QSettings 에 기억) · 로봇 셸. system_agent 의 서비스 system/terminal/{open,resize,close} · system/command, 입력은 토픽 system/terminal/in (연 로봇에게만),
// 출력은 토픽 system/terminal/out.
class TerminalPanel final : public QWidget {
 public:
  TerminalPanel(srf_engine::Node& node, QWidget* parent);

 private:
  struct Shared;
  struct Preset {
    QString title;
    QString cmd;
    QString confirm;  // 비면 바로
    bool one_shot = false;  // 터미널이 아니라 system/command 로 (엔진의 자식 sh 라 $PPID = 엔진)
  };

  void open(std::function<void()> then);
  void run(const Preset& preset);
  void type(const std::string& data);
  void flush();
  void drain();
  void write(const QString& text);
  void render_buttons();
  // 서비스 하나를 작업 스레드에서 부르고 응답 JSON 을 done 에 (실패면 {ok:false, error}). to: 이 App 의 것만 (기본 = 화면이 보는 로봇)
  void call(const std::string& service, const srf_engine::Json& request, std::function<void(const srf_engine::Json&)> done,
            const srf_engine::net::AppFilter& to = srf_engine::net::detail::publish_target());

  srf_engine::Node& node_;
  std::shared_ptr<Shared> shared_;
  QGridLayout* buttons_ = nullptr;
  QPushButton* toggle_ = nullptr;
  TerminalView* screen_ = nullptr;
  QTimer* timer_ = nullptr;
  int id_ = -1;  // 열린 셸 (없으면 -1)
  srf_engine::net::AppFilter app_;  // 그 셸이 있는 App — 입력 · 크기 · 닫기는 여기로만
  bool opening_ = false;
  std::vector<std::function<void()>> after_open_;
  std::string queue_;  // 아직 안 보낸 키
  std::string pending_;  // 출력 조각 끝에서 잘린 ESC
};

}  // namespace srf_system_agent::viz
