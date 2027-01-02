#include "resources_plugin.hpp"

#include <QDockWidget>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QSizePolicy>
#include <QTimer>
#include <QPainter>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <deque>
#include <mutex>
#include <optional>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_system_agent/resources.hpp"
#include "terminal_panel.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_window.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_system_agent::viz {

using namespace srf_viz::qt;

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kStale = std::chrono::seconds(4);  // web 과 같다: 4 초 동안 안 오면 끊김
constexpr std::size_t kHistory = 120;              // 1 Hz 기준 2분

// 최근 2분 CPU (초록) · RAM (노랑) 선 그래프 — web 의 SVG 스파크라인과 같다 (오른쪽이 지금)
class HistoryGraph final : public QWidget {
 public:
  explicit HistoryGraph(QWidget* parent) : QWidget(parent) { setFixedHeight(44); }
  void set(std::deque<double> cpu, std::deque<double> mem) {
    cpu_ = std::move(cpu);
    mem_ = std::move(mem);
    update();
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(255, 255, 255, 10));
    const auto line = [&](const std::deque<double>& values, const char* color) {
      QPolygonF points;
      const double step = width() / static_cast<double>(kHistory - 1);
      for (std::size_t i = 0; i < values.size(); ++i)
        points << QPointF((kHistory - values.size() + i) * step, height() * (1.0 - std::clamp(values[i], 0.0, 100.0) / 100.0));
      painter.setPen(QPen(QColor(color), 1.5));
      painter.drawPolyline(points);
    };
    line(cpu_, "#3fbf7f");
    line(mem_, "#e0a030");
  }

 private:
  std::deque<double> cpu_, mem_;
};

void push(std::deque<double>& list, double value) {
  list.push_back(value);
  if (list.size() > kHistory) list.pop_front();
}

QString chunk_color(double percent) {
  const char* color = percent >= 90 ? "#e05252" : percent >= 70 ? "#e0a030" : "#3fbf7f";
  return QString("QProgressBar::chunk { background: %1; }").arg(color);
}

// 막대 하나: 값이 없으면 줄 전체를 숨긴다 (swap · GPU 는 없는 장비가 있다)
void set_bar(QLabel* label, QProgressBar* bar, double percent, const QString& text) {
  const bool shown = percent >= 0;
  label->setVisible(shown);
  bar->setVisible(shown);
  if (!shown) return;
  bar->setValue(static_cast<int>(std::clamp(percent, 0.0, 100.0) + 0.5));
  bar->setFormat(text);
  bar->setStyleSheet(chunk_color(percent));
}

QString blocks(const std::vector<double>& values) {
  static const QChar kBlocks[] = {u'▁', u'▂', u'▃', u'▄', u'▅', u'▆', u'▇', u'█'};
  QString out;
  for (const double v : values) out += kBlocks[std::clamp(static_cast<int>(v / 100.0 * 7.999), 0, 7)];
  return out;
}

QProgressBar* make_bar(QWidget* parent) {
  auto* bar = new QProgressBar(parent);
  bar->setRange(0, 100);
  bar->setTextVisible(true);
  bar->setAlignment(Qt::AlignCenter);
  bar->setFixedHeight(16);
  return bar;
}

}  // namespace

// 구독 콜백 (엔진 스레드) 이 쓰고 Qt 타이머가 읽는다
struct ResourcesPlugin::State {
  std::mutex mutex;
  std::optional<ResourceSample> sample;
  Clock::time_point at{};
  std::deque<double> cpu, mem;
};

ResourcesPlugin::ResourcesPlugin()
    : VizPlugin({"resources", "srf-system-agent.common.resources", "1.0", {"diagnostics"}}), state_(std::make_shared<State>()) {}
ResourcesPlugin::~ResourcesPlugin() { shutdown(); }

void ResourcesPlugin::initialize(VizHost& host) {
  host.add_lang(SRF_SYSTEM_AGENT_LANG);
  if (active_) {
    return;
  }
  host_ = &host;
  // 직접 구독: 받은 시각으로 끊김을 알고, 받을 때마다 그래프에 한 점 (web 과 같다)
  host.model().node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics",
      [state = state_](const srf_engine::msgs::DiagnosticArray& array) {
        auto sample = srf_system_agent::parse_resources(array);
        if (!sample) return;
        std::lock_guard<std::mutex> lock(state->mutex);
        if (sample->cpu >= 0) push(state->cpu, sample->cpu);
        if (sample->mem_percent >= 0) push(state->mem, sample->mem_percent);
        state->sample = std::move(sample);
        state->at = Clock::now();
      },
      srf_engine::QOS_DEFAULT);
  dock_ = new QDockWidget(srf_viz::i18n::english("srf-system-agent.common.resources"), &host.window());
  dock_->setObjectName("resourcesDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(8, 8, 8, 8);
  grid->setHorizontalSpacing(6);
  grid->setVerticalSpacing(5);

  title_ = srf_viz::qt::say(new QLabel(panel), "srf-system-agent.resources.resources_waiting");
  grid->addWidget(title_, 0, 0, 1, 2);
  const char* names[] = {"CPU", "RAM", "Swap", "GPU", "VRAM"};
  QProgressBar** bars[] = {&cpu_, &mem_, &swap_, &gpu_, &vram_};
  int row = 1;
  for (int i = 0; i < 5; ++i) {
    labels_[i] = new QLabel(names[i], panel);
    *bars[i] = make_bar(panel);
    grid->addWidget(labels_[i], row, 0);
    grid->addWidget(*bars[i], row, 1);
    ++row;
    if (i == 0) {  // CPU 바로 아래에 코어별
      cores_ = new QLabel("", panel);
      cores_->setStyleSheet("color: #3fbf7f;");
      cores_->setWordWrap(true);  // 코어가 많아도 독 폭을 밀어내지 않는다
      cores_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
      grid->addWidget(srf_viz::qt::say(new QLabel(panel), "srf-system-agent.common.cores"), row, 0);
      grid->addWidget(cores_, row, 1);
      ++row;
    }
  }
  detail_ = new QLabel("", panel);
  detail_->setWordWrap(true);
  detail_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  detail_->setStyleSheet("color: #8e9bb0;");
  graph_ = new HistoryGraph(panel);
  grid->addWidget(graph_, row++, 0, 1, 2);
  auto* legend = srf_viz::qt::say(new QLabel(panel), "srf-system-agent.resources.cpu_green_ram_yellow_last");
  legend->setStyleSheet("color: #8e9bb0;");
  grid->addWidget(legend, row++, 0, 1, 2);
  grid->addWidget(detail_, row, 0, 1, 2);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch(row + 1, 1);

  dock_->setWidget(panel);
  host.add_dock(dock_, Qt::RightDockWidgetArea);

  terminal_dock_ = new QDockWidget(srf_viz::i18n::english("srf-system-agent.resources.commands_terminal"), &host.window());
  terminal_dock_->setObjectName("terminalDock");
  terminal_dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  terminal_dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  terminal_dock_->setWidget(new TerminalPanel(host.model(), terminal_dock_));
  host.add_dock(terminal_dock_, Qt::BottomDockWidgetArea);

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &ResourcesPlugin::refresh);
  timer_->start(1000);
  active_ = true;
  refresh();
}

void ResourcesPlugin::shutdown() {
  if (!active_) {
    return;
  }
  active_ = false;
  if (timer_ != nullptr) {
    timer_->stop();
  }
  if (dock_ != nullptr) {
    dock_->deleteLater();
    dock_ = nullptr;
  }
  if (terminal_dock_ != nullptr) {
    terminal_dock_->deleteLater();
    terminal_dock_ = nullptr;
  }
}

void ResourcesPlugin::refresh() {
  if (!active_ || host_ == nullptr) {
    return;
  }
  std::optional<ResourceSample> sample;
  bool stale = false;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    sample = state_->sample;
    stale = Clock::now() - state_->at > kStale;
    static_cast<HistoryGraph*>(graph_)->set(state_->cpu, state_->mem);
  }
  if (!sample) {
    srf_viz::qt::say(title_, "srf-system-agent.resources.resources_none_no_system_agent");
    return;
  }
  const auto s = *sample;
  const char* color = stale || s.level >= 2 ? "#ff6b6b" : s.level == 1 ? "#ffb36b" : "#54d18c";
  title_->setText(QString("%1 · <span style='color:%2'>%3</span>")
                      .arg(QString::fromStdString(s.host).toHtmlEscaped(), color,
                           stale ? QObject::tr("srf-system-agent.common.no_connection") : QString::fromStdString(s.message).toHtmlEscaped()));
  set_bar(labels_[0], cpu_, s.cpu, QString("%1%").arg(s.cpu, 0, 'f', 0));
  cores_->setVisible(!s.cores.empty());
  cores_->setText(blocks(s.cores) + QString("  %1").arg(s.cores.size()));
  set_bar(labels_[1], mem_, s.mem_percent, QString("%1 / %2 MB").arg(s.mem_used_mb, 0, 'f', 0).arg(s.mem_total_mb, 0, 'f', 0));
  set_bar(labels_[2], swap_, s.swap_total_mb > 0 ? 100.0 * s.swap_used_mb / s.swap_total_mb : -1,
          QString("%1 / %2 MB").arg(s.swap_used_mb, 0, 'f', 0).arg(s.swap_total_mb, 0, 'f', 0));
  set_bar(labels_[3], gpu_, s.has_gpu ? s.gpu_percent : -1, QString("%1% · %2°C").arg(s.gpu_percent, 0, 'f', 0).arg(s.gpu_temperature, 0, 'f', 0));
  set_bar(labels_[4], vram_, s.has_gpu && s.gpu_mem_total_mb > 0 ? 100.0 * s.gpu_mem_used_mb / s.gpu_mem_total_mb : -1,
          QString("%1 / %2 MB").arg(s.gpu_mem_used_mb, 0, 'f', 0).arg(s.gpu_mem_total_mb, 0, 'f', 0));
  QStringList detail;
  if (s.temperature >= 0) detail << QObject::tr("srf-system-agent.resources.temperature_c").arg(s.temperature, 0, 'f', 1);
  if (s.process_cpu >= 0) detail << QObject::tr("srf-system-agent.resources.this_process_cpu_one_core").arg(QString::number(s.process_cpu, 'f', 1) + "%");
  if (s.process_rss_mb >= 0) detail << QString("RSS %1 MB").arg(s.process_rss_mb, 0, 'f', 0);
  if (!s.load_avg.empty()) detail << QString("load %1").arg(QString::fromStdString(s.load_avg));
  if (s.has_gpu) detail << QString::fromStdString(s.gpu_name);
  detail_->setText(detail.join(" · "));
}

}  // namespace srf_system_agent::viz
