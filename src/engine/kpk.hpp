#pragma once

#include "engine.h"

namespace kpk {
constexpr int pawn_positions = 24;
constexpr int block_size = 2 * BOARD_SQUARES * BOARD_SQUARES;
constexpr char codes[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";

inline int index(int king, int defender, int pawn, int turn)
{
    if (pawn % 8 >= 4) {
        king ^= 7;
        defender ^= 7;
        pawn ^= 7;
    }
    const int block = (pawn / 8 - 1) * 4 + pawn % 8;
    return block * block_size + (turn * 64 + king) * 64 + defender;
}

inline bool winningPromotion(const Position& position, Side pawnSide)
{
    if (!(position.pieces[pawnSide][PIECE_QUEEN] | position.pieces[pawnSide][PIECE_ROOK]))
        return false;
    MoveList responses;
    generate_legal_moves(&position, &responses);
    if (!responses.count)
        return engine_in_check(&position, position.side_to_move);
    for (int i = 0; i < responses.count; ++i)
        if (responses.moves[i].flags & MOVE_FLAG_CAPTURE) return false;
    return true;
}

// Distance in plies to forcing a winning promotion or mate. Zero is a draw;
// -1 means the position is outside the table.
int distance(const Position& position, Side& pawnSide);
bool bestMove(const Position& position, const MoveList& moves, SearchResult& result);
}
