#pragma once

#include <QObject>

#include <memory>

#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QProgressBar;
class QTimer;
class QWidget;

namespace srf_system_agent::viz {

// 장비 자원 플러그인: CPU · 코어별 · RAM · swap · GPU · 온도 · 이 프로세스 · 최근 2분 그래프 (SystemAgentNode 노드가 diagnostics 로 낸다).
// 4 초 동안 안 오면 "끊김". 같은 플러그인이 "명령 · 터미널" 독 (TerminalPanel) 도 단다 — web 의 resources.js 와 같다.
class ResourcesPlugin final : public QObject, public srf_viz::qt::VizPlugin {
  Q_OBJECT

 public:
  ResourcesPlugin();
  ~ResourcesPlugin() override;

  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void refresh();

  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  QDockWidget* dock_ = nullptr;
  QDockWidget* terminal_dock_ = nullptr;
  QWidget* graph_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* title_ = nullptr;
  QLabel* cores_ = nullptr;
  QLabel* detail_ = nullptr;
  QProgressBar* cpu_ = nullptr;
  QProgressBar* mem_ = nullptr;
  QProgressBar* swap_ = nullptr;
  QProgressBar* gpu_ = nullptr;
  QProgressBar* vram_ = nullptr;
  QLabel* labels_[5] = {};
  bool active_ = false;
};

}  // namespace srf_system_agent::viz
