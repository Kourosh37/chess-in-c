#include "study_controller.hpp"
#include "game_record.hpp"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace {
QString filePath(const QUrl& url)
{
    if (url.isLocalFile()) return url.toLocalFile();
    if (url.scheme() == QStringLiteral("content")) return url.toString();
    return {};
}
}

StudyController::StudyController(QObject* parent) : QObject(parent)
{
    engine_init();
    newBoard();
}

void StudyController::refreshLibrary()
{
    games_.clear();
    for (const auto& id : game_record::list()) {
        const auto record = game_record::read(id);
        if (record.isEmpty()) continue;
        const int mode = record.value(QStringLiteral("mode")).toInt(-1);
        const auto cursor = record.value(QStringLiteral("cursor")).toInt();
        const bool finished = record.value(QStringLiteral("finished")).toBool();
        const bool imported = record.contains(QStringLiteral("pgn"));
        if (!cursor && !finished && !imported) continue;
        const QString title = imported ? record.value(QStringLiteral("title")).toString()
                            : mode == 0 ? tr("Local two-player")
                            : mode == 1 ? tr("Computer practice") : tr("Serious game");
        games_.append(QVariantMap{
            {QStringLiteral("id"), id}, {QStringLiteral("title"), title},
            {QStringLiteral("summary"), imported ? tr("Imported PGN")
                                      : finished ? record.value(QStringLiteral("summary")).toString() : tr("Paused")},
            {QStringLiteral("updated"), record.value(QStringLiteral("updated")).toString()},
            {QStringLiteral("plies"), cursor},
            {QStringLiteral("resumable"), !imported && !finished}});
    }
    emit libraryChanged();
}

bool StudyController::openGame(const QString& id)
{
    const auto record = game_record::read(id);
    if (record.isEmpty()) return setMessage(tr("This game could not be opened."));
    if (record.contains(QStringLiteral("pgn"))) {
        notation::Game parsed;
        QString error;
        if (!notation::parsePgn(record.value(QStringLiteral("pgn")).toString(), parsed, error))
            return setMessage(error);
        const int end = static_cast<int>(parsed.moves.size());
        setGame(std::move(parsed), record.value(QStringLiteral("title")).toString(), end);
        return true;
    }

    notation::Game parsed;
    position_set_start(&parsed.start);
    auto position = parsed.start;
    const auto records = record.value(QStringLiteral("moves")).toArray();
    const int cursor = record.value(QStringLiteral("cursor")).toInt(-1);
    if (cursor < 0 || cursor > records.size()) return setMessage(tr("This game could not be opened."));
    for (int i = 0; i < cursor; ++i) {
        Move move;
        if (!game_record::legalMove(position, records.at(i).toObject().value(QStringLiteral("move")).toString(), move))
            return setMessage(tr("This game contains an illegal move."));
        parsed.moves.push_back(move);
        engine_apply_move(&position, move);
    }
    parsed.result = record.value(QStringLiteral("result")).toString(QStringLiteral("*"));
    parsed.tags.insert(QStringLiteral("Event"), tr("Chess37 match"));
    setGame(std::move(parsed), tr("Saved game"), cursor);
    return true;
}

bool StudyController::setMessage(const QString& message)
{
    message_ = message;
    emit changed();
    return message.isEmpty();
}

bool StudyController::importPgn(const QUrl& url)
{
    QFile file(filePath(url));
    if (!file.open(QIODevice::ReadOnly)) return setMessage(tr("Could not read the PGN file."));
    return pastePgn(QString::fromUtf8(file.read(1024 * 1024 + 1)));
}

bool StudyController::pastePgn(const QString& text)
{
    notation::Game parsed;
    QString error;
    if (!notation::parsePgn(text, parsed, error)) return setMessage(error);
    const auto title = tr("%1 vs %2").arg(parsed.tags.value(QStringLiteral("White"), tr("White")),
                                          parsed.tags.value(QStringLiteral("Black"), tr("Black")));
    const int end = static_cast<int>(parsed.moves.size());
    const QJsonObject record{
        {QStringLiteral("schema"), 1}, {QStringLiteral("pgn"), notation::pgn(parsed)},
        {QStringLiteral("title"), title}, {QStringLiteral("cursor"), end},
        {QStringLiteral("finished"), true},
        {QStringLiteral("updated"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
    if (!game_record::write(QUuid::createUuid().toString(QUuid::WithoutBraces), record))
        return setMessage(tr("Could not save the imported game."));
    setGame(std::move(parsed), title, end);
    refreshLibrary();
    return true;
}

bool StudyController::exportPgn(const QUrl& url)
{
    const auto bytes = pgn().toUtf8();
    if (url.scheme() == QStringLiteral("content")) {
        QFile file(filePath(url));
        return setMessage(file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size()
                          ? QString() : tr("Could not write the PGN file."));
    }
    QSaveFile file(filePath(url));
    return setMessage(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()
                      ? QString() : tr("Could not write the PGN file."));
}

QString StudyController::pgn() const { return notation::pgn(game_); }
QString StudyController::fen() const { return notation::fen(position()); }

bool StudyController::loadFen(const QString& fen)
{
    notation::Game game;
    if (!notation::parseFen(fen, game.start)) return setMessage(tr("Enter a valid six-field FEN position."));
    setGame(std::move(game), tr("Custom position"), 0);
    return true;
}

void StudyController::newBoard()
{
    notation::Game game;
    position_set_start(&game.start);
    setGame(std::move(game), tr("Analysis board"), 0);
}

void StudyController::setGame(notation::Game game, const QString& title, int ply)
{
    puzzleId_.clear();
    puzzleSolved_ = false;
    game_ = std::move(game);
    title_ = title;
    variation_ = false;
    message_.clear();
    rebuildPositions();
    seek(ply);
}

void StudyController::rebuildPositions()
{
    auto position = game_.start;
    positions_ = {position};
    for (const auto move : game_.moves) {
        engine_apply_move(&position, move);
        positions_.push_back(position);
    }
}

void StudyController::seek(int ply)
{
    ply_ = std::clamp(ply, 0, static_cast<int>(positions_.size()) - 1);
    selection_ = promotionTarget_ = -1;
    emit changed();
}

QStringList StudyController::moves() const
{
    QStringList list;
    for (std::size_t i = 0; i < game_.moves.size(); ++i)
        list << notation::san(positions_[i], game_.moves[i]);
    return list;
}

QVariantList StudyController::cells() const
{
    QVariantList cells;
    cells.reserve(64);
    MoveList legal;
    generate_legal_moves(&position(), &legal);
    for (int index = 0; index < 64; ++index) {
        const int square = (7 - index / 8) * 8 + index % 8;
        Side side;
        PieceType kind;
        const auto coordinate = notation::square(square);
        const bool occupied = position_piece_at(&position(), square, &side, &kind);
        const QString code = occupied ? QStringLiteral("%1%2")
            .arg(side == SIDE_WHITE ? QLatin1Char('w') : QLatin1Char('b'), QLatin1Char("pnbrqk"[kind])) : QString();
        const auto* begin = legal.moves;
        const bool destination = selection_ >= 0 && std::any_of(begin, begin + legal.count, [&](Move move) {
            return move.from == selection_ && move.to == square;
        });
        const bool last = ply_ > 0 && (game_.moves[ply_ - 1].from == square || game_.moves[ply_ - 1].to == square);
        cells.append(QVariantMap{
            {QStringLiteral("square"), square}, {QStringLiteral("piece"), code},
            {QStringLiteral("label"), occupied ? coordinate + QStringLiteral(", ") + code : coordinate},
            {QStringLiteral("selected"), square == selection_}, {QStringLiteral("legal"), destination},
            {QStringLiteral("last"), last}, {QStringLiteral("check"), false},
            {QStringLiteral("file"), index / 8 == 7 ? coordinate.left(1) : QString()},
            {QStringLiteral("rank"), index % 8 == 0 ? coordinate.right(1) : QString()}});
    }
    return cells;
}

void StudyController::selectSquare(int square)
{
    if (square < 0 || square >= 64 || promotionPending()) return;
    MoveList legal;
    generate_legal_moves(&position(), &legal);
    for (int i = 0; i < legal.count; ++i) {
        const auto move = legal.moves[i];
        if (move.from != selection_ || move.to != square) continue;
        if (move.flags & MOVE_FLAG_PROMOTION) {
            promotionTarget_ = square;
            emit changed();
        } else play(move);
        return;
    }
    Side side;
    selection_ = position_piece_at(&position(), square, &side, nullptr) && side == position().side_to_move
                 && selection_ != square ? square : -1;
    emit changed();
}

void StudyController::promote(int kind)
{
    if (!promotionPending()) return;
    MoveList legal;
    generate_legal_moves(&position(), &legal);
    for (int i = 0; i < legal.count; ++i) {
        const auto move = legal.moves[i];
        if (move.from == selection_ && move.to == promotionTarget_ && move.promotion == kind) {
            play(move);
            return;
        }
    }
}

void StudyController::cancelPromotion()
{
    promotionTarget_ = -1;
    emit changed();
}

void StudyController::play(Move move)
{
    if (puzzleActive()) {
        playPuzzle(move);
        return;
    }
    if (ply_ < static_cast<int>(game_.moves.size()) &&
        game_record::uci(game_.moves[ply_]) == game_record::uci(move)) {
        seek(ply_ + 1);
        return;
    }
    if (!variation_ && ply_ < static_cast<int>(game_.moves.size())) {
        original_ = game_;
        originalPly_ = ply_;
        variation_ = true;
    }
    appendMove(move);
}

void StudyController::appendMove(Move move)
{
    game_.moves.resize(ply_);
    game_.moves.push_back(move);
    positions_.resize(static_cast<std::size_t>(ply_) + 1);
    auto next = positions_.back();
    engine_apply_move(&next, move);
    positions_.push_back(next);
    game_.result = QStringLiteral("*");
    seek(ply_ + 1);
}

void StudyController::returnToGame()
{
    if (variation_) setGame(std::move(original_), title_, originalPly_);
}
