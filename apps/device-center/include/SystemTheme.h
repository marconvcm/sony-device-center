#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>

namespace sony::devicecenter {

// Semantic colours the Qt palette has no slot for. On Plasma they come from the
// active colour scheme's Positive / Negative / Neutral / Link foreground roles in
// ~/.config/kdeglobals and follow scheme changes live. Everywhere else (other
// desktops, Windows, macOS) they hold the Breeze defaults, which is also what
// a scheme that omits the keys gets.
//
// The base palette and the accent colour are NOT handled here: Qt already
// tracks those through the platform theme, and Main.qml reads them from its
// palette.
class SystemTheme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor positive READ positive NOTIFY changed)
    Q_PROPERTY(QColor negative READ negative NOTIFY changed)
    Q_PROPERTY(QColor neutral  READ neutral  NOTIFY changed)
    Q_PROPERTY(QColor link     READ link     NOTIFY changed)

public:
    // configPath is for tests; empty means the standard kdeglobals location.
    explicit SystemTheme(const QString &configPath = {}, QObject *parent = nullptr);

    QColor positive() const { return m_positive; }
    QColor negative() const { return m_negative; }
    QColor neutral()  const { return m_neutral; }
    QColor link()     const { return m_link; }

    // Parses the "r,g,b" form KDE uses; returns an invalid colour on bad input.
    static QColor parseKdeColor(const QString &value);

signals:
    void changed();

private:
    void reload();
    void rewatch();

    QString m_path;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QColor m_positive;
    QColor m_negative;
    QColor m_neutral;
    QColor m_link;
};

} // namespace sony::devicecenter
