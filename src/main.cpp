// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "systembackend.h"

#include <QAction>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QFontDatabase>
#include <QIcon>
#include <QMargins>
#include <QMenu>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QScreen>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QWindow>

#ifdef HAVE_LAYER_SHELL_QT
#include <LayerShellQt/Window>
#endif

namespace {
constexpr auto kDBusService = "io.github.mangogong.MiPcManager";
constexpr auto kDBusPath = "/MainWindow";
}

class InstanceController : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.mangogong.MiPcManager")

public:
    explicit InstanceController(QObject *parent = nullptr)
        : QObject(parent)
    {
        QSettings settings;
        m_marginRight = settings.value(QStringLiteral("quickPanel/marginRight"), 16).toInt();
        m_marginBottom = settings.value(QStringLiteral("quickPanel/marginBottom"), 16).toInt();
        m_hasSavedPos = settings.contains(QStringLiteral("quickPanel/x")) &&
                        settings.contains(QStringLiteral("quickPanel/y"));
        m_savedX = settings.value(QStringLiteral("quickPanel/x"), -1).toInt();
        m_savedY = settings.value(QStringLiteral("quickPanel/y"), -1).toInt();
    }

    void attachWindows(QWindow *mainWindow, QWindow *quickPanel)
    {
        m_window = mainWindow;
        m_quickPanel = quickPanel;
        initQuickPanelLayerShell();
    }

    Q_INVOKABLE void dragQuickPanel(int dx, int dy)
    {
        if (!m_quickPanel)
            return;

        QScreen *scr = m_quickPanel->screen();
        if (!scr)
            scr = QGuiApplication::primaryScreen();
        const QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);

#ifdef HAVE_LAYER_SHELL_QT
        if (m_useLayerShell) {
            const int maxRight = qMax(0, avail.width() - m_quickPanel->width());
            const int maxBottom = qMax(0, avail.height() - m_quickPanel->height());
            m_marginRight = qBound(0, m_marginRight - dx, maxRight);
            m_marginBottom = qBound(0, m_marginBottom - dy, maxBottom);
            applyLayerMargins();
            return;
        }
#endif
        const int nx = qBound(avail.left(), m_quickPanel->x() + dx,
                              qMax(avail.left(), avail.right() - m_quickPanel->width()));
        const int ny = qBound(avail.top(), m_quickPanel->y() + dy,
                              qMax(avail.top(), avail.bottom() - m_quickPanel->height()));
        m_quickPanel->setPosition(nx, ny);
        m_savedX = nx;
        m_savedY = ny;
        m_hasSavedPos = true;
    }

    Q_INVOKABLE void saveQuickPanelPosition()
    {
        QSettings settings;
#ifdef HAVE_LAYER_SHELL_QT
        if (m_useLayerShell) {
            settings.setValue(QStringLiteral("quickPanel/marginRight"), m_marginRight);
            settings.setValue(QStringLiteral("quickPanel/marginBottom"), m_marginBottom);
            settings.sync();
            return;
        }
#endif
        if (m_quickPanel) {
            m_savedX = m_quickPanel->x();
            m_savedY = m_quickPanel->y();
            m_hasSavedPos = true;
            settings.setValue(QStringLiteral("quickPanel/x"), m_savedX);
            settings.setValue(QStringLiteral("quickPanel/y"), m_savedY);
            settings.sync();
        }
    }

public slots:
    void showWindow()
    {
        if (m_quickPanel)
            m_quickPanel->hide();
        if (!m_window)
            return;
        m_window->show();
        m_window->raise();
        m_window->requestActivate();
    }

    void toggleWindow()
    {
        if (!m_window)
            return;
        if (m_window->isVisible() && m_window->isActive()) {
            m_window->hide();
        } else {
            showWindow();
        }
    }

    void showQuickPanel()
    {
        if (!m_quickPanel) {
            showWindow();
            return;
        }
        applyQuickPanelPosition();
        m_quickPanel->show();
        m_quickPanel->raise();
        m_quickPanel->requestActivate();
    }

    void toggleQuickPanel()
    {
        if (!m_quickPanel) {
            toggleWindow();
            return;
        }
        if (m_quickPanel->isVisible()) {
            saveQuickPanelPosition();
            m_quickPanel->hide();
        } else {
            showQuickPanel();
        }
    }

private:
    void initQuickPanelLayerShell()
    {
#ifdef HAVE_LAYER_SHELL_QT
        if (!m_quickPanel)
            return;
        if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
            return;

        auto *ls = LayerShellQt::Window::get(m_quickPanel);
        if (!ls)
            return;

        m_useLayerShell = true;
        ls->setLayer(LayerShellQt::Window::LayerTop);
        ls->setScope(QStringLiteral("mi-pc-manager-quickpanel"));
        ls->setAnchors(LayerShellQt::Window::Anchors(
            LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorRight));
        ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
        ls->setExclusiveZone(0);
        ls->setWantsToBeOnActiveScreen(true);
        ls->setMargins(QMargins(0, 0, m_marginRight, m_marginBottom));
#endif
    }

    void applyLayerMargins()
    {
#ifdef HAVE_LAYER_SHELL_QT
        if (!m_useLayerShell || !m_quickPanel)
            return;
        if (auto *ls = LayerShellQt::Window::get(m_quickPanel)) {
            ls->setMargins(QMargins(0, 0, m_marginRight, m_marginBottom));
            m_quickPanel->requestUpdate();
        }
#endif
    }

    void applyQuickPanelPosition()
    {
        if (!m_quickPanel)
            return;
#ifdef HAVE_LAYER_SHELL_QT
        if (m_useLayerShell) {
            applyLayerMargins();
            return;
        }
#endif
        if (m_hasSavedPos && m_savedX >= 0 && m_savedY >= 0) {
            m_quickPanel->setPosition(m_savedX, m_savedY);
        } else if (QScreen *scr = QGuiApplication::primaryScreen()) {
            const QRect avail = scr->availableGeometry();
            m_quickPanel->setPosition(
                qMax(avail.left() + 16, avail.right() - m_quickPanel->width() - 16),
                qMax(avail.top() + 16, avail.bottom() - m_quickPanel->height() - 16));
        }
    }

    QWindow *m_window = nullptr;
    QWindow *m_quickPanel = nullptr;
    bool m_useLayerShell = false;
    int m_marginRight = 16;
    int m_marginBottom = 16;
    bool m_hasSavedPos = false;
    int m_savedX = -1;
    int m_savedY = -1;
};

#include "main.moc"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("mi-pc-manager"));
    app.setApplicationDisplayName(QStringLiteral("小米电脑管家"));
    app.setOrganizationName(QStringLiteral("MangoGong"));
    app.setDesktopFileName(QStringLiteral("mi-pc-manager"));
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/mi-pc-manager.svg")));

    const bool toggleMode = app.arguments().contains(QStringLiteral("--toggle"));
    const bool quickMode = app.arguments().contains(QStringLiteral("--quick"));
    const bool openQuick = toggleMode || quickMode;
    const bool startMinimized = app.arguments().contains(QStringLiteral("--minimized"));

    // Single-instance check via session D-Bus (top-right Mi control center key toggles Quick Panel)
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QString::fromLatin1(kDBusService))) {
        QDBusInterface remote(QString::fromLatin1(kDBusService),
                              QString::fromLatin1(kDBusPath),
                              QString::fromLatin1(kDBusService),
                              bus);
        if (remote.isValid()) {
            if (openQuick)
                remote.call(QStringLiteral("toggleQuickPanel"));
            else
                remote.call(QStringLiteral("showWindow"));
            return 0;
        }
    }

    // Load bundled official Google Material Icons Outlined font
    QString materialFontFamily = QStringLiteral("Material Icons Outlined");
    const int fontId = QFontDatabase::addApplicationFont(
        QStringLiteral(":/assets/fonts/MaterialIconsOutlined-Regular.otf"));
    if (fontId >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
        if (!families.isEmpty())
            materialFontFamily = families.first();
    }

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));

    SystemBackend backend;
    auto *controller = new InstanceController(&app);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("materialIconFont"), materialFontFamily);
    engine.rootContext()->setContextProperty(QStringLiteral("windowController"), controller);

    engine.load(QUrl(QStringLiteral("qrc:/src/qml/Main.qml")));

    if (engine.rootObjects().isEmpty())
        return -1;

    auto *mainWindow = qobject_cast<QWindow *>(engine.rootObjects().first());
    auto *quickPanel = mainWindow
                           ? mainWindow->findChild<QWindow *>(QStringLiteral("quickPanel"))
                           : nullptr;
    controller->attachWindows(mainWindow, quickPanel);

    if (mainWindow && (startMinimized || openQuick))
        mainWindow->hide();
    if (openQuick)
        controller->showQuickPanel();

    bus.registerObject(QString::fromLatin1(kDBusPath),
                       controller,
                       QDBusConnection::ExportAllSlots);

    // System tray integration (left click toggles HyperOS Quick Panel, matching Windows UX)
    if (QSystemTrayIcon::isSystemTrayAvailable() && mainWindow) {
        app.setQuitOnLastWindowClosed(false);

        auto *tray = new QSystemTrayIcon(QIcon(QStringLiteral(":/assets/mi-pc-manager.svg")), &app);
        auto *menu = new QMenu();

        QAction *quickAct = menu->addAction(QStringLiteral("快捷控制浮窗"));
        QAction *showAct = menu->addAction(QStringLiteral("打开小米电脑管家"));
        menu->addSeparator();
        QAction *quietAct = menu->addAction(QStringLiteral("静谧模式 (Low Power)"));
        QAction *balAct = menu->addAction(QStringLiteral("均衡模式 (Balanced)"));
        QAction *perfAct = menu->addAction(QStringLiteral("极速模式 (Performance)"));
        menu->addSeparator();
        QAction *shotAct = menu->addAction(QStringLiteral("区域截屏"));
        QAction *quitAct = menu->addAction(QStringLiteral("退出"));

        QObject::connect(quickAct, &QAction::triggered, controller, &InstanceController::toggleQuickPanel);
        QObject::connect(showAct, &QAction::triggered, controller, &InstanceController::showWindow);
        QObject::connect(quietAct, &QAction::triggered, &backend, [&backend]() {
            backend.setPerformanceProfile(QStringLiteral("power-saver"));
        });
        QObject::connect(balAct, &QAction::triggered, &backend, [&backend]() {
            backend.setPerformanceProfile(QStringLiteral("balanced"));
        });
        QObject::connect(perfAct, &QAction::triggered, &backend, [&backend]() {
            backend.setPerformanceProfile(QStringLiteral("performance"));
        });
        QObject::connect(shotAct, &QAction::triggered, &backend, [&backend]() {
            backend.launchScreenshot(true);
        });
        QObject::connect(quitAct, &QAction::triggered, &app, &QApplication::quit);

        QObject::connect(tray, &QSystemTrayIcon::activated, controller,
                         [controller](QSystemTrayIcon::ActivationReason reason) {
                             if (reason == QSystemTrayIcon::Trigger)
                                 controller->toggleQuickPanel();
                         });

        auto updateTooltip = [tray, &backend]() {
            const QString lim = backend.chargeLimitSupported()
                                    ? QStringLiteral(" · 上限 %1%").arg(backend.chargeLimit())
                                    : QString();
            tray->setToolTip(QStringLiteral("小米电脑管家\n电量 %1%%2 · %3")
                                 .arg(backend.batteryCapacity())
                                 .arg(lim, backend.performanceProfile()));
        };
        QObject::connect(&backend, &SystemBackend::dataChanged, tray, updateTooltip);
        updateTooltip();

        tray->setContextMenu(menu);
        tray->show();
    }

    return app.exec();
}
