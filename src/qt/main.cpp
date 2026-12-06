#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#ifdef Q_OS_ANDROID
#include <QQuickWindow>
#include <android/log.h>
#endif
#include <QStandardPaths>
#include <QTimer>

#include "game_controller.hpp"

int main(int argc, char** argv)
{
#ifdef Q_OS_ANDROID
    __android_log_write(ANDROID_LOG_INFO, "Chess37", "Chess Android native entry");
#endif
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
#ifdef Q_OS_ANDROID
        __android_log_write(ANDROID_LOG_INFO, "Chess37", "Chess Android loading QML");
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
            [&app](QObject* root, const QUrl&) {
                auto* window = qobject_cast<QQuickWindow*>(root);
                if (!window) {
                    __android_log_write(ANDROID_LOG_ERROR, "Chess37", "Could not load the Chess37 window");
                    return;
                }
                QObject::connect(window, &QQuickWindow::sceneGraphError, &app,
                    [](QQuickWindow::SceneGraphError, const QString& message) {
                        __android_log_write(ANDROID_LOG_ERROR, "Chess37", qPrintable(message));
                    });
                QObject::connect(window, &QQuickWindow::afterFrameEnd, &app, [] {
                    __android_log_write(ANDROID_LOG_INFO, "Chess37", "Chess Android UI ready");
                }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
                __android_log_write(ANDROID_LOG_INFO, "Chess37", "Chess Android QML window created");
                window->update();
            });
#endif
        engine.loadFromModule(QStringLiteral("Chess"), QStringLiteral("Main"));
        exitCode = engine.rootObjects().isEmpty() ? 1 : app.exec();
    }
    audio_shutdown();
    return exitCode;
}
