#include "lan_session.hpp"
#include "game_record.hpp"

#include <QUuid>

namespace lan {
namespace {
QString winner(Side side) { return side == SIDE_WHITE ? QStringLiteral("1-0") : QStringLiteral("0-1"); }
constexpr auto draw = "1/2-1/2";
}

void Match::initialize()
{
    board = {};
    board.screen = SCREEN_PLAY;
    position_set_start(&board.position);
    board.position_history[board.position_history_count++] = board.position.zobrist_key;
    app_refresh_legal_moves(&board);
}

bool Match::play(const QString& uci)
{
    Move move;
    if (!result.isEmpty() || moves.size() >= 20000 || !game_record::legalMove(board.position, uci, move))
        return false;
    const auto actor = board.position.side_to_move;
    if (!engine_apply_move(&board.position, move)) return false;
    moves.append(uci);
    if (!board.position.halfmove_clock) board.position_history_count = 0;
    if (board.position_history_count < REVERSIBLE_HISTORY_MAX)
        board.position_history[board.position_history_count++] = board.position.zobrist_key;
    app_refresh_legal_moves(&board);
    if (base) remaining(actor) = qMin(86400000, remaining(actor) + 1000 * increment);
    if (board.game_over) {
        result = board.draw_reason ? QString::fromLatin1(draw) : winner(actor);
        reason = QStringLiteral("board");
    }
    return true;
}

QJsonObject Match::snapshot() const
{
    return {{QStringLiteral("match"), id},
            {QStringLiteral("base"), base}, {QStringLiteral("increment"), increment},
            {QStringLiteral("hostSide"), hostSide}, {QStringLiteral("revision"), revision},
            {QStringLiteral("whiteMs"), whiteMs}, {QStringLiteral("blackMs"), blackMs},
            {QStringLiteral("drawOffer"), drawOffer}, {QStringLiteral("result"), result},
            {QStringLiteral("reason"), reason}, {QStringLiteral("moves"), QJsonArray::fromStringList(moves)}};
}

bool Match::restore(const QJsonObject& snapshot, Match& match, const Match* previous)
{
    Match restored;
    restored.id = snapshot.value(QStringLiteral("match")).toString();
    restored.base = snapshot.value(QStringLiteral("base")).toInt(-1);
    restored.increment = snapshot.value(QStringLiteral("increment")).toInt(-1);
    const auto side = snapshot.value(QStringLiteral("hostSide")).toInt(-1);
    restored.revision = snapshot.value(QStringLiteral("revision")).toInt(-1);
    restored.whiteMs = snapshot.value(QStringLiteral("whiteMs")).toInt(-1);
    restored.blackMs = snapshot.value(QStringLiteral("blackMs")).toInt(-1);
    restored.drawOffer = snapshot.value(QStringLiteral("drawOffer")).toInt(-2);
    const auto result = snapshot.value(QStringLiteral("result")).toString();
    const auto reason = snapshot.value(QStringLiteral("reason")).toString();
    const auto movesValue = snapshot.value(QStringLiteral("moves"));
    const auto moves = movesValue.toArray();
    if (QUuid::fromString(restored.id).isNull() || restored.base < 0 || restored.base > 3600
        || restored.increment < 0 || restored.increment > 60 || side < 0 || side > 1
        || !movesValue.isArray() || moves.size() > 20000 || restored.revision < moves.size()
        || restored.whiteMs < 0 || restored.whiteMs > 86400000 || restored.blackMs < 0
        || restored.blackMs > 86400000 || restored.drawOffer < -1 || restored.drawOffer > 1
        || (!result.isEmpty() && result != QStringLiteral("1-0") && result != QStringLiteral("0-1")
            && result != QString::fromLatin1(draw))
        || (result.isEmpty() != reason.isEmpty()))
        return false;
    restored.hostSide = Side(side);
    qsizetype start = 0;
    if (previous && restored.id == previous->id) {
        if (previous->base != restored.base || previous->increment != restored.increment
            || previous->hostSide != restored.hostSide || previous->moves.size() > moves.size()) return false;
        start = previous->moves.size();
        for (qsizetype i = 0; i < start; ++i)
            if (moves.at(i).toString() != previous->moves.at(i)) return false;
        restored.moves = previous->moves;
        restored.board = previous->board;
        if (restored.board.game_over) {
            restored.result = previous->result;
            restored.reason = previous->reason;
        }
    } else restored.initialize();
    for (auto i = start; i < moves.size(); ++i)
        if (!moves.at(i).isString() || !restored.play(moves.at(i).toString())) return false;
    if ((!restored.result.isEmpty() || reason == QStringLiteral("board"))
        && (restored.result != result || reason != restored.reason)) return false;
    restored.whiteMs = snapshot.value(QStringLiteral("whiteMs")).toInt();
    restored.blackMs = snapshot.value(QStringLiteral("blackMs")).toInt();
    restored.result = result;
    restored.reason = reason;
    match = std::move(restored);
    return true;
}

} // namespace lan
