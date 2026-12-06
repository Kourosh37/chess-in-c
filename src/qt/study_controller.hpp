#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantList>

#include "notation.hpp"

class StudyController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList games READ games NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList cells READ cells NOTIFY changed)
    Q_PROPERTY(QStringList moves READ moves NOTIFY changed)
    Q_PROPERTY(int ply READ ply NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool variation READ variation NOTIFY changed)
    Q_PROPERTY(bool promotionPending READ promotionPending NOTIFY changed)
    Q_PROPERTY(QString fen READ fen NOTIFY changed)

public:
    explicit StudyController(QObject* parent = nullptr);

    QVariantList games() const { return games_; }
    QVariantList cells() const;
    QStringList moves() const;
    int ply() const { return ply_; }
    QString title() const { return title_; }
    QString message() const { return message_; }
    bool variation() const { return variation_; }
    bool promotionPending() const { return promotionTarget_ >= 0; }
    QString fen() const;

    Q_INVOKABLE void refreshLibrary();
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

private:
    void setGame(notation::Game game, const QString& title, int ply);
    void rebuildPositions();
    void play(Move move);
    bool setMessage(const QString& message);
    const Position& position() const { return positions_[ply_]; }

    QVariantList games_;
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
};
