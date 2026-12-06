#pragma once

#include <QMap>
#include <QString>
#include <vector>

#include "engine.h"

namespace notation {
struct Game {
    Position start{};
    std::vector<Move> moves;
    QMap<QString, QString> tags;
    QString result = QStringLiteral("*");
};
QString square(int index);
QString pieceAt(const Position& position, int square);
QString fen(const Position& position);
bool parseFen(const QString& text, Position& position);
QString san(const Position& position, Move move);
QString pgn(const Game& game);
bool parsePgn(const QString& text, Game& game, QString& error);
}
