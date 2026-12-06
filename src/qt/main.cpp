#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#ifdef Q_OS_ANDROID
#include <QQuickWindow>
#endif
#include <QStandardPaths>
#include <QTimer>

#include "game_controller.hpp"

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        if (QByteArrayView(argv[i]) != QByteArrayView("--lan-tls-smoke-test")) continue;
        QCoreApplication probe(argc, argv);
        const bool ok = lan::localTlsProbe();
        qInfo("%s", ok ? "Chess LAN TLS exchange passed" : "Chess LAN TLS exchange failed");
        return ok ? 0 : 1;
    }
    QGuiApplication app(argc, argv);
    Q_INIT_RESOURCE(chess_assets);
    // Keep the Qt configuration directory used by earlier releases.
    app.setApplicationName(QStringLiteral("Chess"));
    app.setOrganizationName(QStringLiteral("Chess"));
    app.setApplicationDisplayName(QStringLiteral("Chess37"));
    app.setDesktopFileName(QStringLiteral("chess-in-c"));
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/icons/app_icon.png")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    if (qEnvironmentVariableIsEmpty("CHESS_CONFIG_DIR"))
        qputenv("CHESS_CONFIG_DIR", QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation).toUtf8());
#endif

    audio_init();
    int exitCode;
    {
        GameController game;
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("game"), QVariant::fromValue(&game)}});
        bool qmlHealthy = true;
        if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
            QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app,
                [&](const QList<QQmlError>&) { qmlHealthy = false; });
            QTimer::singleShot(350, &engine, [&] {
                app.exit(qmlHealthy ? 0 : 1);
            });
        }
        engine.loadFromModule(QStringLiteral("Chess"), QStringLiteral("Main"));
#ifdef Q_OS_ANDROID
        if (!engine.rootObjects().isEmpty()) {
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            if (window) {
                QObject::connect(window, &QQuickWindow::frameSwapped, &app, [] {
                    qInfo("Chess Android UI ready");
                }, Qt::SingleShotConnection);
            }
        }
#endif
        exitCode = engine.rootObjects().isEmpty() ? 1 : app.exec();
    }
    audio_shutdown();
    return exitCode;
}
