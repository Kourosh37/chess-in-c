#include "game_controller.hpp"
#include "game_record.hpp"

#include <QDateTime>
#include <QJsonArray>

#include <algorithm>

void GameController::updateContinue()
{
    continueId_.clear();
    for (const auto& id : game_record::list()) {
        const auto record = game_record::read(id);
        if (!record.isEmpty() && !record.value(QStringLiteral("finished")).toBool()) {
            continueId_ = id;
            break;
        }
    }
}

bool GameController::saveMatch()
{
    if (!active() || networkMatch() || timeline_.empty() || takebackPending_) return true;
    const auto& base = timeline_.front();
    QJsonArray moves;
    for (std::size_t i = 1; i < timeline_.size(); ++i) {
        const auto& state = timeline_[i];
        QJsonObject entry{
            {QStringLiteral("move"), game_record::uci(state.played)},
            {QStringLiteral("text"), state.moveText},
            {QStringLiteral("clock"), state.clock},
            {QStringLiteral("whiteClock"), state.playerClocks[SIDE_WHITE]},
            {QStringLiteral("blackClock"), state.playerClocks[SIDE_BLACK]},
            {QStringLiteral("ending"), static_cast<int>(state.ending)},
            {QStringLiteral("resigningSide"), state.resigningSide},
            {QStringLiteral("wins"), qint64(state.wins) - base.wins},
            {QStringLiteral("losses"), qint64(state.losses) - base.losses},
            {QStringLiteral("draw"), state.drawReason},
            {QStringLiteral("timedOut"), state.timedOut},
            {QStringLiteral("timeoutLoser"), state.timeoutLoser}
        };
        if (state.reviewId) {
            entry.insert(QStringLiteral("grade"), static_cast<int>(state.review.grade));
            if (state.review.grade > MoveGrade::Pending) {
                entry.insert(QStringLiteral("best"), game_record::uci(state.review.bestMove));
                entry.insert(QStringLiteral("pointsLost"), state.review.expectedPointsLost);
            }
        }
        moves.append(entry);
    }
    const QJsonObject record{
        {QStringLiteral("schema"), 1},
        {QStringLiteral("mode"), static_cast<int>(local() ? MatchMode::Local
                                                       : practice() ? MatchMode::Practice : MatchMode::Serious)},
        {QStringLiteral("black"), app_.human_side == SIDE_BLACK},
        {QStringLiteral("rotate"), rotateLocalBoard_},
        {QStringLiteral("difficulty"), app_.ai_difficulty},
        {QStringLiteral("touchMove"), app_.touch_move_enabled},
        {QStringLiteral("turnTime"), app_.turn_timer_enabled ? app_.turn_time_seconds : 0},
        {QStringLiteral("baseTime"), app_.game_clock_seconds},
        {QStringLiteral("increment"), app_.game_clock_increment},
        {QStringLiteral("whiteClock"), app_.player_time_remaining[SIDE_WHITE]},
        {QStringLiteral("blackClock"), app_.player_time_remaining[SIDE_BLACK]},
        {QStringLiteral("clock"), app_.turn_time_remaining},
        {QStringLiteral("initialClock"), base.clock},
        {QStringLiteral("cursor"), qint64(cursor_)},
        {QStringLiteral("moves"), moves},
        {QStringLiteral("finished"), finished()},
        {QStringLiteral("result"), !finished() ? QStringLiteral("*")
            : app_.draw_reason != DRAW_NONE || ending_ == MatchEnding::Agreement ? QStringLiteral("1/2-1/2")
            : (ending_ == MatchEnding::Resignation ? resigningSide_
                : app_.timeout_game_over ? app_.timeout_loser : app_.position.side_to_move) == SIDE_BLACK
                ? QStringLiteral("1-0") : QStringLiteral("0-1")},
        {QStringLiteral("summary"), finished() ? status() : QString()},
        {QStringLiteral("updated"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}
    };
    lastMatchSave_.start();
    if (!game_record::write(matchId_, record)) {
        storageMessage_ = tr("Could not save this game.");
        emit libraryChanged();
        return false;
    }
    const auto previous = continueId_;
    if (!finished())
        continueId_ = matchId_;
    else if (continueId_ == matchId_)
        updateContinue();
    if (previous != continueId_ || !storageMessage_.isEmpty()) {
        storageMessage_.clear();
        emit libraryChanged();
    }
    return true;
}

bool GameController::resume()
{
    return resumeSaved(continueId_);
}

bool GameController::resumeSaved(const QString& id)
{
    if (active() || id.isEmpty()) return false;
    const auto record = game_record::read(id);
    const auto steps = record.value(QStringLiteral("moves")).toArray();
    const int cursor = record.value(QStringLiteral("cursor")).toInt(-1);
    const int mode = record.value(QStringLiteral("mode")).toInt(-1);
    const auto invalid = [this] {
        storageMessage_ = tr("This saved game could not be opened.");
        emit libraryChanged();
        return false;
    };
    if (cursor < 0 || cursor > steps.size() || steps.size() > 20000 || mode < 0 ||
        mode > static_cast<int>(MatchMode::Serious) || record.value(QStringLiteral("finished")).toBool())
        return invalid();

    std::vector<MatchState> restored;
    restored.reserve(static_cast<std::size_t>(steps.size()) + 1);
    MatchState state{};
    position_set_start(&state.position);
    state.from = state.to = -1;
    state.clock = float(record.value(QStringLiteral("initialClock")).toDouble());
    const int baseTime = std::clamp(record.value(QStringLiteral("baseTime")).toInt(), 0, 3600);
    state.playerClocks[SIDE_WHITE] = state.playerClocks[SIDE_BLACK] = float(baseTime);
    const auto clockValue = [](const QJsonObject& value, const QString& key) {
        return float(std::clamp(value.value(key).toDouble(), 0.0, 86400.0));
    };
    const auto atCursor = cursor > 0 ? steps.at(cursor - 1).toObject() : QJsonObject{};
    const auto baselineWins = app_.profile.wins - std::min<quint32>(app_.profile.wins,
        atCursor.value(QStringLiteral("wins")).toInt() > 0 ? 1 : 0);
    const auto baselineLosses = app_.profile.losses - std::min<quint32>(app_.profile.losses,
        atCursor.value(QStringLiteral("losses")).toInt() > 0 ? 1 : 0);
    state.wins = baselineWins;
    state.losses = baselineLosses;
    restored.push_back(state);
    const Side human = record.value(QStringLiteral("black")).toBool() ? SIDE_BLACK : SIDE_WHITE;
    for (const auto& value : steps) {
        const auto entry = value.toObject();
        Move move;
        if (!game_record::legalMove(state.position, entry.value(QStringLiteral("move")).toString(), move))
            return invalid();
        const auto side = state.position.side_to_move;
        if (move.flags & MOVE_FLAG_CAPTURE) {
            Side capturedSide;
            PieceType capturedPiece;
            const int square = move.to + ((move.flags & MOVE_FLAG_EN_PASSANT) ? (side == SIDE_WHITE ? -8 : 8) : 0);
            if (!position_piece_at(&state.position, square, &capturedSide, &capturedPiece)) return invalid();
            state.captures[side].append(QStringLiteral("%1%2")
                .arg(capturedSide == SIDE_WHITE ? QLatin1Char('w') : QLatin1Char('b'))
                .arg(QLatin1Char("pnbrqk"[capturedPiece])));
        }
        Position before = state.position;
        if (!engine_apply_move(&state.position, move)) return invalid();
        state.played = move;
        state.from = move.from;
        state.to = move.to;
        state.moveText = entry.value(QStringLiteral("text")).toString().left(63);
        state.moveFlags = move.flags;
        state.clock = float(entry.value(QStringLiteral("clock")).toDouble());
        state.playerClocks[SIDE_WHITE] = clockValue(entry, QStringLiteral("whiteClock"));
        state.playerClocks[SIDE_BLACK] = clockValue(entry, QStringLiteral("blackClock"));
        state.ending = static_cast<MatchEnding>(std::clamp(entry.value(QStringLiteral("ending")).toInt(), 0, 2));
        state.resigningSide = entry.value(QStringLiteral("resigningSide")).toInt() == SIDE_BLACK ? SIDE_BLACK : SIDE_WHITE;
        state.wins = baselineWins + (entry.value(QStringLiteral("wins")).toInt() > 0);
        state.losses = baselineLosses + (entry.value(QStringLiteral("losses")).toInt() > 0);
        const int reason = entry.value(QStringLiteral("draw")).toInt();
        if (reason < DRAW_NONE || reason > DRAW_TIMEOUT) return invalid();
        state.drawReason = static_cast<DrawReason>(reason);
        state.timedOut = entry.value(QStringLiteral("timedOut")).toBool();
        state.timeoutLoser = entry.value(QStringLiteral("timeoutLoser")).toInt() == SIDE_BLACK ? SIDE_BLACK : SIDE_WHITE;
        state.reviewId = 0;
        state.review = {};
        if (mode == static_cast<int>(MatchMode::Practice) && side == human) {
            const int grade = entry.value(QStringLiteral("grade")).toInt();
            state.reviewId = ++nextReviewId_;
            state.review.grade = MoveGrade::Pending;
            if (grade >= static_cast<int>(MoveGrade::Book) && grade <= static_cast<int>(MoveGrade::Miss) &&
                game_record::legalMove(before, entry.value(QStringLiteral("best")).toString(), state.review.bestMove)) {
                state.review.grade = static_cast<MoveGrade>(grade);
                state.review.expectedPointsLost = entry.value(QStringLiteral("pointsLost")).toDouble();
            }
        }
        restored.push_back(state);
    }

    cancelAiMove();
    reviewCanceled_ = true;
    matchId_ = id;
    continueId_ = id;
    practice_ = mode == static_cast<int>(MatchMode::Practice);
    rotateLocalBoard_ = record.value(QStringLiteral("rotate")).toBool();
    promotionTarget_ = -1;
    app_.screen = SCREEN_PLAY;
    app_.mode = mode == static_cast<int>(MatchMode::Local) ? MODE_LOCAL : MODE_SINGLE;
    app_.human_side = human;
    app_.game_clock_seconds = baseTime;
    app_.game_clock_increment = std::clamp(record.value(QStringLiteral("increment")).toInt(), 0, 60);
    const int seconds = record.value(QStringLiteral("turnTime")).toInt();
    app_.turn_time_seconds = seconds >= 10 && seconds <= 600 ? seconds : 0;
    app_.turn_timer_enabled = app_.turn_time_seconds != 0;
    app_.touch_move_enabled = record.value(QStringLiteral("touchMove")).toBool();
    app_set_ai_difficulty(&app_, record.value(QStringLiteral("difficulty")).toInt(60));
    timeline_ = std::move(restored);
    cursor_ = static_cast<std::size_t>(cursor);
    restoreBoard();
    if (baseTime) {
        app_.player_time_remaining[SIDE_WHITE] = clockValue(record, QStringLiteral("whiteClock"));
        app_.player_time_remaining[SIDE_BLACK] = clockValue(record, QStringLiteral("blackClock"));
        app_.turn_time_remaining = app_.player_time_remaining[app_.position.side_to_move];
    } else {
        app_.turn_time_remaining = float(std::clamp(record.value(QStringLiteral("clock")).toDouble(),
                                                    0.0, double(app_.turn_time_seconds)));
    }
    elapsed_.restart();
    lastMatchSave_.start();
    storageMessage_.clear();
    updateAudio();
    emit boardChanged();
    emit reviewsChanged();
    emit clockChanged();
    emit settingsChanged();
    emit libraryChanged();
    requestAiMove();
    requestReview();
    return true;
}
