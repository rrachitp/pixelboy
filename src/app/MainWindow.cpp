#include "MainWindow.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QStandardPaths>

#include "kit/IconData.h"
#include "kit/Theme.h"

#ifdef Q_OS_WIN
#include <dwmapi.h>
#endif

static void initPixelboyResources() {
    Q_INIT_RESOURCE(resources);
}

namespace pb::app {

MainWindow::MainWindow(AppSettings& settings, bool threaded, QWidget* parent)
    : QMainWindow(parent), settings_(settings), controller_(new EmulatorController()), threaded_(threaded) {
    initPixelboyResources();
    qRegisterMetaType<pb::app::DebugSnapshot>();
    qRegisterMetaType<pb::app::VideoSnapshot>();
    qRegisterMetaType<pb::app::RomInfo>();
    setWindowTitle(QStringLiteral("pixelboy"));
    setWindowIcon(QIcon(QStringLiteral(":/icon.png")));
    resize(1320, 860);
    setMinimumSize(960, 640);
    ThemeManager::instance().apply(settings_.theme);

    play_ = new PlayPage(settings_);
    debugger_ = new DebuggerPage();
    video_ = new VideoPage();
    audio_ = new AudioPage(settings_);
    settingsPage_ = new SettingsPage(settings_);
    stack_ = new QStackedWidget();
    for (auto* page : std::initializer_list<QWidget*>{play_, debugger_, video_, audio_, settingsPage_}) stack_->addWidget(page);

    themeToggle_ = iconButton(icons::Moon, tr("Toggle light and dark (Ctrl+T)"));
    rail_ = new NavRail({{"play", tr("Play"), icons::Games, icons::GamesFilled},
                         {"debugger", tr("Debugger"), icons::Bug, icons::BugFilled},
                         {"video", tr("Video"), icons::Image, icons::ImageFilled},
                         {"audio", tr("Audio"), icons::Speaker, icons::SpeakerFilled},
                         {"settings", tr("Settings"), icons::Settings, icons::SettingsFilled}},
                        themeToggle_);
    auto* central = new QWidget();
    auto* layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(rail_);
    layout->addWidget(stack_, 1);
    setCentralWidget(central);
    toast_ = new Toast(central);

    controller_->setDataDir(settings_.dataDir());
    if (threaded_) {
        controller_->moveToThread(&thread_);
        connect(&thread_, &QThread::started, controller_, &EmulatorController::start);
        connect(&thread_, &QThread::finished, controller_, &QObject::deleteLater);
        thread_.start();
    }

    connect(controller_, &EmulatorController::frameReady, play_, &PlayPage::setFrame);
    connect(controller_, &EmulatorController::stats, play_, &PlayPage::setStats);
    connect(controller_, &EmulatorController::debugReady, debugger_, &DebuggerPage::setSnapshot);
    connect(controller_, &EmulatorController::videoReady, this, [this](const VideoSnapshot& v) { video_->setSnapshot(v, palette_); });
    connect(controller_, &EmulatorController::scopeReady, audio_, &AudioPage::setScope);
    connect(controller_, &EmulatorController::audioAvailable, audio_, &AudioPage::setAudioAvailable);
    connect(controller_, &EmulatorController::message, this, &MainWindow::showMessage);
    connect(controller_, &EmulatorController::stopped, this, [this](const QString& reason) {
        showMessage(reason, 2);
        navigate("debugger");
    });
    connect(controller_, &EmulatorController::pausedChanged, this, [this](bool p) {
        paused_ = p;
        play_->setPaused(p);
    });
    connect(controller_, &EmulatorController::romLoaded, this, [this](const RomInfo& info) {
        romLoaded_ = true;
        play_->setRom(info);
        setWindowTitle(QStringLiteral("%1 – pixelboy").arg(info.title.isEmpty() ? tr("Game") : info.title));
        if (!info.path.startsWith(':')) {
            settings_.addRecent(info.path);
            settings_.save();
            play_->refreshRecent();
        }
    });

    connect(play_, &PlayPage::openRequested, this, &MainWindow::openDialog);
    connect(play_, &PlayPage::demoRequested, this, &MainWindow::playDemo);
    connect(play_, &PlayPage::recentRequested, this, &MainWindow::openRom);
    connect(play_, &PlayPage::pauseToggled, this, &MainWindow::togglePause);
    connect(play_, &PlayPage::resetRequested, this, [this] { call([](auto* c) { c->reset(); }); });
    connect(play_, &PlayPage::saveStateRequested, this, [this](int s) { call([s](auto* c) { c->saveState(s); }); });
    connect(play_, &PlayPage::loadStateRequested, this, [this](int s) { call([s](auto* c) { c->loadState(s); }); });
    connect(play_, &PlayPage::screenshotRequested, this, [this] {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const auto path =
            QFileDialog::getSaveFileName(this, tr("Save screenshot"), dir + QStringLiteral("/pixelboy.png"), tr("PNG image (*.png)"));
        if (!path.isEmpty()) call([path](auto* c) { c->saveScreenshot(path); });
    });
    connect(debugger_, &DebuggerPage::runToggled, this, &MainWindow::togglePause);
    connect(debugger_, &DebuggerPage::stepRequested, this, [this] { call([](auto* c) { c->step(); }); });
    connect(debugger_, &DebuggerPage::stepOverRequested, this, [this] { call([](auto* c) { c->stepOver(); }); });
    connect(debugger_, &DebuggerPage::stepOutRequested, this, [this] { call([](auto* c) { c->stepOut(); }); });
    connect(debugger_, &DebuggerPage::frameRequested, this, [this] { call([](auto* c) { c->runOneFrame(); }); });
    connect(debugger_, &DebuggerPage::breakpointToggled, this, [this](quint16 a) { call([a](auto* c) { c->toggleBreakpoint(a); }); });
    connect(debugger_, &DebuggerPage::watchpointChanged, this,
            [this](quint16 a, bool on) { call([a, on](auto* c) { c->setWatchpoint(a, on); }); });
    connect(debugger_, &DebuggerPage::memoryRequested, this, [this](quint16 a) { call([a](auto* c) { c->requestDebug(a); }); });
    connect(debugger_, &DebuggerPage::softwareBreakChanged, this,
            [this](bool on) { call([on](auto* c) { c->setSoftwareBreakpoint(on); }); });
    connect(audio_, &AudioPage::muteChanged, this, [this](int ch, bool m) { call([ch, m](auto* c) { c->setMuted(ch, m); }); });
    connect(audio_, &AudioPage::volumeChanged, this, [this](int v) {
        settings_.save();
        call([v](auto* c) { c->setVolume(v); });
    });
    connect(settingsPage_, &SettingsPage::emulationChanged, this, [this] {
        const bool rewind = settings_.rewind;
        const int seconds = settings_.rewindSeconds;
        call([rewind, seconds](auto* c) { c->setRewind(rewind, seconds); });
    });
    connect(rail_, &NavRail::selected, this, &MainWindow::navigate);
    connect(themeToggle_, &QPushButton::clicked, this, [this] {
        settings_.theme.mode = ThemeManager::instance().dark() ? pb::theme::Mode::Light : pb::theme::Mode::Dark;
        settings_.save();
        ThemeManager::instance().apply(settings_.theme);
    });
    connect(&ThemeManager::instance(), &ThemeManager::changed, this, &MainWindow::applyTheme);

    auto shortcut = [this](const QKeySequence& seq, std::function<void()> fn) {
        auto* s = new QShortcut(seq, this);
        connect(s, &QShortcut::activated, this, std::move(fn));
    };
    shortcut(QKeySequence::Open, [this] { openDialog(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_T), [this] { themeToggle_->click(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_R), [this] { call([](auto* c) { c->reset(); }); });
    const QStringList keys = {"play", "debugger", "video", "audio", "settings"};
    for (int i = 0; i < keys.size(); ++i)
        shortcut(QKeySequence(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_1 + i)), [this, k = keys[i]] { navigate(k); });
    shortcut(QKeySequence(Qt::Key_F2), [this] { call([s = play_->slot()](auto* c) { c->saveState(s); }); });
    shortcut(QKeySequence(Qt::Key_F4), [this] { call([s = play_->slot()](auto* c) { c->loadState(s); }); });
    shortcut(QKeySequence(Qt::Key_F6), [this] { call([](auto* c) { c->runOneFrame(); }); });
    shortcut(QKeySequence(Qt::Key_F7), [this] { call([](auto* c) { c->step(); }); });
    shortcut(QKeySequence(Qt::Key_F8), [this] { call([](auto* c) { c->stepOver(); }); });
    shortcut(QKeySequence(Qt::SHIFT | Qt::Key_F8), [this] { call([](auto* c) { c->stepOut(); }); });
    shortcut(QKeySequence(Qt::Key_F9), [this] { togglePause(); });
    shortcut(QKeySequence(Qt::Key_F12), [this] { emit play_->screenshotRequested(); });

    refresh_.setInterval(250);
    connect(&refresh_, &QTimer::timeout, this, [this] {
        if (!romLoaded_) return;
        if (current_ == "video") call([](auto* c) { c->requestVideo(); });
        if (current_ == "debugger" && !paused_) call([](auto* c) { c->requestDebug(0xFFFF); });
    });
    refresh_.start();

    qApp->installEventFilter(this);
    call([v = settings_.volume, r = settings_.rewind, s = settings_.rewindSeconds](auto* c) {
        c->setVolume(v);
        c->setRewind(r, s);
    });
    applyTheme();
    navigate(settings_.lastPage);
}

MainWindow::~MainWindow() {
    qApp->removeEventFilter(this);
    if (threaded_) {
        QMetaObject::invokeMethod(controller_, [c = controller_] { c->shutdown(); }, Qt::BlockingQueuedConnection);
        thread_.quit();
        thread_.wait();
    } else {
        controller_->shutdown();
        delete controller_;
    }
}

void MainWindow::call(std::function<void(EmulatorController*)> fn) {
    QMetaObject::invokeMethod(controller_, [c = controller_, fn = std::move(fn)] { fn(c); }, Qt::AutoConnection);
}

void MainWindow::navigate(const QString& key) {
    const QStringList keys = {"play", "debugger", "video", "audio", "settings"};
    const int index = static_cast<int>(keys.indexOf(key));
    if (index < 0) return;
    current_ = key;
    stack_->setCurrentIndex(index);
    rail_->select(key);
    settings_.lastPage = key;
    if (!romLoaded_) return;
    if (key == "debugger") call([](auto* c) { c->requestDebug(0xFFFF); });
    if (key == "video") call([](auto* c) { c->requestVideo(); });
}

void MainWindow::openDialog() {
    const auto start = settings_.recentRoms.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
                                                      : QFileInfo(settings_.recentRoms.first()).absolutePath();
    const auto path =
        QFileDialog::getOpenFileName(this, tr("Open Game Boy ROM"), start, tr("Game Boy ROMs (*.gb *.gbc *.bin);;All files (*)"));
    if (!path.isEmpty()) openRom(path);
}

void MainWindow::openRom(const QString& path) {
    navigate("play");
    call([path](auto* c) { c->loadRom(path); });
}

void MainWindow::playDemo() {
    QFile demo(QStringLiteral(":/pixelboy-demo.gb"));
    if (!demo.open(QIODevice::ReadOnly)) return;
    const auto rom = demo.readAll();
    navigate("play");
    call([rom](auto* c) { c->loadRomData(rom, QStringLiteral(":/pixelboy-demo.gb")); });
}

void MainWindow::togglePause() {
    if (!romLoaded_) return;
    call([p = !paused_](auto* c) { c->setPaused(p); });
}

void MainWindow::showMessage(const QString& text, int kind) {
    toast_->show(text, static_cast<Toast::Kind>(std::clamp(kind, 0, 3)));
}

void MainWindow::applyTheme() {
    auto& theme = ThemeManager::instance();
    const auto& screen = theme.tokens().screen;
    palette_ = {screen[0], screen[1], screen[2], screen[3]};
    call([p = palette_](auto* c) { c->setPalette(p[0], p[1], p[2], p[3]); });
    themeToggle_->setProperty("iconPath", QString::fromLatin1(theme.dark() ? icons::Sun : icons::Moon));
    refreshIcons(this);
#ifdef Q_OS_WIN
    const BOOL dark = theme.dark() ? TRUE : FALSE;
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 20, &dark, sizeof(dark));
    const COLORREF caption =
        RGB(theme.color("surface-container").red(), theme.color("surface-container").green(), theme.color("surface-container").blue());
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 35, &caption, sizeof(caption));
#endif
    if (romLoaded_ && current_ == "debugger") call([](auto* c) { c->requestDebug(0xFFFF); });
}

bool MainWindow::typingInField() const {
    auto* focus = QApplication::focusWidget();
    return qobject_cast<QLineEdit*>(focus) != nullptr || qobject_cast<QAbstractSpinBox*>(focus) != nullptr ||
           qobject_cast<QPlainTextEdit*>(focus) != nullptr;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) && isActiveWindow() && romLoaded_ &&
        current_ == "play" && !typingInField()) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->isAutoRepeat()) return true;
        const bool down = event->type() == QEvent::KeyPress;
        for (auto it = settings_.keys.cbegin(); it != settings_.keys.cend(); ++it) {
            if (it.value() == key->key()) {
                call([b = it.key(), down](auto* c) { c->setButton(b, down); });
                return true;
            }
        }
        if (key->key() == Qt::Key_Space) {
            call([down, s = settings_.fastForward](auto* c) { c->setFastForward(down, s); });
            return true;
        }
        if (key->key() == Qt::Key_R && key->modifiers() == Qt::NoModifier) {
            call([down](auto* c) { c->setRewinding(down); });
            return true;
        }
        if (key->key() == Qt::Key_P && down) {
            togglePause();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    settings_.save();
    QMainWindow::closeEvent(event);
}

}  // namespace pb::app
