#include "terminal_panel.hpp"

#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QGridLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

#include <mutex>
#include <stdexcept>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/translator.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "core/terminal_text.hpp"
#include "srf_system_agent/nodes/system_agent_node.hpp"

namespace srf_system_agent::viz {

namespace {

using srf_engine::Json;

constexpr const char* kSavedKey = "srf.resources.commands";  // web 의 localStorage 키와 같은 이름

QString q(const std::string& text) { return QString::fromStdString(text); }

}  // namespace

// 셸 화면: 받은 글을 끝에 붙이고, 누른 키를 셸이 아는 바이트로 on_input 에 넘긴다 (Ctrl+Shift+C/V = 복사 · 붙여넣기)
class TerminalView final : public QPlainTextEdit {
 public:
  explicit TerminalView(QWidget* parent) : QPlainTextEdit(parent) {
    setReadOnly(true);
    setAttribute(Qt::WA_InputMethodEnabled);  // 한글 입력
    setMaximumBlockCount(5000);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setStyleSheet("QPlainTextEdit { background: #000; color: #e6e6e6; }");
    setMinimumHeight(240);
  }
  std::function<void(const std::string&)> on_input;
  std::function<void()> on_resize;
  int cols() const { return std::max(10, viewport()->width() / std::max(1, fontMetrics().horizontalAdvance('M'))); }
  int rows() const { return std::max(4, viewport()->height() / std::max(1, fontMetrics().lineSpacing())); }

 protected:
  void keyPressEvent(QKeyEvent* event) override {
    const auto mods = event->modifiers();
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_C) return QPlainTextEdit::keyPressEvent(event);
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_V) return send(QApplication::clipboard()->text().toStdString());
    switch (event->key()) {
      case Qt::Key_Return:
      case Qt::Key_Enter: return send("\r");
      case Qt::Key_Backspace: return send("\x7f");
      case Qt::Key_Tab: return send("\t");
      case Qt::Key_Escape: return send("\x1b");
      case Qt::Key_Up: return send("\x1b[A");
      case Qt::Key_Down: return send("\x1b[B");
      case Qt::Key_Right: return send("\x1b[C");
      case Qt::Key_Left: return send("\x1b[D");
      case Qt::Key_Home: return send("\x1b[H");
      case Qt::Key_End: return send("\x1b[F");
      case Qt::Key_Delete: return send("\x1b[3~");
      default: break;
    }
    if ((mods & Qt::ControlModifier) && event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z)
      return send(std::string(1, static_cast<char>(event->key() - Qt::Key_A + 1)));  // Ctrl+C = 0x03 …
    if (!event->text().isEmpty()) return send(event->text().toStdString());
    QPlainTextEdit::keyPressEvent(event);
  }
  void inputMethodEvent(QInputMethodEvent* event) override {
    if (!event->commitString().isEmpty()) send(event->commitString().toStdString());
  }
  bool focusNextPrevChild(bool) override { return false; }  // Tab 은 셸로 (자동 완성)
  void resizeEvent(QResizeEvent* event) override {
    QPlainTextEdit::resizeEvent(event);
    if (on_resize) on_resize();
  }

 private:
  void send(const std::string& data) {
    if (on_input && !data.empty()) on_input(data);
  }
};

// 출력 구독 콜백 (엔진 스레드) 이 쌓고 Qt 타이머가 비운다
struct TerminalPanel::Shared {
  std::mutex mutex;
  std::vector<std::string> out;
};

TerminalPanel::TerminalPanel(srf_viz::qt::VizModel& model, QWidget* parent) : QWidget(parent), model_(model), node_(model.node()), shared_(std::make_shared<Shared>()) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 8, 8, 8);
  buttons_ = new QGridLayout;
  buttons_->setSpacing(4);
  layout->addLayout(buttons_);
  screen_ = new TerminalView(this);
  screen_->hide();  // [열기] 를 눌러야 로봇에 셸이 열린다
  screen_->on_input = [this](const std::string& data) { type(data); };
  screen_->on_resize = [this] {
    if (id_ < 0) return;
    Json request = Json::object();
    request["id"] = id_;
    request["cols"] = screen_->cols();
    request["rows"] = screen_->rows();
    call("system/terminal/resize", request, [](const Json&) {});
  };
  layout->addWidget(screen_, 1);
  auto* note = srf_viz::qt::say(new QLabel(this), "srf-system-agent.common.a_button_types_its_command");
  note->setWordWrap(true);
  note->setStyleSheet("color: #8e9bb0;");
  layout->addWidget(note);

  toggle_ = new QPushButton(this);
  connect(toggle_, &QPushButton::clicked, this, [this] {
    if (id_ < 0) return open(target(), [] {});
    Json request = Json::object();
    request["id"] = id_;
    call("system/terminal/close", request, [this](const Json& reply) {  // {id, exit} 가 오면 정리된다
      if (reply["ok"].as_bool()) return;
      id_ = -1;  // 엔진이 다시 켜져 그 셸이 없다
      tell();
    });
  });
  srf_viz::qt::on_language(this, [this] { render_buttons(), tell(); });

  // 깊게 (web 게이트웨이와 같다): 선이 잠깐 막혀도 출력 조각을 버리지 않게. 다른 App 을 골라도 열어 둔 셸의 출력은 온다
  model_.reception().from_all("system/terminal/out");
  node_.subscribe<srf_engine::msgs::String>(
      "system/terminal/out",
      [shared = shared_](const srf_engine::msgs::String& message) {
        std::lock_guard<std::mutex> lock(shared->mutex);
        shared->out.push_back(message.data);
      },
      srf_engine::QoS{100});
  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, [this] { drain(); });
  timer_->start(40);
}

void TerminalPanel::call(const std::string& service, const Json& request, std::function<void(const Json&)> done) {
  srf_viz::qt::run_in_background(
      this,
      [node = &node_, service, text = request.dump(), app = app_] {
        const srf_engine::net::detail::PublishTargetScope scope(app);
        return node->call_service<srf_engine::msgs::String, srf_engine::msgs::String>(service, srf_engine::msgs::String{text}).data;
      },
      [service, done = std::move(done)](std::optional<std::string> reply, const std::string& error) {
        Json json = Json::object();
        if (reply) {
          json = Json::parse(*reply).value_or(Json::object());
        } else {
          json["ok"] = false;
          json["error"] = srf_viz::i18n::text("srf-system-agent.common.not_there", service.c_str(), error.c_str(), srf_viz::tr(SHELL_NEEDS_CLIENTS));
        }
        done(json);
      });
}

std::string TerminalPanel::target() const { return id_ >= 0 || opening_ ? app_name_ : model_.focus_robot(); }

void TerminalPanel::tell() {
  star_ = model_.focus_robot();
  const std::string where = model_.app_label(app_name_);
  toggle_->setText(id_ < 0 ? QObject::tr("srf-system-agent.common.open_terminal")
                   : app_name_ == star_ ? QObject::tr("srf-system-agent.common.close_terminal")
                                        : q(srf_viz::i18n::text("srf-system-agent.resources.close_terminal_on", where.c_str())));
}

void TerminalPanel::open(const std::string& app, std::function<void()> then) {
  if (id_ >= 0) return then();
  after_open_.push_back(std::move(then));
  if (opening_) return;
  opening_ = true;
  app_name_ = app;  // 여는 동안 ★ 이 바뀌어도 여기에 연다
  app_ = app.empty() ? srf_engine::net::AppFilter{} : srf_engine::net::app_named(app);
  screen_->show();
  Json request = Json::object();
  request["cols"] = screen_->cols();
  request["rows"] = screen_->rows();
  call("system/terminal/open", request, [this](const Json& reply) {
    opening_ = false;
    auto after = std::move(after_open_);
    after_open_.clear();
    if (!reply["ok"].as_bool()) {
      write(QString("[%1]\n").arg(QObject::tr("srf-system-agent.terminal.cannot_open").arg(q(reply["error"].as_string("?")))));
      return;
    }
    try {
      app_ = srf_engine::net::parse_app(reply["app"].as_string());
    } catch (const std::invalid_argument& error) {  // 다른 App 이 준 글이다
      write(QString("[%1]\n").arg(QObject::tr("srf-system-agent.terminal.cannot_open").arg(q(srf_engine::i18n::local_message(error)))));
      return;
    }
    id_ = static_cast<int>(reply["id"].as_int(-1));
    tell();
    screen_->setFocus();
    for (auto& next : after) next();
  });
}

void TerminalPanel::run(const Preset& preset) {
  const std::string app = target();  // 확인 창이 떠 있는 동안 ★ 이 바뀌어도 창이 말한 App 으로
  const std::string on = app.empty() ? "" : srf_viz::i18n::text("srf-system-agent.resources.runs_on", model_.app_label(app).c_str()) + "\n";
  if (!preset.confirm.isEmpty() &&
      QMessageBox::question(this, preset.title, q(on) + QString("%1: %2\n\n%3").arg(preset.title, preset.confirm, preset.cmd)) != QMessageBox::Yes)
    return;
  open(app, [this, preset] {
    screen_->setFocus();  // 셸이 이미 열려 있었으면 초점이 단추에 남아 스페이스가 또 누른다
    if (!preset.one_shot) return type(preset.cmd.toStdString() + "\r");
    Json request = Json::object();
    request["cmd"] = preset.cmd.toStdString();
    request["timeout_s"] = 4;
    call("system/command", request, [this, title = preset.title](const Json& reply) {
      write(QString("\n[%1] %2\n").arg(title, q(reply["output"].is_string() ? reply["output"].as_string() : reply["error"].as_string())));
    });
  });
}

// 같은 틱에 온 키는 모아 한 번에 (서비스는 키마다 왕복이라 느려서 토픽으로 — web 과 같다)
void TerminalPanel::type(const std::string& data) {
  const bool scheduled = !queue_.empty();
  queue_ += data;
  if (!scheduled) QTimer::singleShot(0, this, [this] { flush(); });
}

void TerminalPanel::flush() {
  const std::string data = std::move(queue_);
  queue_.clear();
  if (id_ < 0) return;
  for (std::size_t at = 0; at < data.size();) {  // 긴 붙여넣기는 4096 바이트씩 (선 위 문자열 65535 바이트 한계), UTF-8 글자 중간에서 자르지 않는다
    std::size_t size = std::min<std::size_t>(4096, data.size() - at);
    while (at + size < data.size() && size > 1 && (static_cast<unsigned char>(data[at + size]) & 0xC0) == 0x80) --size;
    Json message = Json::object();
    message["id"] = id_;
    message["data"] = data.substr(at, size);
    node_.publish<srf_engine::msgs::String>("system/terminal/in", srf_engine::msgs::String{message.dump()}, srf_engine::QoS{100}, app_);  // 연 로봇에게만
    at += size;
  }
}

void TerminalPanel::drain() {
  std::vector<std::string> out;
  {
    std::lock_guard<std::mutex> lock(shared_->mutex);
    out.swap(shared_->out);
  }
  if (star_ != model_.focus_robot()) tell();
  for (const auto& text : out) {
    const auto value = Json::parse(text);
    if (!value || !value->is_object() || id_ < 0 || (*value)["id"].as_int(-1) != id_) continue;
    if ((*value).contains("exit")) {
      const std::string reason = (*value)["reason"].as_string();
      write(("\n[" + QObject::tr("srf-system-agent.terminal.shell_ended_exit") + "]\n")
                .arg((*value)["exit"].as_int())
                .arg(reason.empty() ? QString() : QString(" · %1").arg(reason == "idle" ? QObject::tr("srf-system-agent.common.no_input") : q(reason))));
      id_ = -1;
      tell();
    } else {
      write(q(terminal_text(pending_, (*value)["data"].as_string())));
    }
  }
}

// 끝에 붙인다. \b 는 앞 글자 지우기 (셸이 지울 때 "\b \b" · "\b ESC[K" 를 보낸다)
void TerminalPanel::write(const QString& text) {
  QTextCursor cursor(screen_->document());
  cursor.movePosition(QTextCursor::End);
  QString run;
  for (const QChar c : text) {
    if (c != u'\b') {
      run += c;
      continue;
    }
    cursor.insertText(run);
    run.clear();
    if (!cursor.atBlockStart()) cursor.deletePreviousChar();
  }
  cursor.insertText(run);
  screen_->verticalScrollBar()->setValue(screen_->verticalScrollBar()->maximum());
}

void TerminalPanel::render_buttons() {
  const std::vector<Preset> kPresets = {
      {QObject::tr("srf-system-agent.common.network"), "ip -br addr", "", false},
      {"WiFi", "nmcli -f IN-USE,SSID,SIGNAL,RATE dev wifi 2>/dev/null || iwconfig", "", false},
      {QObject::tr("srf-system-agent.common.disk"), "df -h", "", false},
      {"uptime", "uptime", "", false},
      {QObject::tr("srf-system-agent.common.restart_the_engine"), RESTART_ENGINE, QObject::tr("srf-system-agent.common.stops_the_engine_and_starts"), true},
      {QObject::tr("srf-system-agent.common.reboot"), "sudo reboot", QObject::tr("srf-system-agent.common.reboots_the_robot_the_terminal"), false},
      {QObject::tr("srf-system-agent.common.power_off"), "sudo shutdown -h now", QObject::tr("srf-system-agent.common.turns_the_robot_off_it"), false},
  };
  while (QLayoutItem* item = buttons_->takeAt(0)) {
    if (item->widget() != toggle_) delete item->widget();
    delete item;
  }
  std::vector<QPushButton*> all{toggle_};
  const auto make = [&](const QString& title, const QString& tip) {
    auto* button = new QPushButton(title, this);
    button->setToolTip(tip);
    all.push_back(button);
    return button;
  };
  for (const auto& preset : kPresets) {
    auto* button = make(preset.title, preset.cmd);
    if (!preset.confirm.isEmpty()) button->setStyleSheet("color: #ff6b6b;");
    connect(button, &QPushButton::clicked, this, [this, preset] { run(preset); });
  }
  const auto saved = parse_commands(QSettings("srf", "viz").value(kSavedKey).toString().toStdString());
  for (std::size_t index = 0; index < saved.size(); ++index) {
    const Preset preset{q(saved[index].title), q(saved[index].cmd), "", false};
    auto* button = make(preset.title, preset.cmd);
    connect(button, &QPushButton::clicked, this, [this, preset] { run(preset); });
    button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(button, &QPushButton::customContextMenuRequested, this, [this, preset, index] {
      if (QMessageBox::question(this, QObject::tr("srf-system-agent.terminal.delete_button"), QObject::tr("srf-system-agent.terminal.delete_the_button").arg(preset.title)) != QMessageBox::Yes) return;
      auto commands = parse_commands(QSettings("srf", "viz").value(kSavedKey).toString().toStdString());
      if (index < commands.size()) commands.erase(commands.begin() + static_cast<std::ptrdiff_t>(index));
      QSettings("srf", "viz").setValue(kSavedKey, q(dump_commands(commands)));
      QTimer::singleShot(0, this, [this] { render_buttons(); });  // 지금 눌린 버튼을 신호 안에서 지우지 않게
    });
  }
  auto* add = make(QObject::tr("srf-system-agent.common.button"), QObject::tr("srf-system-agent.terminal.save_a_command_as_a") + " " + QObject::tr("srf-system-agent.common.do_not_put_in_passwords"));
  connect(add, &QPushButton::clicked, this, [this] {
    const QString cmd = QInputDialog::getText(this, QObject::tr("srf-system-agent.common.button"), QObject::tr("srf-system-agent.common.command_to_type_into_the") + "\n" + QObject::tr("srf-system-agent.common.do_not_put_in_passwords"));
    if (cmd.isEmpty()) return;
    const QString title = QInputDialog::getText(this, QObject::tr("srf-system-agent.common.button"), QObject::tr("srf-system-agent.common.button_name"), QLineEdit::Normal, cmd.left(20));
    if (title.isEmpty()) return;
    auto commands = parse_commands(QSettings("srf", "viz").value(kSavedKey).toString().toStdString());
    commands.push_back({title.toStdString(), cmd.toStdString()});
    QSettings("srf", "viz").setValue(kSavedKey, q(dump_commands(commands)));
    QTimer::singleShot(0, this, [this] { render_buttons(); });
  });
  constexpr int kColumns = 4;  // 버튼이 많아도 독 폭을 밀어내지 않게 줄을 바꾼다
  for (std::size_t i = 0; i < all.size(); ++i) buttons_->addWidget(all[i], static_cast<int>(i) / kColumns, static_cast<int>(i) % kColumns);
}

}  // namespace srf_system_agent::viz
