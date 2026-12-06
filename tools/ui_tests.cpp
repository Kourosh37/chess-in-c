#include "game_controller.hpp"
#include "game_record.hpp"

#include <QJsonArray>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <QSettings>
#include <QScopeGuard>
#include <QTest>
#include <QUuid>

namespace {
QList<AudioSfx> heardEffects;
bool soundEnabled = true;
}

// Record requested playback without relying on speakers or a CI audio device.
void audio_play(AudioSfx effect)
{
    if (soundEnabled)
        heardEffects.append(effect);
}
bool audio_is_loaded(AudioSfx) { return true; }
void audio_set_enabled(bool enabled) { soundEnabled = enabled; }
void audio_set_sfx_volume(float) {}
void audio_set_menu_music_volume(float) {}
void audio_set_game_music_volume(float) {}
void audio_set_menu_music_active(bool) {}
void audio_set_game_music_active(bool) {}

class UiTests : public QObject {
    Q_OBJECT

    template<typename Action>
    void withWindow(Action action)
    {
        GameController game;
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("game"), QVariant::fromValue(&game)}});
        engine.load(QUrl::fromLocalFile(QStringLiteral(CHESS_QML_DIR "/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(window);
        QCOMPARE(window->title(), QStringLiteral("Chess37"));
        QVERIFY(QTest::qWaitForWindowExposed(window));
        action(*window, game);
    }

    QQuickItem* findItem(QQuickItem* parent, const QString& name)
    {
        if (parent->objectName() == name)
            return parent;
        for (auto* child : parent->childItems())
            if (auto* result = findItem(child, name))
                return result;
        return nullptr;
    }

    QQuickItem* item(QQuickWindow& window, const QString& name)
    {
        return findItem(window.contentItem(), name);
    }

    void click(QQuickWindow& window, const QString& name)
    {
        // Let Quick lay out newly loaded pages and finish delivering the previous click.
        QTest::qWait(35);
        QQuickItem* target = nullptr;
        QTRY_VERIFY((target = item(window, name)) && target->isVisible());
        const auto center = target->mapToScene(QPointF(target->width() / 2, target->height() / 2)).toPoint();
        QVERIFY(QRect(QPoint(), window.size()).contains(center));
        if (touch_) {
            QTest::touchEvent(&window, touch_).press(0, center).commit();
            QTest::touchEvent(&window, touch_).release(0, center).commit();
        } else {
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center);
        }
    }

    void move(QQuickWindow& window, const char* uci)
    {
        const auto square = [](char file, char rank) { return (rank - '1') * 8 + file - 'a'; };
        click(window, QStringLiteral("square%1").arg(square(uci[0], uci[1])));
        click(window, QStringLiteral("square%1").arg(square(uci[2], uci[3])));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDirectory_.isValid());
        qputenv("CHESS_CONFIG_DIR", settingsDirectory_.path().toUtf8());
        Q_INIT_RESOURCE(chess_assets);
        QQuickStyle::setStyle(QStringLiteral("Basic"));
    }

    void localNetworkGame()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("lanButton"));
            QVERIFY(item(window, QStringLiteral("lanScreen")));
            click(window, QStringLiteral("lanCreateRoom"));
            click(window, QStringLiteral("lanOpenRoom"));
            auto* host = game.lanSession();
            QTRY_COMPARE(host->phase(), lan::Session::Lobby);
            window.resize(320, 420);
            auto* code = item(window, QStringLiteral("lanRoomCode"));
            QVERIFY(code && code->property("text").toString().size() == 14);
            auto* qr = item(window, QStringLiteral("lanQrImage"));
            QVERIFY(!qr || !qr->isVisible());
            click(window, QStringLiteral("lanShowQr"));
            QTRY_VERIFY((qr = item(window, QStringLiteral("lanQrImage"))) && qr->isVisible());
            QTRY_COMPARE(qr->property("status").toInt(), 1);
            QVERIFY(qr->mapToScene({qr->width(), qr->height()}).y() <= window.height());
            QTest::keyClick(&window, Qt::Key_Escape);
            QTRY_VERIFY(!qr->isVisible());

            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            lan::Session guest(directory.path());
            QVERIFY(guest.join(host->addresses().last(), QStringLiteral("Guest"), host->fingerprint()));
            QTRY_COMPARE(host->pendingPlayer(), QStringLiteral("Guest"));
            click(window, QStringLiteral("lanApprove"));
            QTRY_COMPARE(guest.phase(), lan::Session::Ready);
            guest.ready();
            QTRY_COMPARE(guest.phase(), lan::Session::Running);
            QTRY_VERIFY(game.active() && game.networkMatch());

            window.resize(320, 420);
            auto* board = item(window, QStringLiteral("matchBoard"));
            QVERIFY(board);
            QTRY_VERIFY(board->width() >= 170 && board->mapToScene({board->width(), 0}).x() <= window.width());
            const auto stablePosition = board->mapToScene({0, 0});
            if (game.flipped()) {
                QVERIFY(!game.playable());
                QVERIFY(guest.sendAction(QStringLiteral("move"), QStringLiteral("e2e4")));
                QTRY_VERIFY(game.playable());
                move(window, "e7e5");
                QTRY_COMPARE(guest.match().moves.size(), 2);
            } else {
                QVERIFY(game.playable());
                move(window, "e2e4");
                QTRY_COMPARE(guest.match().moves.size(), 1);
            }
            QVERIFY(!game.canUndo());
            QVERIFY(!game.canRedo());
            guest.leave();
            QTRY_COMPARE(host->phase(), lan::Session::Reconnecting);
            QVERIFY(!game.playable());
            QVERIFY(game.active());
            QCOMPARE(board->mapToScene({0, 0}), stablePosition);
            game.leave();
            QVERIFY(!game.active());
        });
    }

    void responsiveLocalMatch()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("localButton"));
            click(window, QStringLiteral("startLocalButton"));
            QVERIFY(game.active());
            QVERIFY(game.local());

            auto* board = item(window, QStringLiteral("matchBoard"));
            auto* details = item(window, QStringLiteral("matchDetails"));
            QVERIFY(board && details);
            QTRY_VERIFY(board->width() >= 680);
            QCOMPARE(board->width(), board->height());
            QVERIFY(board->width() >= 2.5 * details->width());
            QTRY_VERIFY(details->mapToScene({0, details->height()}).y() <= window.height());
            QTRY_VERIFY(board->mapToScene({0, board->height()}).y() < window.height());

            QTRY_VERIFY(details->mapToScene({0, 0}).x() > board->mapToScene({board->width(), 0}).x());
            for (const int width : {800, 799, 600, 390, 320}) {
                window.resize(width, 860);
                QTRY_COMPARE(window.width(), width);
                QTRY_VERIFY(board->width() > 0 && board->width() <= width);
                const auto topLeft = board->mapToScene({0, 0});
                QVERIFY(topLeft.x() >= 0);
                if (width < 800)
                    QTRY_VERIFY(details->mapToScene({0, 0}).y() > board->mapToScene({0, board->height()}).y());
            }
            window.resize(680, 430);
            QTRY_VERIFY(details->mapToScene({0, 0}).x() > board->mapToScene({board->width(), 0}).x());
            QTRY_VERIFY(board->mapToScene({0, board->height()}).y() < window.height());
            auto* viewport = item(window, QStringLiteral("matchViewport"));
            QVERIFY(viewport && !viewport->property("contentY").isValid());
            window.resize(320, 420);
            QTRY_COMPARE(window.size(), QSize(320, 420));
            QTRY_VERIFY(details->mapToScene({0, details->height()}).y() <= window.height());
            QTRY_VERIFY(board->width() > 0 && board->width() == board->height());
            auto* history = item(window, QStringLiteral("moveHistory"));
            QVERIFY(history && history->height() > 0);

            window.resize(390, 844);
            QTRY_COMPARE(board->width(), 362.0);
            touch_ = QTest::createTouchDevice();
            move(window, "e2e4");
            touch_ = nullptr;
            QTRY_COMPARE(game.history().size(), 1);
            QVERIFY(game.flipped());
            move(window, "d7d5");
            move(window, "e4d5");
            QCOMPARE(game.history().size(), 3);
            QCOMPARE(game.whiteCaptures().size(), 1);
            QVERIFY(game.blackCaptures().isEmpty());

            for (const auto* uci : {"g8f6", "g1f3", "e7e6", "d2d4"})
                move(window, uci);
            window.resize(320, 420);
            QTRY_VERIFY(history->property("contentHeight").toReal() > history->height());
            const auto boardPosition = board->mapToScene({0, 0});
            QVERIFY(QMetaObject::invokeMethod(history, "positionViewAtBeginning"));
            const auto firstMove = history->property("contentY").toReal();
            QVERIFY(QMetaObject::invokeMethod(history, "positionViewAtEnd"));
            QTRY_VERIFY(history->property("contentY").toReal() > firstMove);
            QCOMPARE(board->mapToScene({0, 0}), boardPosition);

            click(window, QStringLiteral("homeButton"));
            QTest::keyClick(&window, Qt::Key_Escape);
            QVERIFY(game.active());
        });
    }

    void fixedLocalBoard()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            window.resize(320, 620);
            click(window, QStringLiteral("localButton"));
            click(window, QStringLiteral("rotateBoardSetting"));
            click(window, QStringLiteral("startLocalButton"));
            QVERIFY(game.active() && game.local());
            move(window, "e2e4");
            QVERIFY(game.blackTurn());
            QVERIFY(!game.flipped());
            move(window, "e7e5");
            QCOMPARE(game.history().size(), 2);
            QVERIFY(!game.flipped());
        });
    }

    void promotionAndCheckmate()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.start(true);
            for (const auto* uci : {"a2a4", "h7h5", "a4a5", "h5h4", "a5a6", "h4h3", "a6b7", "h3g2", "b7a8"})
                move(window, uci);
            QVERIFY(game.promotionPending());
            game.promote(PIECE_KNIGHT);
            QVERIFY(!game.promotionPending());
            QCOMPARE(game.whiteCaptures().size(), 2);
            QCOMPARE(game.blackCaptures().size(), 1);
            QVERIFY(game.history().last().endsWith(QStringLiteral("=N")));

            game.start(true);
            for (const auto* uci : {"f2f3", "e7e5", "g2g4", "d8h4"})
                move(window, uci);
            QVERIFY(game.finished());
            QCOMPARE(game.status(), QStringLiteral("Black wins by checkmate"));
        });
    }

    void liveMatchSettings()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            const auto prior = game.settings();
            game.setSetting(QStringLiteral("turnTime"), 30);
            game.start(true, false, false);
            move(window, "e2e4");
            auto* board = item(window, QStringLiteral("matchBoard"));
            QVERIFY(board);
            click(window, QStringLiteral("settingsButton"));
            QVERIFY(!board->isVisible());
            click(window, QStringLiteral("settingsTab-rules"));
            click(window, QStringLiteral("liveRotateBoardSetting"));
            QVERIFY(game.rotateLocalBoard() && game.flipped());
            for (const auto* key : {"difficultySetting", "timerSetting", "touchMoveSetting"}) {
                auto* setting = item(window, QString::fromLatin1(key));
                QVERIFY(setting && !setting->isVisible());
            }
            click(window, QStringLiteral("settingsTab-board"));
            click(window, QStringLiteral("emeraldThemeSetting"));
            QCOMPARE(game.settings().value(QStringLiteral("theme")).toInt(), 1);
            game.setSetting(QStringLiteral("turnTime"), 0);
            game.setSetting(QStringLiteral("touchMove"), !prior.value(QStringLiteral("touchMove")).toBool());
            QCOMPARE(game.settings().value(QStringLiteral("turnTime")).toInt(), 30);
            QCOMPARE(game.settings().value(QStringLiteral("touchMove")), prior.value(QStringLiteral("touchMove")));
            click(window, QStringLiteral("doneOrLeaveButton"));
            QCOMPARE(item(window, QStringLiteral("matchBoard")), board);
            QVERIFY(board->isVisible());
            QCOMPARE(game.history().size(), 1);
            move(window, "e7e5");
            QCOMPARE(game.history().size(), 2);

            game.start(false);
            click(window, QStringLiteral("settingsButton"));
            auto* rotation = item(window, QStringLiteral("liveRotateBoardSetting"));
            QVERIFY(rotation && !rotation->isVisible());
            auto* difficulty = item(window, QStringLiteral("difficultyOption3"));
            QVERIFY(difficulty && difficulty->isVisible());
            difficulty->forceActiveFocus();
            QTest::keyClick(&window, Qt::Key_Space);
            QTRY_COMPARE(game.settings().value(QStringLiteral("difficultyLevel")).toInt(), 3);
            click(window, QStringLiteral("settingsTab-sound"));
            click(window, QStringLiteral("soundSetting"));
            QCOMPARE(game.settings().value(QStringLiteral("sound")).toBool(),
                     !prior.value(QStringLiteral("sound")).toBool());
            click(window, QStringLiteral("doneOrLeaveButton"));
            QVERIFY(game.active() && !game.local());
            game.leave();
            for (const auto* key : {"theme", "sound", "turnTime", "difficultyLevel"})
                game.setSetting(QString::fromLatin1(key), prior.value(QString::fromLatin1(key)));
        });
    }

    void pieceStyleUpdatesBoardAndCaptures()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.start(true, false, false);
            for (const auto* uci : {"e2e4", "d7d5", "e4d5"})
                move(window, uci);
            auto* square = item(window, QStringLiteral("square35"));
            QVERIFY(square);
            auto* piece = findItem(square, QStringLiteral("boardPiece"));
            auto* capture = item(window, QStringLiteral("capturedPiece"));
            QVERIFY(piece && capture);
            click(window, QStringLiteral("settingsButton"));
            auto* option = item(window, QStringLiteral("pieceStyleOption3"));
            QVERIFY(option && option->isVisible());
            auto* preview = findItem(option, QStringLiteral("stylePreviewPiece0"));
            QVERIFY(preview);
            QTRY_COMPARE(preview->property("status").toInt(), 1);
            QCOMPARE(preview->property("source").toUrl().path(), QStringLiteral("/assets/pieces/legacy/wn.png"));
            click(window, QStringLiteral("pieceStyleOption3"));
            QVERIFY(option->property("checked").toBool());
            QTRY_COMPARE(game.settings().value(QStringLiteral("pieceSet")).toInt(), 3);
            click(window, QStringLiteral("doneOrLeaveButton"));
            QCOMPARE(piece->property("source").toUrl().path(), QStringLiteral("/assets/pieces/legacy/wp.png"));
            QCOMPARE(capture->property("source").toUrl().path(), QStringLiteral("/assets/pieces/legacy/bp.png"));
            QTRY_COMPARE(piece->property("status").toInt(), 1);
            QTRY_COMPARE(capture->property("status").toInt(), 1);
            game.setSetting(QStringLiteral("pieceSet"), 1);
            QTRY_COMPARE(piece->property("source").toUrl().path(), QStringLiteral("/assets/pieces/studio/wp.png"));
            QTRY_COMPARE(piece->property("status").toInt(), 1);
            game.setSetting(QStringLiteral("pieceSet"), 0);
        });
    }

    void continueSavedPracticeGame()
    {
        QStringList played;
        QVariantList squares;
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.setSetting(QStringLiteral("difficultyLevel"), 0);
            game.setSetting(QStringLiteral("turnTime"), 30);
            game.startComputer(true, false);
            move(window, "e2e4");
            QTRY_COMPARE(game.history().size(), 2);
            QTRY_COMPARE(game.latestReview().value(QStringLiteral("grade")).toInt(), int(MoveGrade::Book));
            played = game.history();
            squares = game.squares();
            game.undo();
            QTRY_VERIFY(game.canRedo());
            game.leave();
            QVERIFY(!game.active());
        });
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("continueButton"));
            QVERIFY(game.active() && game.practice() && game.canRedo());
            QCOMPARE(game.history().size(), 0);
            QVERIFY(!game.clock().isEmpty());
            game.redo();
            QTRY_COMPARE(game.history(), played);
            QCOMPARE(game.squares(), squares);
            QCOMPARE(game.latestReview().value(QStringLiteral("grade")).toInt(), int(MoveGrade::Book));
            game.leave();
            game.setSetting(QStringLiteral("difficultyLevel"), 2);
            game.setSetting(QStringLiteral("turnTime"), 0);
        });
    }

    void compactPagesKeepNavigationAndControlsVisible()
    {
        withWindow([&](QQuickWindow& window, GameController&) {
            const auto fits = [&](const char* name) {
                const auto* control = item(window, QString::fromLatin1(name));
                if (!control || !control->isVisible() || control->height() <= 0) return false;
                const auto corner = control->mapToScene({control->width(), control->height()});
                return corner.x() <= window.width() && corner.y() <= window.height();
            };

            for (const auto& size : {QSize(320, 420), QSize(390, 844), QSize(680, 430), QSize(1240, 860)}) {
                window.resize(size);
                QTRY_VERIFY(fits("practiceButton") && fits("openPuzzlesButton"));
                click(window, QStringLiteral("settingsButton"));
                click(window, QStringLiteral("settingsTab-board"));
                QTRY_VERIFY(fits("pieceStyleOption3") && fits("emeraldThemeSetting"));
                click(window, QStringLiteral("settingsTab-sound"));
                QTRY_VERIFY(fits("gameMusicSlider"));
                click(window, QStringLiteral("backButton"));
                click(window, QStringLiteral("openAnalysisButton"));
                QTRY_VERIFY(fits("studyBoard") && fits("editPositionButton"));
                click(window, QStringLiteral("editPositionButton"));
                QTRY_VERIFY(fits("studyBoard"));
                click(window, QStringLiteral("backButton"));
                QTRY_VERIFY(fits("editPositionButton"));
                click(window, QStringLiteral("backButton"));
                QTRY_VERIFY(fits("practiceButton"));
            }
        });
    }

    void lightThemeAndHistorySymbols()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("settingsButton"));
            click(window, QStringLiteral("settingsTab-board"));
            click(window, QStringLiteral("lightThemeSetting"));
            QCOMPARE(game.settings().value(QStringLiteral("theme")).toInt(), int(THEME_LIGHT));
            QCOMPARE(window.color(), QColor(QStringLiteral("#f5f4ed")));
            click(window, QStringLiteral("backButton"));
            game.start(true, false);
            move(window, "e2e4");
            QTRY_COMPARE(game.historyPieces(), QStringList{QStringLiteral("wp")});
            auto* icon = item(window, QStringLiteral("historyPiece"));
            QVERIFY(icon && icon->isVisible());
            QCOMPARE(icon->property("piece").toString(), QStringLiteral("wp"));
            click(window, QStringLiteral("settingsButton"));
            click(window, QStringLiteral("settingsTab-board"));
            click(window, QStringLiteral("boardThemeOption0"));
            QCOMPARE(game.settings().value(QStringLiteral("theme")).toInt(), int(THEME_CLASSIC));
        });
    }

    void analysisStartsFromItsMainAction()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            window.resize(320, 420);
            click(window, QStringLiteral("openAnalysisButton"));
            QVERIFY(!game.study()->analysisEnabled());
            click(window, QStringLiteral("studyEngineButton"));
            QVERIFY(game.study()->analysisEnabled());
            QTRY_VERIFY(!game.study()->analysisLines().isEmpty());
            QTest::keyClick(&window, Qt::Key_Escape);
            QVERIFY(item(window, QStringLiteral("studyBoard"))->isVisible());
        });
    }

    void settingsAndComputer()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            window.resize(390, 844);
            click(window, QStringLiteral("settingsButton"));
            auto* difficulty = item(window, QStringLiteral("difficultyOption2"));
            QVERIFY(difficulty && difficulty->property("checked").toBool());
            click(window, QStringLiteral("difficultyOption0"));
            QTRY_COMPARE(game.settings().value(QStringLiteral("difficultyLevel")).toInt(), 0);
            auto* settings = item(window, QStringLiteral("settingsViewport"));
            QVERIFY(settings && !settings->property("contentItem").isValid());
            click(window, QStringLiteral("settingsTab-rules"));
            click(window, QStringLiteral("timerSetting"));
            auto* selected = item(window, QStringLiteral("timerOption0"));
            QVERIFY(selected && selected->isVisible());
            QCOMPARE(selected->property("selected").toBool(), true);
            QCOMPARE(selected->property("contentItem").value<QQuickItem*>()->property("color").value<QColor>(),
                     QColor(QStringLiteral("#132120")));
            QTest::keyClick(&window, Qt::Key_Escape);
            click(window, QStringLiteral("touchMoveSetting"));
            QVERIFY(game.settings().value(QStringLiteral("touchMove")).toBool());
            game.setSetting(QStringLiteral("turnTime"), 30);
            click(window, QStringLiteral("homeButton"));
            click(window, QStringLiteral("practiceButton"));
            click(window, QStringLiteral("playBlackButton"));
            QVERIFY(game.active());
            QVERIFY(game.practice());
            QVERIFY(game.flipped());
            QTRY_COMPARE(game.history().size(), 1);
            QVERIFY(game.blackTurn());
            QVERIFY(!game.thinking());
            QVERIFY(!game.clock().isEmpty());
            game.leave();
            game.start(false, true);
            game.leave();
            game.start(true);
            move(window, "e2e4");
            QTest::qWait(100);
            QCOMPARE(game.history().size(), 1);
        });
        withWindow([&](QQuickWindow&, GameController& game) {
            QVERIFY(game.settings().value(QStringLiteral("touchMove")).toBool());
            QCOMPARE(game.settings().value(QStringLiteral("difficulty")).toInt(), 0);
            QCOMPARE(game.settings().value(QStringLiteral("turnTime")).toInt(), 30);
        });
    }

    void archivePgnAndVariations()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("openLibraryButton"));
            QVERIFY(item(window, QStringLiteral("studyLibraryTab")));
            auto* study = game.study();
            const auto imported = QStringLiteral("[White \"Ada\"]\n[Black \"Grace\"]\n[Result \"*\"]\n\n"
                                                 "1. e4 {opening} (1. d4 d5) e5 2. Nf3 Nc6 *");
            QVERIFY(study->pastePgn(imported));
            QCOMPARE(study->moves(), (QStringList{"e4", "e5", "Nf3", "Nc6"}));
            const auto finalPosition = study->fen();
            study->seek(2);
            study->selectSquare(5);
            study->selectSquare(26);
            QVERIFY(study->variation());
            QCOMPARE(study->moves().last(), QStringLiteral("Bc4"));
            study->returnToGame();
            study->seek(4);
            QCOMPARE(study->fen(), finalPosition);
            QVERIFY(!study->pastePgn(QStringLiteral("1. Qh8 *")));
            QCOMPARE(study->fen(), finalPosition);
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto file = QUrl::fromLocalFile(directory.filePath(QStringLiteral("saved game.pgn")));
            QVERIFY(study->exportPgn(file));
            QVERIFY(study->importPgn(file));
            QCOMPARE(study->fen(), finalPosition);
            QVERIFY(!study->games().isEmpty());
            QVERIFY(study->pgn().contains(QStringLiteral("(1. d4 d5)")));
        });
    }

    void seriousComputerGameDisablesTakebacks()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            window.resize(320, 620);
            click(window, QStringLiteral("seriousButton"));
            click(window, QStringLiteral("playWhiteButton"));
            QVERIFY(game.active() && !game.local() && !game.practice());
            move(window, "e2e4");
            QTRY_COMPARE(game.history().size(), 2);
            QVERIFY(game.moveReviews().isEmpty());
            QVERIFY(game.latestReview().isEmpty());
            auto* undo = item(window, QStringLiteral("undoButton"));
            auto* redo = item(window, QStringLiteral("redoButton"));
            QVERIFY(undo && !undo->isVisible());
            QVERIFY(redo && !redo->isVisible());
            QVERIFY(!game.canUndo() && !game.canRedo());
            const auto played = game.history();
            QTest::keySequence(&window, QKeySequence::Undo);
            QTest::keySequence(&window, QKeySequence::Redo);
            game.undo();
            game.redo();
            QCOMPARE(game.history(), played);
        });
    }

    void practiceMoveReviewsFollowTakebacksAndBranches()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            window.resize(320, 420);
            game.startComputer(true, false);
            move(window, "e2e4");
            const auto grade = [&] { return game.latestReview().value(QStringLiteral("grade")).toInt(); };
            QTRY_COMPARE(grade(), static_cast<int>(MoveGrade::Book));
            auto* badge = item(window, QStringLiteral("latestMoveGrade"));
            QVERIFY(badge && badge->isVisible());
            QVERIFY(badge->mapToScene({badge->width(), badge->height()}).y() <= window.height());
            QTRY_COMPARE(game.history().size(), 2);
            QCOMPARE(game.moveReviews().size(), 2);
            QVERIFY(game.moveReviews().at(1).toMap().isEmpty());
            game.undo();
            QTRY_VERIFY(game.moveReviews().isEmpty());
            QVERIFY(game.latestReview().isEmpty());
            game.redo();
            QTRY_COMPARE(game.history().size(), 2);
            QCOMPARE(grade(), static_cast<int>(MoveGrade::Book));

            game.undo();
            QTRY_VERIFY(game.playable());
            move(window, "h2h3");
            QVERIFY(!game.canRedo());
            QTRY_VERIFY(grade() > static_cast<int>(MoveGrade::Book));
            QVERIFY(game.latestReview().value(QStringLiteral("symbol")).toString().size() > 0);
            game.leave();
            QVERIFY(game.latestReview().isEmpty());
        });
    }

    void offlinePuzzlesCanBeSolvedAndRetried()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("openPuzzlesButton"));
            QVERIFY(item(window, QStringLiteral("studyPuzzlesTab")));
            auto* study = game.study();
            QVERIFY(study->puzzles().size() >= 1206);
            const auto selectMove = [&](int from, int to) {
                study->selectSquare(from);
                study->selectSquare(to);
                QVERIFY(study->puzzleSolved());
            };
            QVERIFY(!study->openPuzzle(QStringLiteral("back-rank")));
            QVERIFY(!study->openPuzzle(QStringLiteral("smothered")));
            click(window, QStringLiteral("resumePuzzlePath"));
            QCOMPARE(study->puzzleId(), QStringLiteral("queen-net"));
            selectMove(46, 54);
            QVERIFY(!study->openPuzzle(QStringLiteral("black-back-rank")));
            click(window, QStringLiteral("nextPuzzleButton"));
            QCOMPARE(study->puzzleId(), QStringLiteral("back-rank"));
            selectMove(4, 60);
            QVERIFY(study->openPuzzle(QStringLiteral("black-back-rank")));
            selectMove(60, 4);
            {
                QSettings completed(settingsDirectory_.filePath(QStringLiteral("puzzles.ini")), QSettings::IniFormat);
                QVariantMap original;
                for (const auto& key : completed.allKeys()) original.insert(key, completed.value(key));
                const auto restore = qScopeGuard([&] {
                    completed.clear();
                    for (auto item = original.cbegin(); item != original.cend(); ++item)
                        completed.setValue(item.key(), item.value());
                    completed.sync();
                });
                for (const auto& entry : study->puzzles()) {
                    const auto data = entry.toMap();
                    if (data.contains(QStringLiteral("number")))
                        completed.setValue(data.value(QStringLiteral("id")).toString(), true);
                }
                completed.sync();
                StudyController verifier;
                verifier.refreshPuzzles();
                for (const auto& entry : verifier.puzzles()) {
                    const auto id = entry.toMap().value(QStringLiteral("id")).toString();
                    QVERIFY2(verifier.openPuzzle(id), qPrintable(id));
                }
            }
            QVERIFY(study->openPuzzle(QStringLiteral("smothered")));
            window.resize(320, 420);
            auto* board = item(window, QStringLiteral("studyBoard"));
            QVERIFY(board && board->isVisible());
            QTRY_VERIFY(board->width() > 0);
            QTest::qWait(50);
            const auto boardPosition = board->mapToScene({0, 0});
            const auto boardSize = board->size();
            QVERIFY(board->mapToScene({board->width(), board->height()}).y() <= window.height());
            heardEffects.clear();
            study->selectSquare(44);
            study->selectSquare(62);
            QVERIFY(study->puzzleWaiting());
            QCOMPARE(study->ply(), 1);
            QTRY_COMPARE(study->ply(), 2);
            QVERIFY(!study->puzzleSolved());
            study->selectSquare(47);
            study->selectSquare(53);
            QVERIFY(study->puzzleSolved());
            QVERIFY(!study->puzzleExplanation().isEmpty());
            QVERIFY(heardEffects.contains(AUDIO_SFX_CAPTURE));
            QVERIFY(heardEffects.contains(AUDIO_SFX_VICTORY));
            QCOMPARE(board->mapToScene({0, 0}), boardPosition);
            QCOMPARE(board->size(), boardSize);
            click(window, QStringLiteral("puzzleHintOrExplain"));
            QTest::keyClick(&window, Qt::Key_Escape);
            study->restartPuzzle();
            QVERIFY(study->puzzleActive() && !study->puzzleSolved());
            QCOMPARE(study->ply(), 0);
            study->refreshPuzzles();
            bool recorded = false;
            for (const auto& entry : study->puzzles())
                if (entry.toMap().value(QStringLiteral("id")) == QStringLiteral("smothered"))
                    recorded = entry.toMap().value(QStringLiteral("solved")).toBool();
            QVERIFY(recorded);

            const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            const QJsonObject step{{"move", "d2d4"}, {"best", "e2e4"}, {"grade", int(MoveGrade::Miss)}};
            QVERIFY(game_record::write(id, {{"schema", 1}, {"cursor", 1}, {"finished", true},
                                           {"moves", QJsonArray{step}}}));
            study->refreshPuzzles();
            const auto retry = QStringLiteral("retry/%1/0/d2d4").arg(id);
            bool listed = false;
            for (const auto& entry : study->puzzles())
                listed |= entry.toMap().value(QStringLiteral("id")).toString() == retry;
            QVERIFY(listed);
            QVERIFY(study->openPuzzle(retry));
            study->selectSquare(12);
            study->selectSquare(28);
            QVERIFY(study->puzzleSolved());
        });
    }

    void studyPositionEditorAndLines()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            click(window, QStringLiteral("openLibraryButton"));
            auto* study = game.study();
            study->editPosition();
            study->clearSetup();
            QVERIFY(!study->applySetup());
            study->setSetupPiece(5);
            study->selectSquare(45);
            study->setSetupPiece(11);
            study->selectSquare(63);
            study->setSetupPiece(4);
            study->selectSquare(46);
            QVERIFY(study->applySetup());
            QCOMPARE(study->fen(), QStringLiteral("7k/8/5KQ1/8/8/8/8/8 w - - 0 1"));
            QVERIFY(!study->loadFen(QStringLiteral("7k/8/5KQ1/8/8/8/8/8 w K - 0 1")));
            study->setAnalysisEnabled(true);
            QTRY_VERIFY(!study->analysing());
            QCOMPARE(study->analysisLines().size(), 3);
            QVERIFY(study->analysisLines().first().toMap().value(QStringLiteral("line")).toString().contains('#'));
            study->playSuggestion(0);
            QCOMPARE(study->ply(), 1);
            QVERIFY(study->moves().last().endsWith('#'));
            study->setAnalysisEnabled(false);
        });
    }

    void pacedComputerMoveAndCancellation()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            // Exercise a wide player label regardless of the platform's default font.
            auto font = window.property("font").value<QFont>();
            font.setStretch(QFont::UltraExpanded);
            font.setPixelSize(36);
            QVERIFY(window.setProperty("font", font));
            window.resize(320, 420);
            QTRY_COMPARE(window.size(), QSize(320, 420));
            const auto prior = game.settings();
            game.setSetting(QStringLiteral("difficultyLevel"), 0);
            game.setSetting(QStringLiteral("turnTime"), 10);
            QElapsedTimer responseTime;
            responseTime.start();
            game.start(false, true);
            QCOMPARE(game.history().size(), 0);
            QTRY_VERIFY(item(window, QStringLiteral("computerThinkingIndicator")));
            auto* indicator = item(window, QStringLiteral("computerThinkingIndicator"));
            auto* strip = indicator->parentItem()->parentItem();
            QTRY_VERIFY(indicator->isVisible() && indicator->width() > 0
                        && indicator->mapToItem(strip, {0, 0}).x() >= 0
                        && indicator->mapToItem(strip, {indicator->width(), 0}).x() <= strip->width()
                        && indicator->mapToScene({indicator->width(), 0}).x() <= window.width());
            auto* dot = findItem(indicator, QStringLiteral("thinkingDot0"));
            QVERIFY(dot);
            QTRY_VERIFY(dot->opacity() < 0.95);
            QTRY_COMPARE(game.history().size(), 1);
            QVERIFY(responseTime.elapsed() >= 1000);
            QVERIFY(!indicator->isVisible());
            QVERIFY(!game.thinking());

            game.start(false);
            game.selectSquare(12);
            game.selectSquare(28);
            QVERIFY(game.thinking());
            QTest::qWait(150);
            QCOMPARE(game.history().size(), 1);
            game.leave();
            game.start(true);
            QTest::qWait(500);
            QVERIFY(game.history().isEmpty());
            QVERIFY(!game.thinking());
            QVERIFY(!item(window, QStringLiteral("computerThinkingIndicator"))->isVisible());
            game.leave();
            game.setSetting(QStringLiteral("turnTime"), prior.value(QStringLiteral("turnTime")));
            game.setSetting(QStringLiteral("difficultyLevel"), prior.value(QStringLiteral("difficultyLevel")));
        });
    }

    void practiceTakebacksPlayMoveAndCaptureEffects()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            const auto prior = game.settings();
            game.setSetting(QStringLiteral("sound"), true);
            game.setSetting(QStringLiteral("difficultyLevel"), 3);
            game.startComputer(true, true);
            QTRY_COMPARE(game.history().size(), 1);
            QVERIFY(game.history().first().contains(QStringLiteral("e2 -> e4")));
            move(window, "d7d5");
            QTRY_COMPARE(game.history().size(), 3);
            QCOMPARE(game.whiteCaptures().size(), 1);

            heardEffects.clear();
            QElapsedTimer pace;
            pace.start();
            game.undo();
            QVERIFY(game.whiteCaptures().isEmpty());
            QVERIFY(!game.canRedo() && !game.playable());
            QCOMPARE(heardEffects, QList{AUDIO_SFX_CAPTURE});
            QTRY_VERIFY(game.canRedo());
            QVERIFY(pace.elapsed() >= 2000);
            QCOMPARE(heardEffects, (QList{AUDIO_SFX_CAPTURE, AUDIO_SFX_MOVE}));
            heardEffects.clear();
            game.redo();
            QCOMPARE(heardEffects, QList{AUDIO_SFX_MOVE});
            QTRY_COMPARE(game.whiteCaptures().size(), 1);
            QCOMPARE(heardEffects, (QList{AUDIO_SFX_MOVE, AUDIO_SFX_CAPTURE}));

            game.setSetting(QStringLiteral("sound"), false);
            heardEffects.clear();
            game.undo();
            QTRY_VERIFY(game.canRedo());
            game.redo();
            QTRY_COMPARE(game.history().size(), 3);
            QVERIFY(heardEffects.isEmpty());

            game.setSetting(QStringLiteral("sound"), true);
            game.startComputer(true, false);
            move(window, "e2e4");
            QTRY_COMPARE(game.history().size(), 2);
            heardEffects.clear();
            game.undo();
            QTRY_VERIFY(game.canRedo());
            game.redo();
            QTRY_COMPARE(game.history().size(), 2);
            QCOMPARE(heardEffects, (QList{AUDIO_SFX_MOVE, AUDIO_SFX_MOVE, AUDIO_SFX_MOVE, AUDIO_SFX_MOVE}));
            QCOMPARE(app_move_sound(MOVE_FLAG_PROMOTION | MOVE_FLAG_CAPTURE), AUDIO_SFX_PROMOTION);

            game.leave();
            game.setSetting(QStringLiteral("sound"), prior.value(QStringLiteral("sound")));
            game.setSetting(QStringLiteral("difficultyLevel"), prior.value(QStringLiteral("difficultyLevel")));
        });
    }

    void undoAndRedoComputerTurns()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.setSetting(QStringLiteral("turnTime"), 0);
            game.setSetting(QStringLiteral("difficultyLevel"), 0);
            game.start(false);
            const auto startingSquares = game.squares();
            QVERIFY(!game.canUndo());
            QVERIFY(!game.canRedo());

            // Cancel a fast reply while it is being held for display.
            game.selectSquare(12);
            game.selectSquare(28);
            QVERIFY(game.thinking());
            QCOMPARE(game.history().size(), 1);
            QTest::qWait(150);
            game.undo();
            QCOMPARE(game.squares(), startingSquares);
            QVERIFY(!game.thinking());
            QVERIFY(game.canRedo());
            game.redo();
            QTRY_COMPARE(game.history().size(), 2);

            const auto played = game.history();
            const auto playedSquares = game.squares();
            click(window, QStringLiteral("undoButton"));
            QTRY_VERIFY(game.history().isEmpty());
            QCOMPARE(game.squares(), startingSquares);
            click(window, QStringLiteral("redoButton"));
            QTRY_COMPARE(game.history(), played);
            QCOMPARE(game.squares(), playedSquares);
            QVERIFY(!game.thinking());

            click(window, QStringLiteral("undoButton"));
            QTRY_VERIFY(game.playable());
            move(window, "d2d4");
            QTRY_COMPARE(game.history().size(), 2);
            QVERIFY(!game.canRedo());
            QVERIFY(game.history().first().contains(QStringLiteral("d2 -> d4")));

            game.start(false, true);
            QTRY_COMPARE(game.history().size(), 1);
            const auto opening = game.history();
            QVERIFY(!game.canUndo());
            move(window, "g8f6");
            QTRY_COMPARE(game.history().size(), 3);
            game.undo();
            QTRY_COMPARE(game.history(), opening);
            QVERIFY(game.flipped());
            QVERIFY(!game.canUndo());
            game.redo();
            QTRY_COMPARE(game.history().size(), 3);

            game.start(true);
            move(window, "e2e4");
            QVERIFY(!game.canUndo());
            QVERIFY(!game.canRedo());
        });
    }

    void repetitionAndDrawClaim()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.setSetting(QStringLiteral("turnTime"), 0);
            const auto cycle = [&] {
                for (const char* uci : {"g1f3", "g8f6", "f3g1", "f6g8"})
                    move(window, uci);
            };
            game.start(true);
            cycle();
            QVERIFY(!game.canClaimDraw());
            cycle();
            QVERIFY(game.canClaimDraw());
            QVERIFY(!game.finished());
            click(window, QStringLiteral("claimDrawButton"));
            QVERIFY(game.finished());
            QCOMPARE(game.status(), QStringLiteral("Draw by repetition"));

            game.start(true);
            for (int repeat = 0; repeat < 4; ++repeat) cycle();
            QVERIFY(game.finished());
            QCOMPARE(game.status(), QStringLiteral("Draw by repetition"));
        });
    }

    void bankClockAndMatchActions()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.start(true, false, false, 300, 3);
            QCOMPARE(game.whiteClock(), QStringLiteral("5:00"));
            QCOMPARE(game.blackClock(), QStringLiteral("5:00"));
            move(window, "e2e4");
            QCOMPARE(game.whiteClock(), QStringLiteral("5:03"));
            QCOMPARE(game.blackClock(), QStringLiteral("5:00"));
            game.setSuspended(true);
            QTest::qWait(1100);
            QCOMPARE(game.blackClock(), QStringLiteral("5:00"));
            game.setSuspended(false);
            game.leave();
            QVERIFY(game.resume());
            QCOMPARE(game.whiteClock(), QStringLiteral("5:03"));
            QCOMPARE(game.blackClock(), QStringLiteral("5:00"));
            game.agreeDraw();
            QVERIFY(game.finished());
            QCOMPARE(game.status(), QStringLiteral("Draw by agreement"));
            game.rematch();
            QVERIFY(game.active() && !game.finished() && game.local());
            QVERIFY(game.history().isEmpty());
            QCOMPARE(game.whiteClock(), QStringLiteral("5:00"));
            game.resign();
            QCOMPARE(game.status(), QStringLiteral("Black wins by resignation"));
        });
    }

    void moveTimeout()
    {
        withWindow([&](QQuickWindow& window, GameController& game) {
            game.setSetting(QStringLiteral("turnTime"), 10);
            game.start(false);
            const auto priorLosses = game.losses();
            QCOMPARE(game.clock(), QStringLiteral("0:10"));
            move(window, "e2e4");
            QTRY_COMPARE(game.history().size(), 2);
            QTRY_VERIFY_WITH_TIMEOUT(game.finished(), 12000);
            QCOMPARE(game.status(), QStringLiteral("Black wins on time"));
            QCOMPARE(game.clock(), QStringLiteral("0:00"));
            QCOMPARE(game.losses(), priorLosses + 1);

            game.undo();
            QTRY_COMPARE(game.history().size(), 0);
            QVERIFY(!game.finished());
            QCOMPARE(game.clock(), QStringLiteral("0:10"));
            QCOMPARE(game.losses(), priorLosses);
            game.redo();
            QTRY_VERIFY(game.finished());
            QCOMPARE(game.clock(), QStringLiteral("0:00"));
            QCOMPARE(game.losses(), priorLosses + 1);
            game.undo();
            QTRY_COMPARE(game.losses(), priorLosses);
        });
    }

private:
    QTemporaryDir settingsDirectory_;
    QPointingDevice* touch_ = nullptr;
};

QTEST_MAIN(UiTests)
#include "ui_tests.moc"
