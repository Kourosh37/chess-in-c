#include "game_controller.hpp"
#include "app_storage.h"
#include "game_record.hpp"
#include "notation.hpp"

#include <QRandomGenerator>
#include <QFileInfo>
#include <QDir>

#include <QUuid>

#include <QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace {
constexpr int minimumAiTurnMs = 1000;
constexpr int aiClockMarginMs = 200;

QString pieceCode(Side side, PieceType piece)
{
    return QStringLiteral("%1%2")
        .arg(side == SIDE_WHITE ? QLatin1Char('w') : QLatin1Char('b'))
        .arg(QLatin1Char("pnbrqk"[piece]));
}

QString sideName(Side side)
{
    return side == SIDE_WHITE ? GameController::tr("White") : GameController::tr("Black");
}

Side opposite(Side side)
{
    return side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
}
}

GameController::GameController(QObject* parent) : QObject(parent),
    lan_([] {
        const auto path = QString::fromUtf8(app_storage_settings_path());
        return path.isEmpty() ? QString{} : QFileInfo(path).absoluteDir().filePath(QStringLiteral("lan"));
    }())
{
    app_init(&app_);
    connect(&lan_, &lan::Session::changed, this, &GameController::syncLan);
    connect(&lan_, &lan::Session::positionChanged, this, &GameController::syncLan);
    connect(&lan_, &lan::Session::clockChanged, this, &GameController::clockChanged);
    updateContinue();
    updateAudio();
    connect(&timer_, &QTimer::timeout, this, &GameController::tick);
    takebackDelay_.setSingleShot(true);
    takebackDelay_.setTimerType(Qt::PreciseTimer);
    connect(&takebackDelay_, &QTimer::timeout, this, &GameController::stepTakeback);
    aiMoveDelay_.setSingleShot(true);
    aiMoveDelay_.setTimerType(Qt::PreciseTimer);
    connect(&aiMoveDelay_, &QTimer::timeout, this, &GameController::playAiMove);
    connect(&reviewSearch_, &QFutureWatcher<MoveReview>::finished, this, [this] {
        const auto id = std::exchange(activeReviewId_, quint64(0));
        if (!reviewCanceled_) {
            const auto entry = std::find_if(timeline_.begin(), timeline_.end(),
                [id](const MatchState& state) { return state.reviewId == id; });
            if (entry != timeline_.end()) {
                entry->review = reviewSearch_.result();
                saveMatch();
                emit reviewsChanged();
            }
        }
        requestReview();
    });
    connect(&search_, &QFutureWatcher<SearchResult>::finished, this, [this] {
        searchActive_ = false;
        if (canceled_ || !thinking()) {
            requestAiMove();
            return;
        }
        playAiMove();
    });
    elapsed_.start();
    timer_.start(25);
}

GameController::~GameController()
{
    suspended_ = true;
    finishTakeback();
    saveMatch();
    cancelAiMove();
    reviewCanceled_ = true;
    search_.waitForFinished();
    reviewSearch_.waitForFinished();
    if (app_.settings_dirty)
        app_save_settings(&app_);
}

QVariantList GameController::squares() const
{
    QVariantList cells;
    cells.reserve(64);
    const auto turn = app_.position.side_to_move;
    const int checkedKing = engine_in_check(&app_.position, turn)
        ? engine_find_king_square(&app_.position, turn) : -1;
    for (int index = 0; index < 64; ++index) {
        const int row = index / 8;
        const int column = index % 8;
        const int square = flipped() ? row * 8 + 7 - column : (7 - row) * 8 + column;
        Side side;
        PieceType piece;
        const bool occupied = position_piece_at(&app_.position, square, &side, &piece);
        QString label = QStringLiteral("%1%2").arg(QLatin1Char('a' + square % 8)).arg(square / 8 + 1);
        if (occupied) {
            const QString names[] = {tr("pawn"), tr("knight"), tr("bishop"), tr("rook"), tr("queen"), tr("king")};
            label = tr("%1, %2 %3").arg(label, sideName(side), names[piece]);
        }
        const auto* begin = app_.legal_moves.moves;
        const bool legal = app_.has_selection && std::any_of(begin, begin + app_.legal_moves.count,
            [&](Move move) { return move.from == app_.selected_square && move.to == square; });
        cells.append(QVariantMap{
            {QStringLiteral("square"), square},
            {QStringLiteral("piece"), occupied ? pieceCode(side, piece) : QString()},
            {QStringLiteral("label"), label},
            {QStringLiteral("selected"), square == app_.selected_square},
            {QStringLiteral("legal"), legal},
            {QStringLiteral("last"), square == app_.last_move_from || square == app_.last_move_to},
            {QStringLiteral("check"), square == checkedKing},
            {QStringLiteral("file"), row == 7 ? QString(QLatin1Char('a' + square % 8)) : QString()},
            {QStringLiteral("rank"), column == 0 ? QString::number(square / 8 + 1) : QString()}
        });
    }
    return cells;
}

QVariantMap GameController::lastMove() const
{
    if (!animateLastMove_ || app_.last_move_from < 0 || !active())
        return {};
    const auto index = [&](int square) {
        const int file = square % 8;
        const int rank = square / 8;
        return flipped() ? rank * 8 + 7 - file : (7 - rank) * 8 + file;
    };
    return {{QStringLiteral("from"), index(app_.last_move_from)},
            {QStringLiteral("to"), index(app_.last_move_to)},
            {QStringLiteral("piece"), pieceCode(app_.move_anim_side, app_.move_anim_piece)}};
}

QStringList GameController::history() const
{
    if (networkMatch()) return lanHistory_;
    QStringList lines;
    for (int i = 0; i < app_.move_log_count; ++i)
        lines.append(QString::fromUtf8(app_.move_log[i]));
    return lines;
}

QStringList GameController::historyPieces() const
{
    if (networkMatch()) return lanHistoryPieces_;
    QStringList pieces;
    const auto count = static_cast<std::size_t>(app_.move_log_count);
    if (count > cursor_ || cursor_ >= timeline_.size()) return pieces;
    for (auto move = cursor_ - count + 1; move <= cursor_; ++move)
        pieces.append(notation::pieceAt(timeline_[move - 1].position, timeline_[move].from));
    return pieces;
}

QVariantMap GameController::reviewInfo(const MatchState& state) const
{
    using Grade = MoveGrade;
    QString title;
    QString symbol;
    QString tone = QStringLiteral("neutral");
    switch (state.review.grade) {
    case Grade::None: return {};
    case Grade::Pending: title = tr("Analysing move"); symbol = QStringLiteral("…"); break;
    case Grade::Book: title = tr("Book"); symbol = QStringLiteral("▤"); tone = QStringLiteral("book"); break;
    case Grade::Brilliant: title = tr("Brilliant"); symbol = QStringLiteral("!!"); tone = QStringLiteral("strong"); break;
    case Grade::Great: title = tr("Great"); symbol = QStringLiteral("!"); tone = QStringLiteral("strong"); break;
    case Grade::Best: title = tr("Best"); symbol = QStringLiteral("★"); tone = QStringLiteral("positive"); break;
    case Grade::Excellent: title = tr("Excellent"); symbol = QStringLiteral("✓"); tone = QStringLiteral("positive"); break;
    case Grade::Good: title = tr("Good"); symbol = QStringLiteral("✓"); tone = QStringLiteral("good"); break;
    case Grade::Inaccuracy: title = tr("Inaccuracy"); symbol = QStringLiteral("?!"); tone = QStringLiteral("caution"); break;
    case Grade::Mistake: title = tr("Mistake"); symbol = QStringLiteral("?"); tone = QStringLiteral("caution"); break;
    case Grade::Blunder: title = tr("Blunder"); symbol = QStringLiteral("??"); tone = QStringLiteral("negative"); break;
    case Grade::Miss: title = tr("Miss"); symbol = QStringLiteral("×"); tone = QStringLiteral("negative"); break;
    }

    QString alternative;
    if (state.review.expectedPointsLost >= 0.02) {
        char uci[6];
        move_to_uci(state.review.bestMove, uci);
        alternative = tr("Better move: %1").arg(QString::fromLatin1(uci));
    }
    return {{QStringLiteral("title"), title}, {QStringLiteral("symbol"), symbol},
            {QStringLiteral("tone"), tone}, {QStringLiteral("alternative"), alternative},
            {QStringLiteral("grade"), static_cast<int>(state.review.grade)}};
}

QVariantList GameController::moveReviews() const
{
    QVariantList reviews;
    if (!active() || !practice()) return reviews;
    const std::size_t first = cursor_ - app_.move_log_count + 1;
    for (std::size_t i = first; i <= cursor_; ++i)
        reviews.append(reviewInfo(timeline_[i]));
    return reviews;
}

QVariantMap GameController::latestReview() const
{
    if (!active() || !practice()) return {};
    for (std::size_t i = cursor_; i > 0; --i) {
        if (!timeline_[i].reviewId) continue;
        auto info = reviewInfo(timeline_[i]);
        if (!info.isEmpty())
            info.insert(QStringLiteral("square"),
                        i == cursor_ && timeline_[i].review.grade != MoveGrade::Pending ? timeline_[i].to : -1);
        return info;
    }
    return {};
}

QVariantMap GameController::settings() const
{
    return {
        {QStringLiteral("theme"), app_.theme},
        {QStringLiteral("pieceSet"), app_.piece_set},
        {QStringLiteral("difficulty"), app_.ai_difficulty},
        {QStringLiteral("difficultyLevel"), app_ai_level(&app_)},
        {QStringLiteral("touchMove"), app_.touch_move_enabled},
        {QStringLiteral("turnTime"), app_.turn_timer_enabled ? app_.turn_time_seconds : 0},
        {QStringLiteral("sound"), app_.sound_enabled},
        {QStringLiteral("effects"), app_.sfx_volume},
        {QStringLiteral("menuMusic"), app_.menu_music_volume},
        {QStringLiteral("gameMusic"), app_.game_music_volume},
        {QStringLiteral("message"), QString::fromUtf8(app_.settings_status)}
    };
}

QString GameController::status() const
{
    if (networkMatch() && !lan_.message().isEmpty()) return lan_.message();
    if (networkMatch() && lan_.phase() == lan::Session::Running && lan_.pendingMove())
        return tr("Confirming your action…");
    if (ending_ == MatchEnding::Resignation)
        return tr("%1 wins by resignation").arg(sideName(opposite(resigningSide_)));
    if (ending_ == MatchEnding::Agreement) return tr("Draw by agreement");
    const auto turn = app_.position.side_to_move;
    const bool check = engine_in_check(&app_.position, turn);
    switch (app_.draw_reason) {
    case DRAW_STALEMATE: return tr("Draw by stalemate");
    case DRAW_DEAD_MATERIAL: return tr("Draw by insufficient material");
    case DRAW_REPETITION: return tr("Draw by repetition");
    case DRAW_MOVE_LIMIT: return tr("Draw by move limit");
    case DRAW_TIMEOUT: return tr("Draw on time · no mating material");
    default: break;
    }
    if (app_.timeout_game_over)
        return tr("%1 wins on time").arg(sideName(opposite(app_.timeout_loser)));
    if (finished())
        return check ? tr("%1 wins by checkmate").arg(sideName(opposite(turn))) : tr("Draw by stalemate");
    if (promotionPending())
        return tr("Choose a promotion");
    if (thinking())
        return tr("Computer is thinking…");
    if (networkMatch() && lan_.drawOffered()) return tr("Opponent offered a draw");
    if (networkMatch() && !check)
        return turn == lan_.seat() ? tr("Your move") : tr("Opponent’s move");
    return check ? tr("%1 is in check").arg(sideName(turn)) : tr("%1 to move").arg(sideName(turn));
}

QString GameController::clock() const
{
    return clockFor(app_.position.side_to_move);
}

QString GameController::clockFor(Side side) const
{
    if (networkMatch()) {
        if (!lan_.base()) return {};
        const int seconds = (lan_.clock(side) + 999) / 1000;
        return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
    }
    if (!app_has_clock(&app_)) return {};
    if (!app_.game_clock_seconds && side != app_.position.side_to_move) return QStringLiteral("—");
    const double remaining = app_.game_clock_seconds ? app_.player_time_remaining[side] : app_.turn_time_remaining;
    const int seconds = static_cast<int>(std::ceil(remaining));
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QString GameController::playerName() const
{
    return QString::fromUtf8(app_.profile.username);
}

bool GameController::playable() const
{
    return active() && !finished() && !thinking() && !takebackPending_ && (!networkMatch()
        || (lan_.canAct() && lan_.seat() == app_.position.side_to_move));
}

bool GameController::canClaimDraw() const
{
    return playable() && !promotionPending() && app_claimable_draw(&app_) != DRAW_NONE;
}

void GameController::claimDraw()
{
    if (networkMatch()) {
        if (canClaimDraw()) lan_.sendAction(QStringLiteral("claim"));
        return;
    }
    tick();
    if (!canClaimDraw() || !app_claim_draw(&app_)) return;
    finishTurn();
    emit clockChanged();
    emit boardChanged();
}

bool GameController::canUndo() const
{
    // When playing Black, keep the computer's opening move as the first playable position.
    const std::size_t opening = app_.human_side == SIDE_BLACK ? 1 : 0;
    return active() && practice() && !takebackPending_ && !promotionPending() && cursor_ > opening;
}

bool GameController::canRedo() const
{
    return active() && practice() && !takebackPending_ && !promotionPending() && cursor_ + 1 < timeline_.size();
}

GameController::MatchState GameController::checkpoint(const QString& moveText, unsigned moveFlags) const
{
    MatchState state{app_.position, moveText, moveFlags, {captures_[SIDE_WHITE], captures_[SIDE_BLACK]},
            app_.turn_time_remaining, app_.profile.wins, app_.profile.losses,
            app_.last_move_from, app_.last_move_to, app_.timeout_game_over, app_.timeout_loser, app_.draw_reason};
    std::copy_n(app_.player_time_remaining, 2, state.playerClocks);
    state.ending = ending_;
    state.resigningSide = resigningSide_;
    return state;
}

void GameController::restoreBoard()
{
    animateLastMove_ = false;
    const auto& state = timeline_[cursor_];
    app_.position = state.position;
    const std::size_t reversible = std::min<std::size_t>(state.position.halfmove_clock, cursor_);
    app_.position_history_count = static_cast<int>(reversible + 1);
    for (std::size_t i = 0; i <= reversible; ++i)
        app_.position_history[i] = timeline_[cursor_ - reversible + i].position.zobrist_key;
    app_refresh_legal_moves(&app_);
    app_.draw_reason = state.drawReason;
    ending_ = state.ending;
    resigningSide_ = state.resigningSide;
    app_.game_over = app_.game_over || state.timedOut || state.drawReason != DRAW_NONE || ending_ != MatchEnding::None;
    app_.timeout_game_over = state.timedOut;
    app_.timeout_loser = state.timeoutLoser;
    app_.turn_time_remaining = state.clock;
    std::copy_n(state.playerClocks, 2, app_.player_time_remaining);
    app_.last_move_from = state.from;
    app_.last_move_to = state.to;
    app_.has_selection = false;
    app_.selected_square = -1;
    app_.delayed_sfx_pending = false;
    captures_[SIDE_WHITE] = state.captures[SIDE_WHITE];
    captures_[SIDE_BLACK] = state.captures[SIDE_BLACK];

    const std::size_t start = cursor_ > MOVE_LOG_MAX ? cursor_ - MOVE_LOG_MAX : 0;
    app_.move_log_count = static_cast<int>(cursor_ - start);
    for (std::size_t i = start; i < cursor_; ++i) {
        auto& line = app_.move_log[i - start];
        const auto text = timeline_[i + 1].moveText.toUtf8();
        std::snprintf(line, sizeof(line), "%s", text.constData());
    }

}

void GameController::restoreCheckpoint()
{
    restoreBoard();
    const auto& state = timeline_[cursor_];
    if (app_.profile.wins != state.wins || app_.profile.losses != state.losses) {
        app_.profile.wins = state.wins;
        app_.profile.losses = state.losses;
        app_save_settings(&app_);
        emit settingsChanged();
    }

    elapsed_.restart();
    saveMatch();
    emit boardChanged();
    emit reviewsChanged();
    emit clockChanged();
    requestAiMove();
    requestReview();
}

void GameController::stepTakeback()
{
    cancelAiMove();
    const auto previous = cursor_;
    if (cursor_ < takebackTarget_) ++cursor_;
    else --cursor_;
    const auto sound = app_move_sound(timeline_[std::max(previous, cursor_)].moveFlags);
    audio_play(sound);
    if (cursor_ == takebackTarget_) {
        takebackPending_ = false;
        restoreCheckpoint();
        return;
    }

    // Keep each restored ply visible for the full duration of its move effect.
    takebackPending_ = true;
    int delay = 320;
    if (app_.sound_enabled && app_.sfx_volume > 0) {
        if (sound == AUDIO_SFX_PROMOTION) delay = 3100;
        if (sound == AUDIO_SFX_CAPTURE) delay = 2020;
    }
    takebackDelay_.start(delay);
    restoreBoard();
    emit boardChanged();
    emit reviewsChanged();
    emit clockChanged();
}

void GameController::finishTakeback()
{
    if (!takebackPending_) return;
    takebackDelay_.stop();
    takebackPending_ = false;
    cursor_ = takebackTarget_;
    restoreCheckpoint();
}

void GameController::undo()
{
    if (!canUndo()) return;
    takebackTarget_ = cursor_;
    do {
        --takebackTarget_;
    } while (takebackTarget_ > 0 && timeline_[takebackTarget_].position.side_to_move != app_.human_side);
    stepTakeback();
}

void GameController::redo()
{
    if (!canRedo()) return;
    takebackTarget_ = cursor_;
    do {
        ++takebackTarget_;
    } while (takebackTarget_ + 1 < timeline_.size() && timeline_[takebackTarget_].position.side_to_move != app_.human_side);
    stepTakeback();
}

void GameController::start(bool localPlay, bool humanBlack, bool rotateLocalBoard, int baseSeconds, int incrementSeconds)
{
    startMatch(localPlay ? MatchMode::Local : MatchMode::Practice, humanBlack, rotateLocalBoard, baseSeconds, incrementSeconds);
}

void GameController::startComputer(bool practice, bool humanBlack, int baseSeconds, int incrementSeconds)
{
    startMatch(practice ? MatchMode::Practice : MatchMode::Serious, humanBlack, false, baseSeconds, incrementSeconds);
}

void GameController::startMatch(MatchMode mode, bool humanBlack, bool rotateLocalBoard, int baseSeconds, int incrementSeconds)
{
    finishTakeback();
    if (!saveMatch()) return;
    matchId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    cancelAiMove();
    reviewCanceled_ = true;
    practice_ = mode == MatchMode::Practice;
    rotateLocalBoard_ = rotateLocalBoard;
    captures_[SIDE_WHITE].clear();
    captures_[SIDE_BLACK].clear();
    promotionTarget_ = -1;
    ending_ = MatchEnding::None;
    app_.game_clock_seconds = baseSeconds > 0 ? std::clamp(baseSeconds, 10, 3600) : 0;
    app_.game_clock_increment = std::clamp(incrementSeconds, 0, 60);
    app_.human_side = humanBlack ? SIDE_BLACK : SIDE_WHITE;
    app_start_game(&app_, mode == MatchMode::Local ? MODE_LOCAL : MODE_SINGLE);
    timeline_.clear();
    cursor_ = 0;
    animateLastMove_ = false;
    timeline_.push_back(checkpoint({}));
    elapsed_.restart();
    updateAudio();
    saveMatch();
    emit boardChanged();
    emit reviewsChanged();
    emit clockChanged();
    requestAiMove();
}

void GameController::resign()
{
    if (networkMatch()) lan_.sendAction(QStringLiteral("resign"));
    else conclude(MatchEnding::Resignation);
}

void GameController::agreeDraw()
{
    if (networkMatch()) lan_.sendAction(QStringLiteral("draw"));
    else if (local()) conclude(MatchEnding::Agreement);
}

void GameController::declineDraw()
{
    if (networkMatch() && lan_.drawOffered()) lan_.sendAction(QStringLiteral("declineDraw"));
}

void GameController::conclude(MatchEnding ending)
{
    if (takebackPending_) return;
    tick();
    if (!active() || finished()) return;
    ending_ = ending;
    resigningSide_ = local() ? app_.position.side_to_move : app_.human_side;
    app_.game_over = true;
    if (ending == MatchEnding::Resignation && !local()) {
        ++app_.profile.losses;
        app_save_settings(&app_);
    }
    audio_play(AUDIO_SFX_GAME_OVER);
    finishTurn();
    emit boardChanged();
    emit clockChanged();
    emit settingsChanged();
}

void GameController::rematch()
{
    if (networkMatch()) {
        lan_.sendAction(QStringLiteral("rematch"));
        return;
    }
    if (!active() || !finished()) return;
    startMatch(local() ? MatchMode::Local : practice() ? MatchMode::Practice : MatchMode::Serious,
               app_.human_side == SIDE_BLACK, rotateLocalBoard_, app_.game_clock_seconds, app_.game_clock_increment);
}

void GameController::setSuspended(bool suspended)
{
    lan_.suspend(suspended);
    if (suspended_ == suspended) return;
    if (suspended) {
        tick();
        suspended_ = true;
        finishTakeback();
        cancelAiMove();
        saveMatch();
    } else {
        suspended_ = false;
        elapsed_.restart();
        requestAiMove();
    }
}

void GameController::setLocalBoardRotation(bool rotate)
{
    if (!active() || !local() || rotateLocalBoard_ == rotate)
        return;
    rotateLocalBoard_ = rotate;
    animateLastMove_ = false;
    saveMatch();
    emit boardChanged();
}

void GameController::leave()
{
    if (networkMatch()) {
        lan_.leave();
        return;
    }
    finishTakeback();
    if (!saveMatch()) return;
    cancelAiMove();
    reviewCanceled_ = true;
    promotionTarget_ = -1;
    app_.screen = SCREEN_MENU;
    app_.delayed_sfx_pending = false;
    updateAudio();
    emit boardChanged();
    emit reviewsChanged();
}

void GameController::selectSquare(int square)
{
    tick();
    if (!playable() || promotionPending() || square < 0 || square >= 64)
        return;
    const auto* begin = app_.legal_moves.moves;
    const auto* end = begin + app_.legal_moves.count;
    const auto* move = std::find_if(begin, end, [&](Move candidate) {
        return app_.has_selection && candidate.from == app_.selected_square && candidate.to == square;
    });
    if (move != end) {
        if (move->flags & MOVE_FLAG_PROMOTION) {
            promotionTarget_ = square;
            emit boardChanged();
        } else {
            apply(*move);
        }
        return;
    }
    if (app_.has_selection && app_.touch_move_enabled)
        return;
    app_.has_selection = square != app_.selected_square &&
        std::any_of(begin, end, [&](Move candidate) { return candidate.from == square; });
    app_.selected_square = app_.has_selection ? square : -1;
    if (app_.has_selection)
        audio_play(AUDIO_SFX_PIECE_SELECT);
    emit boardChanged();
}

void GameController::promote(int piece)
{
    tick();
    if (!playable() || !promotionPending())
        return;
    for (int i = 0; i < app_.legal_moves.count; ++i) {
        const auto move = app_.legal_moves.moves[i];
        if (move.from == app_.selected_square && move.to == promotionTarget_ && move.promotion == piece) {
            promotionTarget_ = -1;
            apply(move);
            return;
        }
    }
}

void GameController::cancelPromotion()
{
    if (!promotionPending())
        return;
    promotionTarget_ = -1;
    emit boardChanged();
}

void GameController::apply(Move move)
{
    if (networkMatch()) {
        lan_.sendAction(QStringLiteral("move"), game_record::uci(move));
        return;
    }
    const auto capturer = app_.position.side_to_move;
    Side capturedSide;
    PieceType capturedPiece;
    int captureSquare = move.to;
    if (move.flags & MOVE_FLAG_EN_PASSANT)
        captureSquare += capturer == SIDE_WHITE ? -8 : 8;
    const bool capture = (move.flags & MOVE_FLAG_CAPTURE) &&
        position_piece_at(&app_.position, captureSquare, &capturedSide, &capturedPiece);
    if (!app_apply_move(&app_, move))
        return;
    if (capture)
        captures_[capturer].append(pieceCode(capturedSide, capturedPiece));
    animateLastMove_ = true;
    timeline_.resize(cursor_ + 1);
    timeline_.push_back(checkpoint(QString::fromUtf8(app_.move_log[app_.move_log_count - 1]), move.flags));
    ++cursor_;
    auto& state = timeline_.back();
    state.played = move;
    if (practice() && capturer == app_.human_side) {
        state.reviewId = ++nextReviewId_;
        state.review.grade = MoveGrade::Pending;
    }
    elapsed_.restart();
    saveMatch();
    emit boardChanged();
    emit reviewsChanged();
    emit clockChanged();
    if (finished())
        emit settingsChanged();
    requestAiMove();
    requestReview();
}

void GameController::finishTurn()
{
    if (!timeline_.empty()) {
        timeline_.resize(cursor_ + 1);
        auto& state = timeline_[cursor_];
        state.clock = app_.turn_time_remaining;
        state.wins = app_.profile.wins;
        state.losses = app_.profile.losses;
        state.timedOut = app_.timeout_game_over;
        state.timeoutLoser = app_.timeout_loser;
        state.drawReason = app_.draw_reason;
        std::copy_n(app_.player_time_remaining, 2, state.playerClocks);
        state.ending = ending_;
        state.resigningSide = resigningSide_;
    }
    cancelAiMove();
    promotionTarget_ = -1;
    saveMatch();
}

void GameController::tick()
{
    if (suspended_ || takebackPending_) return;
    if (networkMatch()) {
        app_.screen = SCREEN_MENU;
        const bool saving = app_.settings_save_pending;
        app_tick(&app_, elapsed_.restart() / 1000.0f);
        app_.screen = SCREEN_PLAY;
        if (saving && !app_.settings_save_pending) emit settingsChanged();
        return;
    }
    const auto previousClock = clock();
    const bool gameWasOver = finished();
    const bool saveWasPending = app_.settings_save_pending;
    app_tick(&app_, elapsed_.restart() / 1000.0f);
    if (clock() != previousClock) {
        emit clockChanged();
        if (active() && !finished() && lastMatchSave_.hasExpired(5000))
            saveMatch();
    }
    if (!gameWasOver && finished()) {
        finishTurn();
        emit boardChanged();
        emit settingsChanged();
    } else if (saveWasPending && !app_.settings_save_pending) {
        emit settingsChanged();
    }
}

void GameController::cancelAiMove()
{
    canceled_ = true;
    aiMoveDelay_.stop();
}

void GameController::requestAiMove()
{
    if (suspended_ || !thinking() || searchActive_ || aiMoveDelay_.isActive())
        return;
    canceled_ = false;
    searchActive_ = true;
    aiSearchElapsed_.start();
    SearchLimits limits = app_.ai_limits;
    if (limits.vary_opening) limits.seed = QRandomGenerator::global()->generate64();
    if (app_has_clock(&app_))
        limits.max_time_ms = std::min(limits.max_time_ms, std::max(1, int(app_.turn_time_remaining * 1000) - aiClockMarginMs));
    std::vector<uint64_t> played(app_.position_history, app_.position_history + app_.position_history_count);
    search_.setFuture(QtConcurrent::run([position = app_.position, limits, played = std::move(played), this] {
        SearchResult result{};
        engine_.search(&position, &limits, &result, &canceled_, played.data(), int(played.size()));
        return result;
    }));
}

void GameController::playAiMove()
{
    tick();
    if (canceled_ || !thinking())
        return;

    // Recheck the monotonic deadline when the UI timer fires, including coarse platform wakes.
    const int delay = minimumAiTurnMs - static_cast<int>(aiSearchElapsed_.elapsed());
    if (delay > 0) {
        aiMoveDelay_.start(delay);
        return;
    }

    const auto result = search_.result();
    if (result.status == SEARCH_CLAIM_DRAW && app_claim_draw(&app_)) {
        finishTurn();
        emit clockChanged();
        emit boardChanged();
    } else if (result.status == SEARCH_MOVE && result.has_move) {
        apply(result.best_move);
        requestAiMove();
    } else if (result.status == SEARCH_CHECKMATE || result.status == SEARCH_STALEMATE ||
               result.status == SEARCH_AUTOMATIC_DRAW) {
        app_refresh_legal_moves(&app_);
        if (finished()) finishTurn();
        emit clockChanged();
        emit boardChanged();
    }
}

void GameController::requestReview()
{
    if (!active() || !practice() || activeReviewId_)
        return;
    std::size_t ply = 1;
    while (ply <= cursor_ && timeline_[ply].review.grade != MoveGrade::Pending)
        ++ply;
    if (ply > cursor_) return;

    const Position before = timeline_[ply - 1].position;
    const Position beforeOpponent = ply > 1 ? timeline_[ply - 2].position : Position{};
    const auto& entry = timeline_[ply];
    std::vector<uint64_t> history;
    const auto reversible = std::min<std::size_t>(before.halfmove_clock, ply - 1);
    for (std::size_t i = ply - 1 - reversible; i < ply; ++i)
        history.push_back(timeline_[i].position.zobrist_key);
    activeReviewId_ = entry.reviewId;
    reviewCanceled_ = false;
    reviewSearch_.setFuture(QtConcurrent::run([this, before, beforeOpponent, ply, move = entry.played,
                                                history = std::move(history)] {
        return engine_review_move(before, move, ply > 1 ? &beforeOpponent : nullptr,
                                  history.data(), int(history.size()), &reviewCanceled_);
    }));
}

void GameController::setSetting(const QString& name, const QVariant& value)
{
    const auto volume = [&] {
        const float candidate = value.toFloat();
        return std::isfinite(candidate) ? std::clamp(candidate, 0.0f, 1.0f) : 0.0f;
    };
    if (name == QStringLiteral("theme"))
        app_.theme = static_cast<ColorTheme>(std::clamp(value.toInt(), int(THEME_CLASSIC), int(THEME_LIGHT)));
    else if (name == QStringLiteral("pieceSet")) {
        const int set = value.toInt();
        if (set < 0 || set >= PIECE_SET_COUNT)
            return;
        app_.piece_set = static_cast<PieceSet>(set);
    } else if (name == QStringLiteral("difficultyLevel")) {
        const int level = value.toInt();
        if ((active() && (local() || networkMatch())) || level == app_ai_level(&app_) || !app_set_ai_level(&app_, level))
            return;
        if (thinking()) {
            cancelAiMove();
            requestAiMove();
        }
    } else if (name == QStringLiteral("touchMove") && !active())
        app_.touch_move_enabled = value.toBool();
    else if (name == QStringLiteral("turnTime") && !active()) {
        app_.turn_time_seconds = value.toInt() >= 10 ? std::clamp(value.toInt(), 10, 600) : 0;
        app_.turn_timer_enabled = app_.turn_time_seconds != 0;
    } else if (name == QStringLiteral("sound"))
        app_.sound_enabled = value.toBool();
    else if (name == QStringLiteral("effects"))
        app_.sfx_volume = volume();
    else if (name == QStringLiteral("menuMusic"))
        app_.menu_music_volume = volume();
    else if (name == QStringLiteral("gameMusic"))
        app_.game_music_volume = volume();
    else
        return;

    app_settings_changed(&app_);
    updateAudio();
    emit settingsChanged();
    emit clockChanged();
}

void GameController::saveSettings()
{
    if (app_.settings_dirty)
        app_save_settings(&app_);
    emit settingsChanged();
}

void GameController::updateAudio()
{
    audio_set_sfx_volume(app_.sfx_volume);
    audio_set_menu_music_volume(app_.menu_music_volume);
    audio_set_game_music_volume(app_.game_music_volume);
    audio_set_enabled(app_.sound_enabled);
    audio_set_game_music_active(active());
    audio_set_menu_music_active(!active());
}

void GameController::syncLan()
{
    if (lan_.phase() == lan::Session::Idle) {
        if (!lanActive_) return;
        lanActive_ = false;
        app_.screen = SCREEN_MENU;
        app_.has_selection = false;
        promotionTarget_ = -1;
        lanMatchId_.clear();
        updateAudio();
        emit boardChanged();
        emit libraryChanged();
        return;
    }
    if (lan_.match().id.isEmpty() || lan_.phase() < lan::Session::Synchronizing) return;

    const auto& match = lan_.match();
    const bool newMatch = lanMatchId_ != match.id;
    if (newMatch) {
        cancelAiMove();
        reviewCanceled_ = true;
        lanMatchId_ = match.id;
        lanMoves_.clear();
        lanHistory_.clear();
        lanHistoryPieces_.clear();
        position_set_start(&lanLastPosition_);
        captures_[SIDE_WHITE].clear();
        captures_[SIDE_BLACK].clear();
        app_.last_move_from = app_.last_move_to = -1;
        app_.has_selection = false;
        promotionTarget_ = -1;
        animateLastMove_ = false;
        practice_ = false;
        ending_ = MatchEnding::None;
        timeline_.clear();
        cursor_ = 0;
    }
    const bool newMove = match.moves.size() == lanMoves_.size() + 1 && !newMatch;
    if (newMove || match.moves.size() != lanMoves_.size()) {
        for (auto index = lanMoves_.size(); index < match.moves.size(); ++index) {
            const auto code = match.moves.at(index);
            Move move;
            if (!game_record::legalMove(lanLastPosition_, code, move)) break;
            const auto mover = lanLastPosition_.side_to_move;
            int capturedSquare = move.to;
            if (move.flags & MOVE_FLAG_EN_PASSANT) capturedSquare += mover == SIDE_WHITE ? -8 : 8;
            Side capturedSide;
            PieceType capturedPiece;
            if ((move.flags & MOVE_FLAG_CAPTURE)
                && position_piece_at(&lanLastPosition_, capturedSquare, &capturedSide, &capturedPiece))
                captures_[mover].append(pieceCode(capturedSide, capturedPiece));

            lanHistoryPieces_.append(notation::pieceAt(lanLastPosition_, move.from));
            lanHistory_.append(notation::san(lanLastPosition_, move));
            lanMoves_.append(code);
            engine_apply_move(&lanLastPosition_, move);
            app_.last_move_from = move.from;
            app_.last_move_to = move.to;
            position_piece_at(&lanLastPosition_, move.to, &app_.move_anim_side, &app_.move_anim_piece);
            if (newMove && lan_.phase() == lan::Session::Running) {
                audio_play(app_move_sound(move.flags));
                if (!match.result.isEmpty()) audio_play(AUDIO_SFX_GAME_OVER);
                else if (engine_in_check(&lanLastPosition_, lanLastPosition_.side_to_move)) audio_play(AUDIO_SFX_CHECK);
            }
        }
        app_.has_selection = false;
        app_.selected_square = -1;
        promotionTarget_ = -1;
        animateLastMove_ = newMove && lan_.phase() == lan::Session::Running;
    }
    if (lan_.phase() != lan::Session::Running) {
        app_.has_selection = false;
        promotionTarget_ = -1;
        animateLastMove_ = false;
    }

    lanActive_ = true;
    app_.screen = SCREEN_PLAY;
    app_.mode = MODE_LOCAL;
    app_.human_side = lan_.seat();
    app_.position = match.board.position;
    app_.legal_moves = match.board.legal_moves;
    app_.position_history_count = match.board.position_history_count;
    std::copy_n(match.board.position_history, app_.position_history_count, app_.position_history);
    app_.game_over = !match.result.isEmpty();
    app_.draw_reason = match.board.draw_reason;
    app_.timeout_game_over = match.reason == QStringLiteral("timeout");
    app_.timeout_loser = match.board.position.side_to_move;
    if (app_.timeout_game_over && match.result == QStringLiteral("1/2-1/2")) app_.draw_reason = DRAW_TIMEOUT;
    if (match.reason == QStringLiteral("claim")) app_.draw_reason = DRAW_REPETITION;
    if (match.reason == QStringLiteral("agreement")) ending_ = MatchEnding::Agreement;
    if (match.reason == QStringLiteral("resign")) {
        ending_ = MatchEnding::Resignation;
        resigningSide_ = match.result == QStringLiteral("1-0") ? SIDE_BLACK : SIDE_WHITE;
    }
    if (newMatch) updateAudio();
    emit boardChanged();
    if (finished()) emit libraryChanged();
}
