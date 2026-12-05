#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>

#include "game_controller.hpp"

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    Q_INIT_RESOURCE(chess_assets);
    app.setApplicationName(QStringLiteral("Chess"));
    app.setOrganizationName(QStringLiteral("Chess"));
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
        engine.loadFromModule(QStringLiteral("Chess"), QStringLiteral("Main"));
        exitCode = engine.rootObjects().isEmpty() ? 1 : app.exec();
    }
    audio_shutdown();
    return exitCode;
}
