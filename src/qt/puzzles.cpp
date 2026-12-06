#include "study_controller.hpp"
#include "game_record.hpp"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QSettings>
#include <algorithm>
#include <cstring>

#include "app_storage.h"

namespace {
struct Puzzle {
    const char* id;
    const char* category;
    const char* title;
    const char* fen;
    const char* line;
    bool anyMate;
};

constexpr Puzzle builtIn[] = {
    {"queen-net", QT_TRANSLATE_NOOP("StudyController", "Mate in one"),
     QT_TRANSLATE_NOOP("StudyController", "King and queen"), "7k/8/5KQ1/8/8/8/8/8 w - - 0 1", "g6g7", true},
    {"back-rank", QT_TRANSLATE_NOOP("StudyController", "Mate in one"),
     QT_TRANSLATE_NOOP("StudyController", "Back-rank mate"), "6k1/5ppp/8/8/8/8/8/4R1K1 w - - 0 1", "e1e8", true},
    {"black-back-rank", QT_TRANSLATE_NOOP("StudyController", "Mate in one"),
     QT_TRANSLATE_NOOP("StudyController", "Back rank as Black"), "4r1k1/8/8/8/8/8/5PPP/6K1 b - - 0 1", "e8e1", true},
    {"smothered", QT_TRANSLATE_NOOP("StudyController", "Mate in two"),
     QT_TRANSLATE_NOOP("StudyController", "Smothered mate"), "3q1r1k/6pp/4Q2N/8/8/8/8/K7 w - - 0 42",
     "e6g8 f8g8 h6f7", false},
    {"knight-fork", QT_TRANSLATE_NOOP("StudyController", "Tactics"),
     QT_TRANSLATE_NOOP("StudyController", "Fork the king and queen"), "8/4k3/7q/8/3N4/8/8/K7 w - - 0 1", "d4f5", false},
    {"pinned-queen", QT_TRANSLATE_NOOP("StudyController", "Tactics"),
     QT_TRANSLATE_NOOP("StudyController", "Capture with the bishop"), "4k3/4q3/8/8/1B6/8/8/4R1K1 w - - 0 1",
     "b4e7", false},
};

QString scorePath()
{
    const auto settings = QString::fromUtf8(app_storage_settings_path());
    if (settings.isEmpty()) return {};
    return QFileInfo(settings).absolutePath() + QStringLiteral("/puzzles.ini");
}
}

void StudyController::refreshPuzzles()
{
    puzzles_.clear();
    QSettings scores(scorePath(), QSettings::IniFormat);
    const auto add = [&](const QString& id, const QString& title, const QString& category, int group) {
        puzzles_.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), title},
                                    {QStringLiteral("category"), category}, {QStringLiteral("group"), group},
                                    {QStringLiteral("solved"), scores.value(id, false).toBool()}});
    };
    for (const auto& puzzle : builtIn) {
        const int group = puzzle.anyMate ? 1 : std::strcmp(puzzle.category, "Mate in two") == 0 ? 2 : 3;
        add(QString::fromLatin1(puzzle.id), tr(puzzle.title), tr(puzzle.category), group);
    }
    for (const auto& id : game_record::list()) {
        const auto record = game_record::read(id);
        const auto moves = record.value(QStringLiteral("moves")).toArray();
        const int cursor = std::min(int(moves.size()), record.value(QStringLiteral("cursor")).toInt());
        for (int i = 0; i < cursor; ++i) {
            const auto entry = moves.at(i).toObject();
            const auto grade = static_cast<MoveGrade>(entry.value(QStringLiteral("grade")).toInt());
            if ((grade == MoveGrade::Miss || grade == MoveGrade::Blunder) &&
                !entry.value(QStringLiteral("best")).toString().isEmpty()) {
                const auto move = entry.value(QStringLiteral("move")).toString();
                add(QStringLiteral("retry/%1/%2/%3").arg(id).arg(i).arg(move),
                    tr("%1 · move %2").arg(grade == MoveGrade::Miss ? tr("Miss") : tr("Blunder")).arg(i / 2 + 1),
                    tr("Your games"), 4);
            }
        }
    }
    emit puzzlesChanged();
}

bool StudyController::openPuzzle(const QString& id)
{
    for (const auto& puzzle : builtIn) {
        if (id != QLatin1StringView(puzzle.id)) continue;
        Position initial;
        if (!notation::parseFen(QString::fromLatin1(puzzle.fen), initial)) return false;
        const auto title = tr(puzzle.title);
        return startPuzzle(id, initial, title, tr(puzzle.category),
                           QString::fromLatin1(puzzle.line).split(QLatin1Char(' ')), puzzle.anyMate);
    }

    const auto parts = id.split(QLatin1Char('/'));
    if (parts.size() != 4 || parts[0] != QStringLiteral("retry")) return false;
    bool valid = false;
    const int ply = parts[2].toInt(&valid);
    const auto record = game_record::read(parts[1]);
    const auto moves = record.value(QStringLiteral("moves")).toArray();
    if (!valid || ply < 0 || ply >= moves.size() || ply >= record.value(QStringLiteral("cursor")).toInt())
        return setMessage(tr("This retry is no longer available."));
    Position initial;
    position_set_start(&initial);
    for (int i = 0; i < ply; ++i) {
        Move move;
        if (!game_record::legalMove(initial, moves.at(i).toObject().value(QStringLiteral("move")).toString(), move))
            return setMessage(tr("This retry could not be opened."));
        engine_apply_move(&initial, move);
    }
    const auto entry = moves.at(ply).toObject();
    const auto best = entry.value(QStringLiteral("best")).toString();
    if (entry.value(QStringLiteral("move")).toString() != parts[3] || best.isEmpty())
        return setMessage(tr("This retry is no longer available."));
    return startPuzzle(id, initial, tr("Retry from your game"), tr("Find the engine’s recommended move."), {best}, false);
}

bool StudyController::startPuzzle(const QString& id, const Position& initial, const QString& title,
                                  const QString& prompt, const QStringList& line, bool anyMate)
{
    auto check = initial;
    for (const auto& text : line) {
        Move move;
        if (!game_record::legalMove(check, text, move)) return setMessage(tr("Invalid puzzle position."));
        engine_apply_move(&check, move);
    }
    notation::Game game;
    game.start = initial;
    setGame(std::move(game), title, 0);
    puzzleId_ = id;
    puzzlePrompt_ = prompt;
    puzzleLine_ = line;
    puzzleMate_ = anyMate;
    emit changed();
    return true;
}

void StudyController::playPuzzle(Move move)
{
    if (puzzleSolved_ || ply_ >= puzzleLine_.size()) return;
    auto after = position();
    engine_apply_move(&after, move);
    const bool solvedMate = !engine_has_legal_move(&after) && engine_in_check(&after, after.side_to_move);
    if (game_record::uci(move) != puzzleLine_.at(ply_) && !(puzzleMate_ && solvedMate)) {
        selection_ = promotionTarget_ = -1;
        setMessage(tr("Try a different move."));
        return;
    }

    message_.clear();
    appendMove(move);
    if (ply_ < puzzleLine_.size()) {
        Move reply;
        if (game_record::legalMove(position(), puzzleLine_.at(ply_), reply))
            appendMove(reply);
    }
    if (ply_ >= puzzleLine_.size()) {
        puzzleSolved_ = true;
        const auto file = scorePath();
        if (!file.isEmpty()) {
            QSettings scores(file, QSettings::IniFormat);
            scores.setValue(puzzleId_, true);
        }
        setMessage(tr("Puzzle solved"));
    }
}

void StudyController::restartPuzzle()
{
    const auto id = puzzleId_;
    if (!id.isEmpty()) openPuzzle(id);
}

void StudyController::showHint()
{
    if (!puzzleActive() || puzzleSolved_ || ply_ >= puzzleLine_.size()) return;
    Move move;
    if (game_record::legalMove(position(), puzzleLine_.at(ply_), move))
        setMessage(tr("Look at the piece on %1.").arg(notation::square(move.from)));
}

void StudyController::closePuzzle()
{
    if (puzzleActive()) newBoard();
}
