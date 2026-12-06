#pragma once

#include <QColor>
#include <QIcon>
#include <QObject>
#include <QString>

#include "theme/theme.h"

namespace pb::app {

class ThemeManager : public QObject {
    Q_OBJECT

public:
    static ThemeManager& instance();

    void apply(const pb::theme::Prefs& prefs);
    void refreshOs();
    [[nodiscard]] const pb::theme::Tokens& tokens() const { return tokens_; }
    [[nodiscard]] const pb::theme::OsSignals& os() const { return os_; }
    [[nodiscard]] QColor color(const QString& role) const;
    [[nodiscard]] static QColor toColor(pb::mcu::Argb argb) { return QColor::fromRgb(argb); }
    [[nodiscard]] QIcon icon(const char* path, const QString& role = QStringLiteral("on-surface-variant")) const;
    [[nodiscard]] QPixmap pixmap(const char* path, const QColor& color, int size) const;
    [[nodiscard]] bool dark() const { return tokens_.effective.dark; }
    [[nodiscard]] bool motion() const { return tokens_.effective.motion; }
    [[nodiscard]] QString fontFamily() const;

signals:
    void changed();

private:
    ThemeManager() = default;
    [[nodiscard]] QString styleSheet() const;
    static pb::theme::OsSignals readOs();

    pb::theme::Prefs prefs_;
    pb::theme::OsSignals os_;
    pb::theme::Tokens tokens_;
};

}  // namespace pb::app
