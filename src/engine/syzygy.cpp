#include "syzygy.hpp"

#ifdef CHESS_ENGINE_ENABLE_SYZYGY
#include <tbprobe.h>
#include <atomic>
#include <mutex>

namespace {
std::mutex table_mutex;
std::atomic_bool has_tables{false};
}

namespace syzygy {
bool configure(const char* directory)
{
    const std::lock_guard<std::mutex> lock(table_mutex);
    const bool loaded = tb_init(directory);
    has_tables.store(loaded && TB_LARGEST != 0, std::memory_order_relaxed);
    return loaded && (!*directory || has_tables.load(std::memory_order_relaxed));
}

bool root_move(const Position& position, const MoveList& legal, SearchResult& result)
{
    if (!has_tables.load(std::memory_order_relaxed) || position.castling_rights) return false;
    const auto combined = [&](PieceType piece) {
        return position.pieces[SIDE_WHITE][piece] | position.pieces[SIDE_BLACK][piece];
    };
    unsigned pieces = 0;
    for (auto mask = position.all_occupied; mask; mask &= mask - 1) ++pieces;

    const std::lock_guard<std::mutex> lock(table_mutex);
    if (pieces > TB_LARGEST) return false;
    const auto probe = tb_probe_root(position.occupied[SIDE_WHITE], position.occupied[SIDE_BLACK],
        combined(PIECE_KING), combined(PIECE_QUEEN), combined(PIECE_ROOK), combined(PIECE_BISHOP),
        combined(PIECE_KNIGHT), combined(PIECE_PAWN), position.halfmove_clock, position.castling_rights,
        position.en_passant_square < 0 ? 0 : position.en_passant_square,
        position.side_to_move == SIDE_WHITE, nullptr);
    if (probe == TB_RESULT_FAILED || probe == TB_RESULT_CHECKMATE || probe == TB_RESULT_STALEMATE) return false;

    const PieceType promotion[] = {PIECE_NONE, PIECE_QUEEN, PIECE_ROOK, PIECE_BISHOP, PIECE_KNIGHT};
    const auto promote = TB_GET_PROMOTES(probe);
    if (promote >= sizeof(promotion) / sizeof(*promotion)) return false;
    for (int i = 0; i < legal.count; ++i) {
        const auto move = legal.moves[i];
        if (move.from != TB_GET_FROM(probe) || move.to != TB_GET_TO(probe) ||
            move.promotion != promotion[promote]) continue;
        const auto wdl = TB_GET_WDL(probe);
        result.best_move = move;
        result.score = wdl == TB_WIN ? 10000 : wdl == TB_LOSS ? -10000 : 0;
        return true;
    }
    return false;
}
}
#else
namespace syzygy {
bool configure(const char*) { return false; }
bool root_move(const Position&, const MoveList&, SearchResult&) { return false; }
}
#endif
