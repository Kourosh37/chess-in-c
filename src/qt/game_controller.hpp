#pragma once

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <vector>

#include "game_state.h"
#include "lan_session.hpp"
#include "study_controller.hpp"

class GameController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList squares READ squares NOTIFY boardChanged)
    Q_PROPERTY(QVariantMap lastMove READ lastMove NOTIFY boardChanged)
    Q_PROPERTY(QStringList history READ history NOTIFY boardChanged)
    Q_PROPERTY(QStringList historyPieces READ historyPieces NOTIFY boardChanged)
    Q_PROPERTY(QVariantList moveReviews READ moveReviews NOTIFY reviewsChanged)
    Q_PROPERTY(QVariantMap latestReview READ latestReview NOTIFY reviewsChanged)
    Q_PROPERTY(QStringList whiteCaptures READ whiteCaptures NOTIFY boardChanged)
    Q_PROPERTY(QStringList blackCaptures READ blackCaptures NOTIFY boardChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QString status READ status NOTIFY boardChanged)
    Q_PROPERTY(QString clock READ clock NOTIFY clockChanged)
    Q_PROPERTY(QString whiteClock READ whiteClock NOTIFY clockChanged)
    Q_PROPERTY(QString blackClock READ blackClock NOTIFY clockChanged)
    Q_PROPERTY(QString playerName READ playerName NOTIFY settingsChanged)
    Q_PROPERTY(quint32 wins READ wins NOTIFY settingsChanged)
    Q_PROPERTY(quint32 losses READ losses NOTIFY settingsChanged)
    Q_PROPERTY(bool active READ active NOTIFY boardChanged)
    Q_PROPERTY(bool finished READ finished NOTIFY boardChanged)
    Q_PROPERTY(bool thinking READ thinking NOTIFY boardChanged)
    Q_PROPERTY(bool blackTurn READ blackTurn NOTIFY boardChanged)
    Q_PROPERTY(bool flipped READ flipped NOTIFY boardChanged)
    Q_PROPERTY(bool rotateLocalBoard READ rotateLocalBoard NOTIFY boardChanged)
    Q_PROPERTY(bool local READ local NOTIFY boardChanged)
    Q_PROPERTY(bool networkMatch READ networkMatch NOTIFY boardChanged)
    Q_PROPERTY(bool playable READ playable NOTIFY boardChanged)
    Q_PROPERTY(lan::Session* lan READ lanSession CONSTANT)
    Q_PROPERTY(bool practice READ practice NOTIFY boardChanged)
    Q_PROPERTY(bool canClaimDraw READ canClaimDraw NOTIFY boardChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY boardChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY boardChanged)
    Q_PROPERTY(bool promotionPending READ promotionPending NOTIFY boardChanged)
    Q_PROPERTY(bool canContinue READ canContinue NOTIFY libraryChanged)
    Q_PROPERTY(QString storageMessage READ storageMessage NOTIFY libraryChanged)
    Q_PROPERTY(StudyController* study READ study CONSTANT)

public:
    explicit GameController(QObject* parent = nullptr);
    ~GameController() override;

    QVariantList squares() const;
    QVariantMap lastMove() const;
    QStringList history() const;
    QStringList historyPieces() const;
    QVariantList moveReviews() const;
    QVariantMap latestReview() const;
    QStringList whiteCaptures() const { return captures_[SIDE_WHITE]; }
    QStringList blackCaptures() const { return captures_[SIDE_BLACK]; }
    QVariantMap settings() const;
    QString status() const;
    QString clock() const;
    QString whiteClock() const { return clockFor(SIDE_WHITE); }
    QString blackClock() const { return clockFor(SIDE_BLACK); }
    QString playerName() const;
    quint32 wins() const { return app_.profile.wins; }
    quint32 losses() const { return app_.profile.losses; }
    bool active() const { return app_.screen == SCREEN_PLAY; }
    bool finished() const { return app_.game_over; }
    bool thinking() const { return active() && !networkMatch() && !finished() && !takebackPending_ && !app_is_human_turn(&app_); }
    bool blackTurn() const { return app_.position.side_to_move == SIDE_BLACK; }
    bool flipped() const { return local() ? rotateLocalBoard_ && blackTurn() : app_.human_side == SIDE_BLACK; }
    bool rotateLocalBoard() const { return rotateLocalBoard_; }
    bool local() const { return !networkMatch() && app_.mode == MODE_LOCAL; }
    bool networkMatch() const { return lanActive_; }
    bool playable() const;
    lan::Session* lanSession() { return &lan_; }
    bool practice() const { return practice_; }
    bool promotionPending() const { return promotionTarget_ >= 0; }
    bool canContinue() const { return !continueId_.isEmpty(); }
    QString storageMessage() const { return storageMessage_; }
    StudyController* study() { return &study_; }

    bool canClaimDraw() const;
    bool canUndo() const;
    bool canRedo() const;

    Q_INVOKABLE void claimDraw();
    Q_INVOKABLE void playUiSound() { audio_play(AUDIO_SFX_UI_CLICK); }
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void start(bool localPlay, bool humanBlack = false, bool rotateLocalBoard = true,
                           int baseSeconds = 0, int incrementSeconds = 0);
    Q_INVOKABLE void startComputer(bool practice, bool humanBlack, int baseSeconds = 0, int incrementSeconds = 0);
    Q_INVOKABLE void resign();
    Q_INVOKABLE void agreeDraw();
    Q_INVOKABLE void declineDraw();
    Q_INVOKABLE void rematch();
    Q_INVOKABLE void setSuspended(bool suspended);
    Q_INVOKABLE void setLocalBoardRotation(bool rotate);
    Q_INVOKABLE void leave();
    Q_INVOKABLE bool resume();
    Q_INVOKABLE bool resumeSaved(const QString& id);
    Q_INVOKABLE bool saveMatch();
    Q_INVOKABLE void selectSquare(int square);
    Q_INVOKABLE void promote(int piece);
    Q_INVOKABLE void cancelPromotion();
    Q_INVOKABLE void setSetting(const QString& name, const QVariant& value);
    Q_INVOKABLE void saveSettings();

signals:
    void boardChanged();
    void clockChanged();
    void settingsChanged();
    void reviewsChanged();
    void libraryChanged();

private:
    enum class MatchMode { Local, Practice, Serious };
    enum class MatchEnding { None, Resignation, Agreement };

    struct MatchState {
        Position position;
        QString moveText;
        unsigned moveFlags;
        QStringList captures[2];
        float clock;
        quint32 wins;
        quint32 losses;
        int from;
        int to;
        bool timedOut;
        Side timeoutLoser;
        DrawReason drawReason;
        quint64 reviewId = 0;
        Move played{};
        MoveReview review{};
        float playerClocks[2]{};
        MatchEnding ending = MatchEnding::None;
        Side resigningSide = SIDE_WHITE;
    };

    MatchState checkpoint(const QString& moveText, unsigned moveFlags = 0) const;
    void startMatch(MatchMode mode, bool humanBlack, bool rotateLocalBoard, int baseSeconds, int incrementSeconds);
    void restoreBoard();
    void updateContinue();
    void restoreCheckpoint();
    void stepTakeback();
    void finishTakeback();
    void finishTurn();
    void tick();
    void cancelAiMove();
    void requestAiMove();
    void playAiMove();
    void requestReview();
    QVariantMap reviewInfo(const MatchState& state) const;
    void apply(Move move);
    void updateAudio();
    QString clockFor(Side side) const;
    void conclude(MatchEnding ending);
    void syncLan();

    ChessApp app_{};
    QStringList captures_[2];
    std::vector<MatchState> timeline_;
    std::size_t cursor_ = 0;
    QString matchId_;
    QString continueId_;
    QString storageMessage_;
    QElapsedTimer lastMatchSave_;
    StudyController study_;
    lan::Session lan_;
    QString lanMatchId_;
    QStringList lanMoves_;
    QStringList lanHistory_;
    QStringList lanHistoryPieces_;
    Position lanLastPosition_{};
    bool lanActive_ = false;
    bool animateLastMove_ = false;
    bool rotateLocalBoard_ = true;
    bool practice_ = false;
    bool suspended_ = false;
    MatchEnding ending_ = MatchEnding::None;
    Side resigningSide_ = SIDE_WHITE;
    int promotionTarget_ = -1;
    QTimer timer_;
    QElapsedTimer elapsed_;
    QTimer aiMoveDelay_;
    QTimer takebackDelay_;
    std::size_t takebackTarget_ = 0;
    bool takebackPending_ = false;
    QElapsedTimer aiSearchElapsed_;
    ChessEngine engine_;
    QFutureWatcher<SearchResult> search_;
    std::atomic_bool canceled_{false};
    bool searchActive_ = false;
    QFutureWatcher<MoveReview> reviewSearch_;
    std::atomic_bool reviewCanceled_{false};
    quint64 nextReviewId_ = 0;
    quint64 activeReviewId_ = 0;
};
