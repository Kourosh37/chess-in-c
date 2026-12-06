#include "study_controller.hpp"

#include <QtConcurrentRun>

#include <algorithm>

void StudyController::setAnalysisEnabled(bool enabled)
{
    if (analysisEnabled_ == enabled) return;
    analysisEnabled_ = enabled;
    restartAnalysis();
    emit changed();
}

void StudyController::restartAnalysis()
{
    analysisCanceled_ = true;
    analysisLines_.clear();
    suggestions_.clear();
    requestAnalysis();
}

void StudyController::requestAnalysis()
{
    if (!analysisEnabled_ || analysisBusy_ || editing_ || puzzleActive()) return;
    analysisBusy_ = true;
    analysisCanceled_ = false;
    const int oldest = std::max(0, ply_ - std::min<int>(REVERSIBLE_HISTORY_MAX - 1, position().halfmove_clock));
    std::vector<uint64_t> history;
    history.reserve(ply_ - oldest + 1);
    for (int ply = oldest; ply <= ply_; ++ply) history.push_back(positions_[ply].zobrist_key);
    analysis_.setFuture(QtConcurrent::run([this, before = position(), history = std::move(history)] {
        return engine_analyse(before, &analysisCanceled_, history.data(), static_cast<int>(history.size()));
    }));
}

void StudyController::playSuggestion(int index)
{
    if (index >= 0 && index < static_cast<int>(suggestions_.size()) && !suggestions_[index].moves.empty())
        play(suggestions_[index].moves.front());
}

void StudyController::editPosition()
{
    draft_ = position();
    setupPiece_ = 0;
    editing_ = true;
    setAnalysisEnabled(false);
    setMessage({});
}

void StudyController::clearSetup()
{
    if (!editing_) return;
    position_set_empty(&draft_);
    setMessage({});
}

void StudyController::setSetupPiece(int piece)
{
    if (piece >= -1 && piece < 12)
        setupPiece_ = piece;
}

void StudyController::setSetupSide(bool black)
{
    if (!editing_) return;
    draft_.side_to_move = black ? SIDE_BLACK : SIDE_WHITE;
    draft_.en_passant_square = -1;
    emit changed();
}

void StudyController::setSetupCastling(int index, bool enabled)
{
    if (!editing_ || index < 0 || index > 3) return;
    const auto flag = static_cast<uint8_t>(1U << index);
    if (enabled) draft_.castling_rights |= flag;
    else draft_.castling_rights &= ~flag;
    emit changed();
}

void StudyController::editSquare(int square)
{
    const auto bit = UINT64_C(1) << square;
    for (auto& side : draft_.pieces)
        for (auto& piece : side)
            piece &= ~bit;
    if (setupPiece_ >= 0) {
        auto& piece = draft_.pieces[setupPiece_ / 6][setupPiece_ % 6];
        if (setupPiece_ % 6 == PIECE_KING) piece = 0;
        piece |= bit;
    }
    draft_.en_passant_square = -1;
    draft_.halfmove_clock = 0;
    position_refresh_occupancy(&draft_);
    setMessage({});
}

void StudyController::cancelSetup()
{
    editing_ = false;
    setMessage({});
}

bool StudyController::applySetup()
{
    return editing_ && loadFen(notation::fen(draft_));
}
