#include "SystemTheme.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QVariant>

namespace sony::devicecenter {

namespace {
// Breeze's semantic colours, used when the scheme does not define its own.
const QColor kPositiveFallback(39, 174, 96);
const QColor kNegativeFallback(218, 68, 83);
const QColor kNeutralFallback(246, 116, 0);
const QColor kLinkFallback(41, 128, 185);
} // namespace

QColor SystemTheme::parseKdeColor(const QString &value) {
    const QStringList parts = value.split(',', Qt::SkipEmptyParts);
    if (parts.size() < 3)
        return {};
    int rgb[3];
    for (int i = 0; i < 3; ++i) {
        bool ok = false;
        rgb[i] = parts.at(i).trimmed().toInt(&ok);
        if (!ok || rgb[i] < 0 || rgb[i] > 255)
            return {};
    }
    return QColor(rgb[0], rgb[1], rgb[2]);
}

SystemTheme::SystemTheme(const QString &configPath, QObject *parent)
    : QObject(parent),
      m_path(configPath.isEmpty()
                 ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                       + QStringLiteral("/kdeglobals")
                 : configPath),
      m_positive(kPositiveFallback),
      m_negative(kNegativeFallback),
      m_neutral(kNeutralFallback),
      m_link(kLinkFallback) {
    // KDE rewrites kdeglobals by replacing the file, which drops a plain file
    // watch; the directory watch catches the replacement and rewatch() re-arms
    // the file. Bursts of writes collapse into a single reload.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, [this] {
        reload();
        rewatch();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));

    reload();
    rewatch();
}

void SystemTheme::rewatch() {
    const QString dir = QFileInfo(m_path).absolutePath();
    if (QDir(dir).exists() && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
}

void SystemTheme::reload() {
    QColor positive = kPositiveFallback;
    QColor negative = kNegativeFallback;
    QColor neutral = kNeutralFallback;
    QColor link = kLinkFallback;

    if (QFileInfo::exists(m_path)) {
        QSettings cfg(m_path, QSettings::IniFormat);
        cfg.beginGroup(QStringLiteral("Colors:View"));
        // QSettings splits comma-separated values into a list; rejoin them.
        auto read = [&cfg](const QString &key, QColor &out) {
            const QVariant v = cfg.value(key);
            const QString raw = v.metaType().id() == QMetaType::QStringList
                                    ? v.toStringList().join(',')
                                    : v.toString();
            const QColor c = parseKdeColor(raw);
            if (c.isValid())
                out = c;
        };
        read(QStringLiteral("ForegroundPositive"), positive);
        read(QStringLiteral("ForegroundNegative"), negative);
        read(QStringLiteral("ForegroundNeutral"), neutral);
        read(QStringLiteral("ForegroundLink"), link);
    }

    if (positive == m_positive && negative == m_negative && neutral == m_neutral && link == m_link)
        return;
    m_positive = positive;
    m_negative = negative;
    m_neutral = neutral;
    m_link = link;
    emit changed();
}

} // namespace sony::devicecenter
