#pragma once

#include <QHash>
#include <QSettings>
#include <QString>
#include <QStringList>

#include "core/io.h"
#include "theme/theme.h"

namespace pb::app {

struct KeyBinding {
    Button button;
    int key;
};

class AppSettings {
public:
    AppSettings();
    explicit AppSettings(const QString& iniPath);

    pb::theme::Prefs theme;
    int volume = 80;
    bool rewind = true;
    int rewindSeconds = 10;
    int fastForward = 3;
    QString lastPage = QStringLiteral("play");
    QStringList recentRoms;
    QHash<int, int> keys;

    void load();
    void save();
    void addRecent(const QString& path);
    void resetKeys();
    [[nodiscard]] static QString buttonName(Button button);
    [[nodiscard]] QString dataDir() const;

private:
    QSettings settings_;
};

}  // namespace pb::app
