#include <QDragEnterEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMimeData>
#include <QPainter>
#include <QVBoxLayout>

#include "../kit/IconData.h"
#include "../kit/Theme.h"
#include "Pages.h"

namespace pb::app {

ScreenWidget::ScreenWidget(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    setMinimumSize(320, 288);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Game screen");
}

void ScreenWidget::setFrame(const QImage& frame) {
    frame_ = frame;
    update();
}

void ScreenWidget::paintEvent(QPaintEvent*) {
    if (frame_.isNull()) return;
    QPainter p(this);
    const int scale = std::max(1, std::min(width() / 160, height() / 144));
    const QRect target((width() - 160 * scale) / 2, (height() - 144 * scale) / 2, 160 * scale, 144 * scale);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(target, frame_);
}

void ScreenWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void ScreenWidget::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (!urls.isEmpty() && urls.first().isLocalFile()) emit fileDropped(urls.first().toLocalFile());
}

PlayPage::PlayPage(AppSettings& settings, QWidget* parent) : QWidget(parent), settings_(settings) {
    setObjectName("page");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(16);

    auto* header = new QHBoxLayout();
    auto* titles = new QVBoxLayout();
    titles->setSpacing(4);
    title_ = label(tr("Play"), "title");
    chips_ = label(tr("Open a Game Boy ROM to start."), "muted");
    titles->addWidget(title_);
    titles->addWidget(chips_);
    header->addLayout(titles, 1);
    auto* open = button(tr("Open ROM"), icons::Folder, "filled");
    pause_ = button(tr("Pause"), icons::Pause, "tonal");
    auto* reset = iconButton(icons::Reset, tr("Reset (Ctrl+R)"));
    slot_ = new QComboBox();
    for (int i = 1; i <= 4; ++i) slot_->addItem(tr("Slot %1").arg(i));
    slot_->setAccessibleName(tr("Save state slot"));
    auto* save = iconButton(icons::Save, tr("Save state (F2)"));
    auto* load = iconButton(icons::History, tr("Load state (F4)"));
    auto* shot = iconButton(icons::Camera, tr("Save screenshot (F12)"));
    for (auto* w : std::initializer_list<QWidget*>{pause_, reset, slot_, save, load, shot}) {
        header->addWidget(w, 0, Qt::AlignBottom);
        romActions_ << w;
    }
    header->addWidget(open, 0, Qt::AlignBottom);
    root->addLayout(header);

    screenFrame_ = new QFrame();
    screenFrame_->setObjectName("screenFrame");
    auto* frameLayout = new QVBoxLayout(screenFrame_);
    frameLayout->setContentsMargins(24, 24, 24, 24);
    screen_ = new ScreenWidget();
    frameLayout->addWidget(screen_);

    empty_ = new QFrame();
    empty_->setObjectName("card");
    auto* emptyLayout = new QVBoxLayout(empty_);
    emptyLayout->setContentsMargins(32, 32, 32, 32);
    emptyLayout->addStretch();
    emptyLayout->addWidget(emptyState(icons::GamesFilled, tr("No game loaded"),
                                      tr("Drop a .gb file here, open one from disk, or try the built-in homebrew demo.")));
    auto* emptyButtons = new QHBoxLayout();
    emptyButtons->addStretch();
    auto* openEmpty = button(tr("Open ROM"), icons::Folder, "filled");
    auto* demo = button(tr("Play the demo"), icons::Play, "outlined");
    emptyButtons->addWidget(openEmpty);
    emptyButtons->addWidget(demo);
    emptyButtons->addStretch();
    emptyLayout->addLayout(emptyButtons);
    recent_ = new QListWidget();
    recent_->setMaximumWidth(460);
    recent_->setMaximumHeight(170);
    recent_->setAccessibleName(tr("Recent games"));
    emptyLayout->addSpacing(12);
    emptyLayout->addWidget(label(tr("Recent"), "caption"), 0, Qt::AlignHCenter);
    emptyLayout->addWidget(recent_, 0, Qt::AlignHCenter);
    emptyLayout->addStretch();
    empty_->setAcceptDrops(true);

    root->addWidget(screenFrame_, 1);
    root->addWidget(empty_, 1);

    stats_ = label(tr("Arrows move · X = A · Z = B · Enter = Start · Backspace = Select · hold Space to fast-forward · hold R to rewind"),
                   "caption");
    stats_->setWordWrap(true);
    root->addWidget(stats_);

    connect(open, &QPushButton::clicked, this, &PlayPage::openRequested);
    connect(openEmpty, &QPushButton::clicked, this, &PlayPage::openRequested);
    connect(demo, &QPushButton::clicked, this, &PlayPage::demoRequested);
    connect(pause_, &QPushButton::clicked, this, &PlayPage::pauseToggled);
    connect(reset, &QPushButton::clicked, this, &PlayPage::resetRequested);
    connect(save, &QPushButton::clicked, this, [this] { emit saveStateRequested(slot()); });
    connect(load, &QPushButton::clicked, this, [this] { emit loadStateRequested(slot()); });
    connect(shot, &QPushButton::clicked, this, &PlayPage::screenshotRequested);
    connect(screen_, &ScreenWidget::fileDropped, this, &PlayPage::recentRequested);
    connect(recent_, &QListWidget::itemActivated, this,
            [this](QListWidgetItem* item) { emit recentRequested(item->data(Qt::UserRole).toString()); });
    connect(recent_, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* item) { emit recentRequested(item->data(Qt::UserRole).toString()); });

    screenFrame_->hide();
    for (auto* w : romActions_) w->setEnabled(false);
    refreshRecent();
}

int PlayPage::slot() const {
    return slot_->currentIndex() + 1;
}

void PlayPage::refreshRecent() {
    recent_->clear();
    for (const auto& path : settings_.recentRoms) {
        auto* item = new QListWidgetItem(QFileInfo(path).fileName());
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
        recent_->addItem(item);
    }
    recent_->setVisible(recent_->count() > 0);
}

void PlayPage::setRom(const RomInfo& info) {
    title_->setText(info.title.isEmpty() ? QFileInfo(info.path).completeBaseName() : info.title);
    QStringList parts = {info.type, tr("%1 KB ROM").arg(info.romKb)};
    if (info.ramKb > 0) parts << tr("%1 KB RAM").arg(info.ramKb);
    if (info.battery) parts << tr("battery saves on");
    if (!info.checksumOk) parts << tr("header checksum mismatch");
    chips_->setText(parts.join(QStringLiteral("  ·  ")));
    empty_->hide();
    screenFrame_->show();
    for (auto* w : romActions_) w->setEnabled(true);
    screen_->setFocus();
}

void PlayPage::setFrame(const QImage& frame) {
    screen_->setFrame(frame);
}

void PlayPage::setStats(double fps, double speed) {
    stats_->setText(tr("%1 fps · %2% speed  ·  Arrows move · X = A · Z = B · Enter = Start · Backspace = Select · hold Space to "
                       "fast-forward · hold R to rewind")
                        .arg(fps, 0, 'f', 1)
                        .arg(speed, 0, 'f', 0));
}

void PlayPage::setPaused(bool paused) {
    pause_->setText(paused ? tr("Resume") : tr("Pause"));
    pause_->setProperty("iconPath", QString::fromLatin1(paused ? icons::Play : icons::Pause));
    refreshIcons(this);
}

}  // namespace pb::app
