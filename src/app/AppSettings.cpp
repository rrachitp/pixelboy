#include "AppSettings.h"

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace pb::app {

namespace {
template <typename E>
E clampEnum(int value, E max, E fallback) {
    return value >= 0 && value <= static_cast<int>(max) ? static_cast<E>(value) : fallback;
}
}  // namespace

AppSettings::AppSettings() : settings_(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("rrachitp"), QStringLiteral("pixelboy")) {
    load();
}

AppSettings::AppSettings(const QString& iniPath) : settings_(iniPath, QSettings::IniFormat) {
    load();
}

QString AppSettings::buttonName(Button button) {
    switch (button) {
        case Button::Right: return QStringLiteral("Right");
        case Button::Left: return QStringLiteral("Left");
        case Button::Up: return QStringLiteral("Up");
        case Button::Down: return QStringLiteral("Down");
        case Button::A: return QStringLiteral("A");
        case Button::B: return QStringLiteral("B");
        case Button::Select: return QStringLiteral("Select");
        case Button::Start: return QStringLiteral("Start");
    }
    return {};
}

void AppSettings::resetKeys() {
    keys.clear();
    keys.insert(static_cast<int>(Button::Right), Qt::Key_Right);
    keys.insert(static_cast<int>(Button::Left), Qt::Key_Left);
    keys.insert(static_cast<int>(Button::Up), Qt::Key_Up);
    keys.insert(static_cast<int>(Button::Down), Qt::Key_Down);
    keys.insert(static_cast<int>(Button::A), Qt::Key_X);
    keys.insert(static_cast<int>(Button::B), Qt::Key_Z);
    keys.insert(static_cast<int>(Button::Select), Qt::Key_Backspace);
    keys.insert(static_cast<int>(Button::Start), Qt::Key_Return);
}

void AppSettings::load() {
    using namespace pb::theme;
    auto& s = settings_;
    theme.mode = clampEnum(s.value("theme/mode", 0).toInt(), Mode::Dark, Mode::System);
    theme.seedSource = clampEnum(s.value("theme/seedSource", 0).toInt(), SeedSource::WindowsAccent, SeedSource::Preset);
    theme.seed = parseHex(s.value("theme/seed", "#2563EB").toString().toStdString()).value_or(0xFF2563EB);
    theme.style = clampEnum(s.value("theme/style", 0).toInt(), Style::Monochrome, Style::Tonal);
    theme.contrast = clampEnum(s.value("theme/contrast", 0).toInt(), Contrast::High, Contrast::System);
    theme.motion = clampEnum(s.value("theme/motion", 0).toInt(), Motion::None, Motion::System);
    theme.boldFocus = s.value("theme/boldFocus", false).toBool();
    theme.colorVision = clampEnum(s.value("theme/colorVision", 0).toInt(), ColorVision::Tritan, ColorVision::Default);
    theme.screen = clampEnum(s.value("theme/screen", 0).toInt(), ScreenPalette::HighContrast, ScreenPalette::Classic);
    volume = std::clamp(s.value("audio/volume", 80).toInt(), 0, 100);
    rewind = s.value("emulation/rewind", true).toBool();
    rewindSeconds = std::clamp(s.value("emulation/rewindSeconds", 10).toInt(), 2, 60);
    fastForward = std::clamp(s.value("emulation/fastForward", 3).toInt(), 2, 8);
    lastPage = s.value("ui/lastPage", "play").toString();
    if (!QStringList{"play", "debugger", "video", "audio", "settings"}.contains(lastPage)) lastPage = QStringLiteral("play");
    recentRoms.clear();
    for (const auto& path : s.value("ui/recent").toStringList()) {
        if (recentRoms.size() < 8 && QFileInfo(path).isFile()) recentRoms << path;
    }
    resetKeys();
    s.beginGroup("keys");
    for (int b = 0; b < 8; ++b) {
        const auto key = s.value(QString::number(b), keys.value(b)).toInt();
        if (key > 0 && key < 0x02000000) keys.insert(b, key);
    }
    s.endGroup();
}

void AppSettings::save() {
    auto& s = settings_;
    s.setValue("theme/mode", static_cast<int>(theme.mode));
    s.setValue("theme/seedSource", static_cast<int>(theme.seedSource));
    s.setValue("theme/seed", QString::fromStdString(pb::theme::toHex(theme.seed)));
    s.setValue("theme/style", static_cast<int>(theme.style));
    s.setValue("theme/contrast", static_cast<int>(theme.contrast));
    s.setValue("theme/motion", static_cast<int>(theme.motion));
    s.setValue("theme/boldFocus", theme.boldFocus);
    s.setValue("theme/colorVision", static_cast<int>(theme.colorVision));
    s.setValue("theme/screen", static_cast<int>(theme.screen));
    s.setValue("audio/volume", volume);
    s.setValue("emulation/rewind", rewind);
    s.setValue("emulation/rewindSeconds", rewindSeconds);
    s.setValue("emulation/fastForward", fastForward);
    s.setValue("ui/lastPage", lastPage);
    s.setValue("ui/recent", recentRoms);
    s.beginGroup("keys");
    for (auto it = keys.cbegin(); it != keys.cend(); ++it) s.setValue(QString::number(it.key()), it.value());
    s.endGroup();
    s.sync();
}

void AppSettings::addRecent(const QString& path) {
    const auto full = QFileInfo(path).absoluteFilePath();
    recentRoms.removeAll(full);
    recentRoms.prepend(full);
    while (recentRoms.size() > 8) recentRoms.removeLast();
}

QString AppSettings::dataDir() const {
    const auto dir = QFileInfo(settings_.fileName()).absolutePath() + QStringLiteral("/pixelboy");
    QDir().mkpath(dir);
    return dir;
}

}  // namespace pb::app
