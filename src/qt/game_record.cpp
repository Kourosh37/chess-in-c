#include "game_record.hpp"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include "app_storage.h"

namespace {
QString directory()
{
    const QString settings = QString::fromUtf8(app_storage_settings_path());
    if (settings.isEmpty()) return {};
    return QFileInfo(settings).absoluteDir().filePath(QStringLiteral("games"));
}

QString path(const QString& id)
{
    if (QUuid::fromString(id).isNull() || QUuid::fromString(id).toString(QUuid::WithoutBraces) != id)
        return {};
    const auto folder = directory();
    return folder.isEmpty() ? QString() : QDir(folder).filePath(id + QStringLiteral(".json"));
}
}

QStringList game_record::list()
{
    const auto folder = directory();
    if (folder.isEmpty()) return {};
    QStringList ids;
    for (const auto& file : QDir(folder).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Time))
        ids.append(file.completeBaseName());
    return ids;
}

QJsonObject game_record::read(const QString& id)
{
    const auto filename = path(id);
    if (filename.isEmpty()) return {};
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 8 * 1024 * 1024) return {};
    const auto record = QJsonDocument::fromJson(file.readAll()).object();
    return record.value(QStringLiteral("schema")).toInt() == 1 ? record : QJsonObject{};
}

bool game_record::write(const QString& id, const QJsonObject& record)
{
    const auto filename = path(id);
    if (filename.isEmpty() || !QDir().mkpath(QFileInfo(filename).absolutePath())) return false;
    QSaveFile file(filename);
    const auto bytes = QJsonDocument(record).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

QString game_record::uci(Move move)
{
    char buffer[6];
    move_to_uci(move, buffer);
    return QString::fromLatin1(buffer);
}

bool game_record::legalMove(const Position& position, const QString& text, Move& move)
{
    MoveList legal;
    generate_legal_moves(&position, &legal);
    for (int i = 0; i < legal.count; ++i) {
        if (uci(legal.moves[i]) == text) {
            move = legal.moves[i];
            return true;
        }
    }
    return false;
}
