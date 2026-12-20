#pragma once

#include <QElapsedTimer>
#include <QMenu>
#include <QObject>
#include <QPointer>
#include <QSystemTrayIcon>

class QQmlApplicationEngine;
class QQuickWindow;

namespace sony::devicecenter {

class DeviceCenterController;

// Notification-area icon with a quick-controls flyout (qml/TrayFlyout.qml).
// Left click toggles the flyout next to the icon; the context menu opens the
// main window or quits. While the icon exists, closing the main window keeps
// the app running in the tray.
class TrayIcon : public QObject {
    Q_OBJECT

public:
    TrayIcon(QQmlApplicationEngine& engine, DeviceCenterController& controller,
             QObject* parent = nullptr);

    // Call after Main.qml has loaded. Returns false when the platform has no
    // system tray, in which case the app keeps its normal close-to-quit behaviour.
    bool install();

    Q_INVOKABLE void showMainWindow();
    Q_INVOKABLE void hideFlyout();

private:
    void _toggleFlyout();
    void _placeFlyout();
    void _updateToolTip();

    QQmlApplicationEngine& _engine;
    DeviceCenterController& _controller;
    QSystemTrayIcon _icon;
    QMenu _menu;
    QPointer<QQuickWindow> _main;
    QPointer<QQuickWindow> _flyout;
    // Clicking the tray icon while the flyout is open first deactivates the
    // flyout (which hides it), then delivers the click. Without this the
    // click would immediately reopen it.
    QElapsedTimer _sinceHidden;
};

} // namespace sony::devicecenter
