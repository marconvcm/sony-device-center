#include "TrayIcon.h"

#include <QApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>
#include <algorithm>

#include "DeviceCenterController.h"

namespace sony::devicecenter {

namespace {
constexpr int kScreenGap = 12;       // distance from the taskbar and screen edge
constexpr qint64 kReopenGuardMs = 300;
} // namespace

TrayIcon::TrayIcon(QQmlApplicationEngine& engine, DeviceCenterController& controller,
                   QObject* parent)
    : QObject(parent), _engine(engine), _controller(controller) {
    _engine.rootContext()->setContextProperty("tray", this);
}

bool TrayIcon::install() {
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return false;

    const auto roots = _engine.rootObjects();
    if (!roots.isEmpty())
        _main = qobject_cast<QQuickWindow*>(roots.first());

    _engine.load(QUrl(QStringLiteral("qrc:/qml/TrayFlyout.qml")));
    const auto all = _engine.rootObjects();
    if (all.size() > roots.size())
        _flyout = qobject_cast<QQuickWindow*>(all.last());
    if (!_flyout)
        return false;

    connect(_flyout, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible)
            _sinceHidden.restart();
    });
    // The flyout grows and shrinks with its content (ambient row, disconnected
    // state); keep its bottom edge pinned above the taskbar.
    connect(_flyout, &QWindow::heightChanged, this, [this] {
        if (_flyout && _flyout->isVisible())
            _placeFlyout();
    });

    _menu.addAction(tr("Open Sony Device Center"), this, &TrayIcon::showMainWindow);
    _menu.addSeparator();
    _menu.addAction(tr("Quit"), qApp, &QCoreApplication::quit);

    _icon.setIcon(QGuiApplication::windowIcon());
    _icon.setContextMenu(&_menu);
    connect(&_icon, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger)
            _toggleFlyout();
        else if (reason == QSystemTrayIcon::DoubleClick)
            showMainWindow();
    });

    connect(&_controller, &DeviceCenterController::stateChanged, this, &TrayIcon::_updateToolTip);
    _updateToolTip();
    _icon.show();

    // Closing the main window now hides it; Quit (menu or flyout) ends the app.
    QGuiApplication::setQuitOnLastWindowClosed(false);
    return true;
}

void TrayIcon::showMainWindow() {
    hideFlyout();
    if (!_main)
        return;
    if (_main->visibility() == QWindow::Minimized || !_main->isVisible())
        _main->showNormal();
    _main->raise();
    _main->requestActivate();
}

void TrayIcon::hideFlyout() {
    if (_flyout && _flyout->isVisible())
        _flyout->hide();
}

void TrayIcon::_toggleFlyout() {
    if (!_flyout)
        return;
    if (_flyout->isVisible()) {
        _flyout->hide();
        return;
    }
    if (_sinceHidden.isValid() && _sinceHidden.elapsed() < kReopenGuardMs)
        return;

    _placeFlyout();
    _flyout->show();
    _flyout->raise();
    _flyout->requestActivate();
}

void TrayIcon::_placeFlyout() {
    const QRect iconRect = _icon.geometry();
    QScreen* screen = iconRect.isValid() ? QGuiApplication::screenAt(iconRect.center()) : nullptr;
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;

    const QRect avail = screen->availableGeometry();
    const int w = _flyout->width();
    const int h = _flyout->height();

    int x = iconRect.isValid() ? iconRect.center().x() - w / 2 : avail.right() - w - kScreenGap;
    x = std::clamp(x, avail.left() + kScreenGap, std::max(avail.left() + kScreenGap, avail.right() - w - kScreenGap));

    // Taskbar on top: open downward. Otherwise open upward from the bottom.
    const bool taskbarOnTop = iconRect.isValid() && iconRect.center().y() < avail.center().y();
    const int y = taskbarOnTop ? avail.top() + kScreenGap : avail.bottom() - h - kScreenGap;

    _flyout->setScreen(screen);
    _flyout->setPosition(x, y);
}

void TrayIcon::_updateToolTip() {
    QString tip = QStringLiteral("Sony Device Center");
    if (_controller.isConnected()) {
        tip = _controller.deviceName();
        if (_controller.batteryLevel() >= 0)
            tip += QStringLiteral(": %1%").arg(_controller.batteryLevel());
    }
    _icon.setToolTip(tip);
}

} // namespace sony::devicecenter
