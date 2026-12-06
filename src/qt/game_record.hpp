#pragma once

#include <QJsonObject>
#include <QStringList>

#include "engine.h"

namespace game_record {
QStringList list();
QJsonObject read(const QString& id);
bool write(const QString& id, const QJsonObject& record);
QString uci(Move move);
bool legalMove(const Position& position, const QString& text, Move& move);
}
