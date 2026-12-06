#include "study_controller.hpp"
#include "game_record.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QJsonArray>
#include <QSettings>
#include <algorithm>
#include <cstring>

#include "app_storage.h"
#include "audio.h"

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

struct Theme {
    const char* key;
    const char* name;
    const char* lesson;
};

constexpr Theme themes[] = {
    {"mateIn1", QT_TRANSLATE_NOOP("StudyController", "Mate in one"),
     QT_TRANSLATE_NOOP("StudyController", "The checking piece and its support cover every escape. Check that the king cannot capture, block or run.")},
    {"mateIn2", QT_TRANSLATE_NOOP("StudyController", "Mate in two"),
     QT_TRANSLATE_NOOP("StudyController", "The first move constrains the king or its defenders. Notice which squares the forced reply leaves open for the final mate.")},
    {"fork", QT_TRANSLATE_NOOP("StudyController", "Fork"),
     QT_TRANSLATE_NOOP("StudyController", "A single piece attacks two targets. Follow which threat the defender answers and what can then be won.")},
    {"pin", QT_TRANSLATE_NOOP("StudyController", "Pin"),
     QT_TRANSLATE_NOOP("StudyController", "A piece is tied to what stands behind it. Trace the line to see why moving the defender would expose a more valuable target.")},
    {"discoveredAttack", QT_TRANSLATE_NOOP("StudyController", "Discovered attack"),
     QT_TRANSLATE_NOOP("StudyController", "Moving the front piece opens a line for another attacker. Watch what the moving piece and the newly opened line threaten together.")},
    {"deflection", QT_TRANSLATE_NOOP("StudyController", "Deflection"),
     QT_TRANSLATE_NOOP("StudyController", "A defender is drawn away from an important piece or square. Identify what it was guarding before following the continuation.")},
    {"sacrifice", QT_TRANSLATE_NOOP("StudyController", "Sacrifice"),
     QT_TRANSLATE_NOOP("StudyController", "Material is offered to force a stronger continuation. Compare the immediate cost with the threats or material recovered later.")},
    {"defensiveMove", QT_TRANSLATE_NOOP("StudyController", "Defensive move"),
     QT_TRANSLATE_NOOP("StudyController", "Identify the opponent’s immediate threat. The solution neutralizes it and preserves or increases your advantage.")},
    {"promotion", QT_TRANSLATE_NOOP("StudyController", "Promotion"),
     QT_TRANSLATE_NOOP("StudyController", "Count the pawn’s steps to promotion and check which king, piece or forcing move can protect its route.")},
    {"rookEndgame", QT_TRANSLATE_NOOP("StudyController", "Rook endgame"),
     QT_TRANSLATE_NOOP("StudyController", "Compare rook activity, king access and passed pawns. Pay attention to which files and ranks the sequence controls.")},
    {"quietMove", QT_TRANSLATE_NOOP("StudyController", "Quiet move"),
     QT_TRANSLATE_NOOP("StudyController", "Look beyond immediate checks and captures. The quiet move creates a threat or removes the opponent’s resource.")},
    {"intermezzo", QT_TRANSLATE_NOOP("StudyController", "In-between move"),
     QT_TRANSLATE_NOOP("StudyController", "Before making the expected reply, insert a forcing move. Notice how it changes the position before the original threat is resolved.")},
};

struct PackPuzzle {
    QString id, fen, san;
    QStringList line;
    const Theme* theme;
    int rating;
    bool mate;
};

const QList<PackPuzzle>& pack()
{
    static const auto puzzles = [] {
        QList<PackPuzzle> result;
        QFile file(QStringLiteral(":/assets/puzzles/lichess.tsv"));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return result;
        QTextStream stream(&file);
        while (!stream.atEnd()) {
            const auto fields = stream.readLine().split(QLatin1Char('\t'));
            if (fields.size() != 7) continue;
            const auto theme = std::find_if(std::begin(themes), std::end(themes), [&](const Theme& item) {
                return fields[1] == QLatin1StringView(item.key);
            });
            if (theme == std::end(themes)) continue;
            result.append({QStringLiteral("lichess/") + fields[0], fields[3], fields[5],
                fields[4].split(QLatin1Char(' ')), theme, fields[2].toInt(), fields[6] == QLatin1String("1")});
        }
        std::sort(result.begin(), result.end(), [](const PackPuzzle& a, const PackPuzzle& b) {
            return a.rating == b.rating ? a.id < b.id : a.rating < b.rating;
        });
        return result;
    }();
    return puzzles;
}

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
    const auto add = [&](const QString& id, const QString& title, const QString& category, int group, int rating = 0) {
        puzzles_.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), title},
                                    {QStringLiteral("category"), category}, {QStringLiteral("group"), group},
                                    {QStringLiteral("solved"), scores.value(id, false).toBool()},
                                    {QStringLiteral("rating"), rating}});
    };
    for (const auto& puzzle : builtIn) {
        const int group = puzzle.anyMate ? 1 : std::strcmp(puzzle.category, "Mate in two") == 0 ? 2 : 3;
        add(QString::fromLatin1(puzzle.id), tr(puzzle.title), tr(puzzle.category), group);
    }
    for (const auto& puzzle : pack()) {
        const auto category = tr(puzzle.theme->name);
        const int group = puzzle.line.size() == 1 && puzzle.mate ? 1
            : std::strcmp(puzzle.theme->key, "mateIn2") == 0 ? 2 : 3;
        add(puzzle.id, category, category, group, puzzle.rating);
    }
    updatePuzzleUnlocks();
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

void StudyController::updatePuzzleUnlocks()
{
    bool unlocked = true;
    int number = 0;
    for (auto& entry : puzzles_) {
        auto puzzle = entry.toMap();
        if (puzzle.value(QStringLiteral("group")).toInt() == 4) continue;
        puzzle.insert(QStringLiteral("number"), ++number);
        puzzle.insert(QStringLiteral("unlocked"), unlocked);
        unlocked = unlocked && puzzle.value(QStringLiteral("solved")).toBool();
        entry = puzzle;
    }
}

bool StudyController::openPuzzle(const QString& id)
{
    if (!id.startsWith(QLatin1String("retry/"))) {
        if (puzzles_.isEmpty()) refreshPuzzles();
        const auto entry = std::find_if(puzzles_.cbegin(), puzzles_.cend(), [&](const QVariant& value) {
            return value.toMap().value(QStringLiteral("id")).toString() == id;
        });
        if (entry == puzzles_.cend()) return false;
        if (!entry->toMap().value(QStringLiteral("unlocked")).toBool())
            return setMessage(tr("Solve the previous puzzle to unlock this one."));
    }

    for (const auto& puzzle : builtIn) {
        if (id != QLatin1StringView(puzzle.id)) continue;
        Position initial;
        if (!notation::parseFen(QString::fromLatin1(puzzle.fen), initial)) return false;
        const auto title = tr(puzzle.title);
        return startPuzzle(id, initial, title, tr(puzzle.category),
                           QString::fromLatin1(puzzle.line).split(QLatin1Char(' ')), puzzle.anyMate);
    }

    if (id.startsWith(QLatin1String("lichess/"))) {
        const auto& puzzles = pack();
        const auto puzzle = std::find_if(puzzles.cbegin(), puzzles.cend(),
            [&](const PackPuzzle& item) { return item.id == id; });
        if (puzzle == puzzles.cend()) return false;
        Position initial;
        if (!notation::parseFen(puzzle->fen, initial)) return false;
        const auto title = tr("%1 · %2").arg(tr("Tactics")).arg(puzzle->rating);
        const auto prompt = initial.side_to_move == SIDE_WHITE ? tr("White to move") : tr("Black to move");
        if (!startPuzzle(id, initial, title, prompt, puzzle->line, puzzle->mate && puzzle->line.size() == 1))
            return false;
        puzzleExplanation_ = tr("%1\n\n%2\n\nSolution line: %3")
            .arg(tr(puzzle->theme->name), tr(puzzle->theme->lesson), puzzle->san);
        return true;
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
    QStringList san;
    for (const auto& text : line) {
        Move move;
        if (!game_record::legalMove(check, text, move)) return setMessage(tr("Invalid puzzle position."));
        san << notation::san(check, move);
        engine_apply_move(&check, move);
    }
    notation::Game game;
    game.start = initial;
    setGame(std::move(game), title, 0);
    puzzleId_ = id;
    puzzlePrompt_ = prompt;
    puzzleLine_ = line;
    puzzleExplanation_ = tr("%1\n\nSolution line: %2").arg(title, san.join(QLatin1Char(' ')));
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
    if (ply_ >= puzzleLine_.size()) {
        finishPuzzle();
        return;
    }
    puzzleReply_.start(375);
    emit changed();
}

void StudyController::finishPuzzle()
{
    puzzleSolved_ = true;
    audio_play(AUDIO_SFX_VICTORY);
    const auto file = scorePath();
    if (!file.isEmpty()) {
        QSettings scores(file, QSettings::IniFormat);
        scores.setValue(puzzleId_, true);
    }
    for (auto& entry : puzzles_) {
        auto puzzle = entry.toMap();
        if (puzzle.value(QStringLiteral("id")).toString() != puzzleId_) continue;
        puzzle.insert(QStringLiteral("solved"), true);
        entry = puzzle;
        updatePuzzleUnlocks();
        emit puzzlesChanged();
        break;
    }
    setMessage(tr("Puzzle solved"));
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
