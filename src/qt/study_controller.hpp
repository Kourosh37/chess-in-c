#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantList>

#include "notation.hpp"

class StudyController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList games READ games NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList puzzles READ puzzles NOTIFY puzzlesChanged)
    Q_PROPERTY(QVariantList cells READ cells NOTIFY changed)
    Q_PROPERTY(QStringList moves READ moves NOTIFY changed)
    Q_PROPERTY(int ply READ ply NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool variation READ variation NOTIFY changed)
    Q_PROPERTY(bool promotionPending READ promotionPending NOTIFY changed)
    Q_PROPERTY(QString fen READ fen NOTIFY changed)
    Q_PROPERTY(bool puzzleActive READ puzzleActive NOTIFY changed)
    Q_PROPERTY(bool puzzleSolved READ puzzleSolved NOTIFY changed)
    Q_PROPERTY(QString puzzlePrompt READ puzzlePrompt NOTIFY changed)

public:
    explicit StudyController(QObject* parent = nullptr);

    QVariantList games() const { return games_; }
    QVariantList puzzles() const { return puzzles_; }
    QVariantList cells() const;
    QStringList moves() const;
    int ply() const { return ply_; }
    QString title() const { return title_; }
    QString message() const { return message_; }
    bool variation() const { return variation_; }
    bool promotionPending() const { return promotionTarget_ >= 0; }
    QString fen() const;
    bool puzzleActive() const { return !puzzleId_.isEmpty(); }
    bool puzzleSolved() const { return puzzleSolved_; }
    QString puzzlePrompt() const { return puzzlePrompt_; }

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

signals:
    void changed();
    void libraryChanged();
    void puzzlesChanged();

private:
    void setGame(notation::Game game, const QString& title, int ply);
    void rebuildPositions();
    void play(Move move);
    void playPuzzle(Move move);
    bool startPuzzle(const QString& id, const Position& position, const QString& title,
                     const QString& prompt, const QStringList& line, bool anyMate);
    void appendMove(Move move);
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
    bool variation_ = false;
    QString puzzleId_;
    QString puzzlePrompt_;
    QStringList puzzleLine_;
    bool puzzleMate_ = false;
    bool puzzleSolved_ = false;
};
