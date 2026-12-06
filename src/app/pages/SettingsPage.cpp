#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QScrollArea>
#include <QVBoxLayout>

#include "../kit/IconData.h"
#include "../kit/Theme.h"
#include "Pages.h"

namespace pb::app {

namespace {
QWidget* row(const QString& title, QWidget* control, const QString& hint = {}) {
    auto* w = new QWidget();
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    l->addWidget(label(title));
    l->addWidget(control);
    if (!hint.isEmpty()) {
        auto* h = label(hint, "caption");
        h->setWordWrap(true);
        l->addWidget(h);
    }
    return w;
}

QWidget* column(std::initializer_list<QWidget*> items) {
    auto* w = new QWidget();
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(18);
    for (auto* i : items) l->addWidget(i);
    return w;
}
}  // namespace

SettingsPage::SettingsPage(AppSettings& settings, QWidget* parent) : QWidget(parent), settings_(settings) {
    setObjectName("page");
    using namespace pb::theme;
    const auto& t = settings.theme;

    mode_ = new Segmented({tr("Light"), tr("Dark"), tr("Auto")}, t.mode == Mode::Light ? 0 : t.mode == Mode::Dark ? 1 : 2);
    modeNote_ = label(QString(), "caption");
    auto* swatchRow = new QWidget();
    auto* swatchLayout = new QHBoxLayout(swatchRow);
    swatchLayout->setContentsMargins(0, 0, 0, 0);
    swatchLayout->setSpacing(2);
    for (const auto& preset : presets()) {
        auto* swatch = new SwatchButton(ThemeManager::toColor(preset.argb), QString::fromLatin1(preset.name));
        swatches_ << swatch;
        swatchLayout->addWidget(swatch);
        const auto argb = preset.argb;
        connect(swatch, &QPushButton::clicked, this, [this, argb] {
            updateTheme([argb](Prefs& p) {
                p.seed = argb;
                p.seedSource = SeedSource::Preset;
            });
        });
    }
    swatchLayout->addStretch();
    swatchRow->setFixedHeight(44);
    hex_ = new QLineEdit();
    hex_->setPlaceholderText(QStringLiteral("#2563EB"));
    hex_->setMaximumWidth(130);
    hex_->setAccessibleName(tr("Custom colour as hex"));
    windowsAccent_ = new QCheckBox(tr("Use my Windows accent colour"));
    auto* customRow = new QWidget();
    auto* cl = new QHBoxLayout(customRow);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->addWidget(label(tr("Custom")));
    cl->addWidget(hex_);
    cl->addSpacing(16);
    cl->addWidget(windowsAccent_);
    cl->addStretch();
    style_ =
        new Segmented({tr("Tonal"), tr("Vibrant"), tr("Muted"), tr("Expressive"), tr("Faithful"), tr("Mono")}, static_cast<int>(t.style));
    preview_ = new QWidget();
    new QHBoxLayout(preview_);
    preview_->layout()->setContentsMargins(0, 0, 0, 0);
    auto* appearance =
        column({row(tr("Theme"), column({mode_, modeNote_})), row(tr("Accent colour"), column({swatchRow, customRow})),
                row(tr("Palette style"), style_, tr("Every colour is generated from your accent with Material You's colour science.")),
                row(tr("Generated palette"), preview_)});

    contrast_ = new Segmented({tr("Auto"), tr("Standard"), tr("Medium"), tr("High")}, static_cast<int>(t.contrast));
    motion_ = new Segmented({tr("Auto"), tr("Full"), tr("Reduced"), tr("Off")}, static_cast<int>(t.motion));
    vision_ = new QComboBox();
    vision_->addItems({tr("Default colours"), tr("Red-weak (protan)"), tr("Green-weak (deutan)"), tr("Blue-weak (tritan)")});
    vision_->setCurrentIndex(static_cast<int>(t.colorVision));
    vision_->setMaximumWidth(260);
    bold_ = new QCheckBox(tr("Bold focus ring"));
    bold_->setChecked(t.boldFocus);
    auto* access =
        column({row(tr("Contrast"), contrast_, tr("Auto follows Windows high-contrast settings.")),
                row(tr("Motion"), motion_, tr("Auto follows Windows animation settings.")),
                row(tr("Colour vision"), vision_, tr("Changes status and chart colours. Statuses also always show a word.")), bold_});

    screen_ = new Segmented({tr("Classic green"), tr("Pocket grey"), tr("Accent tint"), tr("High contrast")}, static_cast<int>(t.screen));
    auto* screen = column(
        {row(tr("Screen palette"), screen_, tr("How the Game Boy's four shades are shown. Accent tint follows your accent colour."))});

    auto* keys = new QWidget();
    auto* keyLayout = new QGridLayout(keys);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setHorizontalSpacing(16);
    keyLayout->setVerticalSpacing(8);
    for (int b = 0; b < 8; ++b) {
        keyLayout->addWidget(label(AppSettings::buttonName(static_cast<Button>(b))), b / 2, (b % 2) * 2);
        auto* kb = button(QString(), nullptr, "outlined");
        kb->setMinimumWidth(130);
        kb->setAccessibleName(tr("Key for %1").arg(AppSettings::buttonName(static_cast<Button>(b))));
        kb->installEventFilter(this);
        connect(kb, &QPushButton::clicked, this, [this, b, kb] {
            capturing_ = b;
            kb->setText(tr("Press a key…"));
            kb->setFocus();
        });
        keyButtons_[static_cast<std::size_t>(b)] = kb;
        keyLayout->addWidget(kb, b / 2, (b % 2) * 2 + 1);
    }
    auto* resetKeys = button(tr("Reset keys"), icons::Reset, "text");
    connect(resetKeys, &QPushButton::clicked, this, [this] {
        settings_.resetKeys();
        settings_.save();
        sync();
    });

    rewind_ = new QCheckBox(tr("Hold R to rewind"));
    rewind_->setChecked(settings.rewind);
    rewindSeconds_ = new QSpinBox();
    rewindSeconds_->setRange(2, 60);
    rewindSeconds_->setSuffix(tr(" s"));
    rewindSeconds_->setValue(settings.rewindSeconds);
    rewindSeconds_->setAccessibleName(tr("Rewind length in seconds"));
    rewindSeconds_->setMaximumWidth(110);
    const QList<int> speeds = {2, 3, 4, 8};
    speed_ = new Segmented({QStringLiteral("2×"), QStringLiteral("3×"), QStringLiteral("4×"), QStringLiteral("8×")},
                           std::max(0, static_cast<int>(speeds.indexOf(settings.fastForward))));
    auto* rewindRow = new QWidget();
    auto* rl = new QHBoxLayout(rewindRow);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->addWidget(rewind_);
    rl->addSpacing(12);
    rl->addWidget(label(tr("Keep")));
    rl->addWidget(rewindSeconds_);
    rl->addStretch();
    auto* emulation = column({rewindRow, row(tr("Fast-forward speed (hold Space)"), speed_)});

    auto* about = column({label(tr("pixelboy %1 · MIT licence · © 2026 rrachitp").arg(QStringLiteral(PIXELBOY_VERSION))),
                          [&] {
                              auto* l = label(tr("Saves and save states are stored in %1").arg(settings.dataDir()), "caption");
                              l->setWordWrap(true);
                              l->setTextInteractionFlags(Qt::TextSelectableByMouse);
                              return l;
                          }(),
                          [&] {
                              auto* l = label(tr("Shortcuts: Ctrl+O open · P pause · F2/F4 save/load state · F12 screenshot · Ctrl+1–5 "
                                                 "pages · Ctrl+T light/dark · F7/F8/F9 debugger"),
                                              "caption");
                              l->setWordWrap(true);
                              return l;
                          }()});

    auto* content = new QWidget();
    content->setMaximumWidth(940);
    auto* cl2 = new QVBoxLayout(content);
    cl2->setContentsMargins(28, 24, 28, 28);
    cl2->setSpacing(16);
    cl2->addWidget(label(tr("Settings"), "title"));
    cl2->addWidget(label(tr("Changes apply right away and are saved automatically."), "muted"));
    cl2->addWidget(cardWithTitle(tr("Appearance"), appearance));
    cl2->addWidget(cardWithTitle(tr("Accessibility"), access));
    cl2->addWidget(cardWithTitle(tr("Screen"), screen));
    cl2->addWidget(cardWithTitle(tr("Controls"), keys, resetKeys));
    cl2->addWidget(cardWithTitle(tr("Emulation"), emulation));
    cl2->addWidget(cardWithTitle(tr("About"), about));
    cl2->addStretch();
    auto* holder = new QWidget();
    holder->setObjectName("page");
    auto* hl = new QHBoxLayout(holder);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->addWidget(content);
    hl->addStretch();
    auto* scroll = new QScrollArea();
    scroll->setWidget(holder);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(scroll);

    connect(mode_, &Segmented::changed, this, [this](int i) {
        updateTheme([i](Prefs& p) { p.mode = i == 0 ? Mode::Light : i == 1 ? Mode::Dark : Mode::System; });
    });
    connect(style_, &Segmented::changed, this, [this](int i) { updateTheme([i](Prefs& p) { p.style = static_cast<Style>(i); }); });
    connect(contrast_, &Segmented::changed, this, [this](int i) { updateTheme([i](Prefs& p) { p.contrast = static_cast<Contrast>(i); }); });
    connect(motion_, &Segmented::changed, this, [this](int i) { updateTheme([i](Prefs& p) { p.motion = static_cast<Motion>(i); }); });
    connect(screen_, &Segmented::changed, this,
            [this](int i) { updateTheme([i](Prefs& p) { p.screen = static_cast<ScreenPalette>(i); }); });
    connect(vision_, &QComboBox::currentIndexChanged, this,
            [this](int i) { updateTheme([i](Prefs& p) { p.colorVision = static_cast<ColorVision>(std::max(0, i)); }); });
    connect(bold_, &QCheckBox::toggled, this, [this](bool on) { updateTheme([on](Prefs& p) { p.boldFocus = on; }); });
    connect(windowsAccent_, &QCheckBox::toggled, this,
            [this](bool on) { updateTheme([on](Prefs& p) { p.seedSource = on ? SeedSource::WindowsAccent : SeedSource::Preset; }); });
    connect(hex_, &QLineEdit::textEdited, this, [this](const QString& text) {
        const auto clean = QString(text).remove('#').trimmed();
        if (clean.size() != 6) return;
        if (const auto argb = parseHex(text.toStdString())) {
            updateTheme([argb](Prefs& p) {
                p.seed = *argb;
                p.seedSource = SeedSource::Custom;
            });
        }
    });
    auto emulationChanged = [this] {
        if (syncing_) return;
        settings_.rewind = rewind_->isChecked();
        settings_.rewindSeconds = rewindSeconds_->value();
        settings_.fastForward = QList<int>{2, 3, 4, 8}.value(speed_->selected(), 3);
        settings_.save();
        emit this->emulationChanged();
    };
    connect(rewind_, &QCheckBox::toggled, this, emulationChanged);
    connect(rewindSeconds_, &QSpinBox::valueChanged, this, emulationChanged);
    connect(speed_, &Segmented::changed, this, emulationChanged);
    connect(&ThemeManager::instance(), &ThemeManager::changed, this, &SettingsPage::sync);
    sync();
}

void SettingsPage::updateTheme(const std::function<void(pb::theme::Prefs&)>& change) {
    if (syncing_) return;
    change(settings_.theme);
    settings_.save();
    ThemeManager::instance().apply(settings_.theme);
    emit themeChanged();
}

void SettingsPage::buildPreview() {
    auto* layout = preview_->layout();
    while (auto* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    auto& theme = ThemeManager::instance();
    const QList<std::pair<QString, std::pair<QString, QString>>> roles = {
        {tr("Primary"), {"primary", "on-primary"}},
        {tr("Container"), {"primary-container", "on-primary-container"}},
        {tr("Secondary"), {"secondary-container", "on-secondary-container"}},
        {tr("Tertiary"), {"tertiary-container", "on-tertiary-container"}},
        {tr("Surface"), {"surface-container-highest", "on-surface"}},
        {tr("Error"), {"danger", "on-danger"}},
        {tr("Success"), {"success", "on-success"}}};
    for (const auto& [name, pair] : roles) {
        auto* chip = new QLabel(name);
        chip->setAlignment(Qt::AlignCenter);
        chip->setFixedSize(92, 40);
        chip->setStyleSheet(QStringLiteral("background:%1;color:%2;border-radius:10px;font-size:9pt;")
                                .arg(theme.color(pair.first).name(), theme.color(pair.second).name()));
        layout->addWidget(chip);
    }
    static_cast<QHBoxLayout*>(layout)->addStretch();
}

void SettingsPage::sync() {
    using namespace pb::theme;
    syncing_ = true;
    const auto& t = settings_.theme;
    auto& theme = ThemeManager::instance();
    mode_->setSelected(t.mode == Mode::Light ? 0 : t.mode == Mode::Dark ? 1 : 2);
    modeNote_->setText(tr("Following your system: %1.").arg(theme.dark() ? tr("dark") : tr("light")));
    modeNote_->setVisible(t.mode == Mode::System);
    for (int i = 0; i < swatches_.size(); ++i)
        swatches_[i]->setSelectedSwatch(t.seedSource == SeedSource::Preset && presets()[static_cast<std::size_t>(i)].argb == t.seed);
    if (!hex_->hasFocus()) hex_->setText(t.seedSource == SeedSource::Custom ? QString::fromStdString(toHex(t.seed)) : QString());
    windowsAccent_->setEnabled(theme.os().accent.has_value());
    windowsAccent_->setToolTip(theme.os().accent ? QString() : tr("No system accent colour is available."));
    windowsAccent_->setChecked(t.seedSource == SeedSource::WindowsAccent);
    style_->setSelected(static_cast<int>(t.style));
    contrast_->setSelected(static_cast<int>(t.contrast));
    motion_->setSelected(static_cast<int>(t.motion));
    screen_->setSelected(static_cast<int>(t.screen));
    vision_->setCurrentIndex(static_cast<int>(t.colorVision));
    bold_->setChecked(t.boldFocus);
    rewind_->setChecked(settings_.rewind);
    rewindSeconds_->setValue(settings_.rewindSeconds);
    for (int b = 0; b < 8; ++b) {
        if (b != capturing_)
            keyButtons_[static_cast<std::size_t>(b)]->setText(QKeySequence(settings_.keys.value(b)).toString(QKeySequence::NativeText));
    }
    buildPreview();
    refreshIcons(this);
    syncing_ = false;
}

bool SettingsPage::eventFilter(QObject* watched, QEvent* event) {
    if (capturing_ >= 0 && event->type() == QEvent::KeyPress && watched == keyButtons_[static_cast<std::size_t>(capturing_)]) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() != Qt::Key_Escape && key->key() != Qt::Key_unknown) settings_.keys.insert(capturing_, key->key());
        capturing_ = -1;
        settings_.save();
        sync();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

}  // namespace pb::app
