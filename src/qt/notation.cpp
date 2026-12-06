#include "notation.hpp"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QStringList>
#include <utility>

#include "game_record.hpp"

namespace {
QString tr(const char* text) { return QCoreApplication::translate("Notation", text); }
const QStringList results{QStringLiteral("1-0"), QStringLiteral("0-1"),
                          QStringLiteral("1/2-1/2"), QStringLiteral("*")};

QString normalizeSan(QString text)
{
    text.replace(QLatin1Char('0'), QLatin1Char('O'));
    static const QRegularExpression annotations(QStringLiteral("[!?+#]+$"));
    text.remove(annotations);
    return text;
}
}

QString notation::square(int index)
{
    return QString(QLatin1Char('a' + index % 8)) + QLatin1Char('1' + index / 8);
}

QString notation::fen(const Position& position)
{
    QString text;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            Side side;
            PieceType type;
            if (!position_piece_at(&position, rank * 8 + file, &side, &type)) {
                ++empty;
                continue;
            }
            if (empty) text += QString::number(std::exchange(empty, 0));
            text += QLatin1Char(piece_to_char(side, type));
        }
        if (empty) text += QString::number(empty);
        if (rank) text += QLatin1Char('/');
    }
    text += position.side_to_move == SIDE_WHITE ? QStringLiteral(" w ") : QStringLiteral(" b ");
    if (!position.castling_rights) text += QLatin1Char('-');
    for (int bit = 0; bit < 4; ++bit)
        if (position.castling_rights & (1 << bit)) text += QLatin1Char("KQkq"[bit]);
    text += QLatin1Char(' ');
    text += position.en_passant_square < 0 ? QStringLiteral("-") : square(position.en_passant_square);
    return text + QStringLiteral(" %1 %2").arg(position.halfmove_clock).arg(position.fullmove_number);
}

bool notation::parseFen(const QString& text, Position& position)
{
    const auto value = text.simplified();
    if (value.split(QLatin1Char(' ')).size() != 6 ||
        !position_set_from_fen(&position, value.toLatin1().constData()))
        return false;
    constexpr uint64_t edgeRanks = UINT64_C(0xff000000000000ff);
    for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
        const auto kings = position.pieces[side][PIECE_KING];
        if (!kings || (kings & (kings - 1)) || (position.pieces[side][PIECE_PAWN] & edgeRanks))
            return false;
    }
    for (int bit = 0; bit < 4; ++bit) {
        if (!(position.castling_rights & (1 << bit))) continue;
        const auto side = bit < 2 ? SIDE_WHITE : SIDE_BLACK;
        const int offset = side == SIDE_WHITE ? 0 : 56;
        if (!(position.pieces[side][PIECE_KING] & (UINT64_C(1) << (offset + 4))) ||
            !(position.pieces[side][PIECE_ROOK] & (UINT64_C(1) << (offset + (bit % 2 ? 0 : 7)))))
            return false;
    }
    const Side other = position.side_to_move == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    return !engine_in_check(&position, other);
}

QString notation::san(const Position& position, Move move)
{
    QString text;
    if (move.flags & MOVE_FLAG_KING_CASTLE) text = QStringLiteral("O-O");
    else if (move.flags & MOVE_FLAG_QUEEN_CASTLE) text = QStringLiteral("O-O-O");
    else {
        PieceType kind;
        if (!position_piece_at(&position, move.from, nullptr, &kind)) return {};
        const bool capture = move.flags & MOVE_FLAG_CAPTURE;
        const auto origin = square(move.from);
        if (kind == PIECE_PAWN) {
            if (capture) text += origin.at(0);
        } else {
            text += QLatin1Char("PNBRQK"[kind]);
            bool sameFile = false, sameRank = false, ambiguous = false;
            MoveList legal;
            generate_legal_moves(&position, &legal);
            for (int i = 0; i < legal.count; ++i) {
                const auto alternative = legal.moves[i];
                PieceType other;
                if (alternative.to != move.to || alternative.from == move.from ||
                    !position_piece_at(&position, alternative.from, nullptr, &other) || other != kind)
                    continue;
                ambiguous = true;
                sameFile |= alternative.from % 8 == move.from % 8;
                sameRank |= alternative.from / 8 == move.from / 8;
            }
            if (ambiguous) {
                if (!sameFile) text += origin.at(0);
                else if (!sameRank) text += origin.at(1);
                else text += origin;
            }
        }
        if (capture) text += QLatin1Char('x');
        text += square(move.to);
        if (move.flags & MOVE_FLAG_PROMOTION)
            text += QStringLiteral("=") + QLatin1Char("PNBRQK"[move.promotion]);
    }

    auto next = position;
    if (engine_apply_move(&next, move) && engine_in_check(&next, next.side_to_move))
        text += engine_has_legal_move(&next) ? QLatin1Char('+') : QLatin1Char('#');
    return text;
}

QString notation::pgn(const Game& game)
{
    Position standard;
    position_set_start(&standard);
    const auto initial = fen(game.start);
    QString text;
    auto header = [&](const QString& name, QString value) {
        value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        value.remove(QLatin1Char('\n'));
        text += QStringLiteral("[%1 \"%2\"]\n").arg(name, value);
    };
    for (const auto& name : {QStringLiteral("Event"), QStringLiteral("Site"), QStringLiteral("Date"),
                            QStringLiteral("Round"), QStringLiteral("White"), QStringLiteral("Black")})
        header(name, game.tags.value(name, QStringLiteral("?")));
    header(QStringLiteral("Result"), game.result);
    if (initial != fen(standard)) {
        header(QStringLiteral("SetUp"), QStringLiteral("1"));
        header(QStringLiteral("FEN"), initial);
    }
    text += QLatin1Char('\n');
    auto position = game.start;
    QStringList tokens;
    for (std::size_t i = 0; i < game.moves.size(); ++i) {
        if (position.side_to_move == SIDE_WHITE || !i)
            tokens << QString::number(position.fullmove_number)
                + (position.side_to_move == SIDE_WHITE ? QStringLiteral(".") : QStringLiteral("..."));
        tokens << san(position, game.moves[i]);
        engine_apply_move(&position, game.moves[i]);
    }
    tokens << game.result;
    int width = 0;
    for (const auto& token : tokens) {
        if (width && width + token.size() + 1 > 78) {
            text += QLatin1Char('\n');
            width = 0;
        }
        if (width) text += QLatin1Char(' ');
        text += token;
        width += int(token.size()) + 1;
    }
    return text + QLatin1Char('\n');
}

bool notation::parsePgn(const QString& text, Game& game, QString& error)
{
    if (text.trimmed().isEmpty() || text.size() > 1024 * 1024) {
        error = tr("Choose a non-empty PGN smaller than 1 MB.");
        return false;
    }
    Game parsed;
    position_set_start(&parsed.start);
    static const QRegularExpression tag(QStringLiteral(R"pgn(\G\s*\[([A-Za-z0-9_]+)\s+"((?:[^"\\]|\\.)*)"\s*\])pgn"));
    qsizetype start = 0;
    while (true) {
        const auto match = tag.match(text, start);
        if (!match.hasMatch()) break;
        QString value = match.captured(2);
        value.replace(QRegularExpression(QStringLiteral(R"(\\(["\\]))")), QStringLiteral("\\1"));
        parsed.tags.insert(match.captured(1), value);
        start = match.capturedEnd();
    }
    if (parsed.tags.contains(QStringLiteral("FEN")) &&
        !parseFen(parsed.tags.value(QStringLiteral("FEN")), parsed.start)) {
        error = tr("The PGN contains an invalid starting position.");
        return false;
    }

    QString mainLine;
    int variations = 0;
    const auto invalid = [&](const QString& token) {
        error = tr("Unexpected PGN token: %1").arg(token.left(60));
        return false;
    };
    for (qsizetype i = start; i < text.size(); ++i) {
        const auto c = text[i];
        if (c == QLatin1Char('{') || c == QLatin1Char(';') || c == QLatin1Char('%')) {
            const bool brace = c == QLatin1Char('{');
            const auto end = text.indexOf(brace ? QLatin1Char('}') : QLatin1Char('\n'), i + 1);
            if (brace && end < 0) return invalid(QStringLiteral("{"));
            if (end < 0) break;
            i = end;
            if (!variations) mainLine += QLatin1Char(' ');
        } else if (c == QLatin1Char('(')) {
            ++variations;
        } else if (c == QLatin1Char(')')) {
            if (!variations) return invalid(QStringLiteral(")"));
            if (--variations == 0) mainLine += QLatin1Char(' ');
        } else if (!variations) {
            mainLine += c;
        }
    }
    if (variations) return invalid(QStringLiteral("("));
    mainLine.remove(QRegularExpression(QStringLiteral(R"(\$\d+)")));
    static const QRegularExpression moveNumber(QStringLiteral(R"(^\d+\.+)"));
    static const QRegularExpression destination(QStringLiteral(R"(([a-h][1-8])(?:=?[NBRQnbrq])?$)"));
    Position position = parsed.start;
    bool ended = false;
    for (auto token : mainLine.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)) {
        token.remove(moveNumber);
        if (token.isEmpty() || token == QStringLiteral("e.p.")) continue;
        if (ended) return invalid(token);
        if (results.contains(token)) {
            parsed.result = token;
            ended = true;
            continue;
        }
        MoveList legal;
        generate_legal_moves(&position, &legal);
        const auto normalized = normalizeSan(token);
        const auto target = destination.match(normalized).captured(1);
        int found = -1;
        for (int i = 0; i < legal.count; ++i) {
            const auto candidate = legal.moves[i];
            if (!target.isEmpty() && square(candidate.to) != target) continue;
            if (game_record::uci(candidate) == token || normalizeSan(san(position, candidate)) == normalized) {
                if (found >= 0) return invalid(token);
                found = i;
            }
        }
        if (found < 0 || parsed.moves.size() >= 20000) return invalid(token);
        parsed.moves.push_back(legal.moves[found]);
        engine_apply_move(&position, legal.moves[found]);
    }
    const auto headerResult = parsed.tags.value(QStringLiteral("Result"), parsed.result);
    if (!results.contains(headerResult) || (ended && headerResult != parsed.result))
        return invalid(headerResult);
    parsed.result = headerResult;
    game = std::move(parsed);
    error.clear();
    return true;
}
