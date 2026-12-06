#pragma once

#include <QObject>
#include <QFutureWatcher>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include "notation.hpp"

class StudyController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList games READ games NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList puzzles READ puzzles NOTIFY puzzlesChanged)
    Q_PROPERTY(QVariantList cells READ cells NOTIFY changed)
    Q_PROPERTY(QStringList moves READ moves NOTIFY changed)
    Q_PROPERTY(QStringList movePieces READ movePieces NOTIFY changed)
    Q_PROPERTY(int ply READ ply NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool variation READ variation NOTIFY changed)
    Q_PROPERTY(bool promotionPending READ promotionPending NOTIFY changed)
    Q_PROPERTY(QString fen READ fen NOTIFY changed)
    Q_PROPERTY(bool puzzleActive READ puzzleActive NOTIFY changed)
    Q_PROPERTY(bool puzzleSolved READ puzzleSolved NOTIFY changed)
    Q_PROPERTY(QString puzzleId READ puzzleId NOTIFY changed)
    Q_PROPERTY(QString puzzleExplanation READ puzzleExplanation NOTIFY changed)
    Q_PROPERTY(bool puzzleWaiting READ puzzleWaiting NOTIFY changed)
    Q_PROPERTY(QString puzzlePrompt READ puzzlePrompt NOTIFY changed)
    Q_PROPERTY(bool analysisEnabled READ analysisEnabled NOTIFY changed)
    Q_PROPERTY(bool analysing READ analysing NOTIFY changed)
    Q_PROPERTY(QVariantList analysisLines READ analysisLines NOTIFY changed)
    Q_PROPERTY(bool editing READ editing NOTIFY changed)
    Q_PROPERTY(bool setupBlack READ setupBlack NOTIFY changed)
    Q_PROPERTY(int setupCastling READ setupCastling NOTIFY changed)

public:
    explicit StudyController(QObject* parent = nullptr);
    ~StudyController() override;

    QVariantList games() const { return games_; }
    QVariantList puzzles() const { return puzzles_; }
    QVariantList cells() const;
    QStringList moves() const;
    QStringList movePieces() const;
    int ply() const { return ply_; }
    QString title() const { return title_; }
    QString message() const { return message_; }
    bool variation() const { return variation_; }
    bool promotionPending() const { return promotionTarget_ >= 0; }
    QString fen() const;
    bool puzzleActive() const { return !puzzleId_.isEmpty(); }
    bool puzzleSolved() const { return puzzleSolved_; }
    QString puzzleId() const { return puzzleId_; }
    QString puzzleExplanation() const { return puzzleSolved_ ? puzzleExplanation_ : QString{}; }
    bool puzzleWaiting() const { return puzzleReply_.isActive(); }
    QString puzzlePrompt() const { return puzzlePrompt_; }
    bool analysisEnabled() const { return analysisEnabled_; }
    bool analysing() const { return analysisEnabled_ && analysisBusy_; }
    QVariantList analysisLines() const { return analysisLines_; }
    bool editing() const { return editing_; }
    bool setupBlack() const { return draft_.side_to_move == SIDE_BLACK; }
    int setupCastling() const { return draft_.castling_rights; }

    Q_INVOKABLE void refreshLibrary();
    Q_INVOKABLE void refreshPuzzles();
    Q_INVOKABLE bool openPuzzle(const QString& id);
    Q_INVOKABLE void restartPuzzle();
    Q_INVOKABLE void showHint();
    Q_INVOKABLE void closePuzzle();
    Q_INVOKABLE bool openGame(const QString& id);
    Q_INVOKABLE bool importPgn(const QUrl& url);
    Q_INVOKABLE bool exportPgn(const QUrl& url);
    Q_INVOKABLE bool pastePgn(const QString& text);
    Q_INVOKABLE QString pgn() const;
    Q_INVOKABLE bool loadFen(const QString& fen);
    Q_INVOKABLE void newBoard();
    Q_INVOKABLE void seek(int ply);
    Q_INVOKABLE void selectSquare(int square);
    Q_INVOKABLE void promote(int kind);
    Q_INVOKABLE void cancelPromotion();
    Q_INVOKABLE void returnToGame();
    Q_INVOKABLE void setAnalysisEnabled(bool enabled);
    Q_INVOKABLE void playSuggestion(int index);
    Q_INVOKABLE void editPosition();
    Q_INVOKABLE void clearSetup();
    Q_INVOKABLE void setSetupSide(bool black);
    Q_INVOKABLE void setSetupCastling(int side, bool enabled);
    Q_INVOKABLE void setSetupPiece(int piece);
    Q_INVOKABLE void cancelSetup();
    Q_INVOKABLE bool applySetup();

signals:
    void changed();
    void libraryChanged();
    void puzzlesChanged();

private:
    void setGame(notation::Game game, const QString& title, int ply);
    void rebuildPositions();
    void seekTo(int ply);
    void play(Move move);
    void playPuzzle(Move move);
    void updatePuzzleUnlocks();
    void finishPuzzle();
    bool startPuzzle(const QString& id, const Position& position, const QString& title,
                     const QString& prompt, const QStringList& line, bool anyMate);
    void appendMove(Move move);
    void requestAnalysis();
    void restartAnalysis();
    void editSquare(int square);
    bool setMessage(const QString& message);
    const Position& position() const { return positions_[ply_]; }

    QVariantList games_;
    QVariantList puzzles_;
    notation::Game game_;
    notation::Game original_;
    std::vector<Position> positions_;
    int ply_ = 0;
    int originalPly_ = 0;
    int selection_ = -1;
    int promotionTarget_ = -1;
    QString title_;
    QString message_;
    QString importedPgn_;
    bool replay_ = false;
    bool variation_ = false;
    QString puzzleId_;
    QString puzzlePrompt_;
    QString puzzleExplanation_;
    QTimer puzzleReply_;
    QStringList puzzleLine_;
    bool puzzleMate_ = false;
    bool puzzleSolved_ = false;
    Position draft_{};
    int setupPiece_ = 0;
    bool editing_ = false;
    bool analysisEnabled_ = false;
    bool analysisBusy_ = false;
    QFutureWatcher<std::vector<AnalysisLine>> analysis_;
    std::atomic_bool analysisCanceled_{false};
    std::vector<AnalysisLine> suggestions_;
    QVariantList analysisLines_;
};
