#include "kpk.hpp"

namespace kpk {
namespace {
constexpr const char* table[] = {
#include "kpk_table.inc"
};
static_assert(sizeof(table) / sizeof(*table) == pawn_positions);

int decode(char code)
{
    if (code >= '0' && code <= '9') return code - '0';
    if (code >= 'A' && code <= 'Z') return 10 + code - 'A';
    if (code >= 'a' && code <= 'z') return 36 + code - 'a';
    return code == '+' ? 62 : 63;
}
}

int distance(const Position& position, Side& pawnSide)
{
    auto pawns = position.pieces[SIDE_WHITE][PIECE_PAWN] | position.pieces[SIDE_BLACK][PIECE_PAWN];
    const auto kings = position.pieces[SIDE_WHITE][PIECE_KING] | position.pieces[SIDE_BLACK][PIECE_KING];
    if (!pawns || (pawns & (pawns - 1)) || position.all_occupied != (pawns | kings)) return -1;
    pawnSide = position.pieces[SIDE_WHITE][PIECE_PAWN] ? SIDE_WHITE : SIDE_BLACK;
    const Side other = pawnSide == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const int flip = pawnSide == SIDE_WHITE ? 0 : 56;
    int square = 0;
    while ((pawns & 1) == 0) {
        ++square;
        pawns >>= 1;
    }
    const int pawn = square ^ flip;
    const int king = engine_find_king_square(&position, pawnSide);
    const int defender = engine_find_king_square(&position, other);
    if (pawn < 8 || pawn >= 56 || king < 0 || defender < 0) return -1;
    const int cell = index(king ^ flip, defender ^ flip, pawn, position.side_to_move == pawnSide ? 0 : 1);
    return decode(table[cell / block_size][cell % block_size]);
}

bool bestMove(const Position& position, const MoveList& moves, SearchResult& result)
{
    Side pawnSide;
    const int root = distance(position, pawnSide);
    // Let rule-aware search handle positions whose 50-move limit is close enough
    // to affect the table's winning line.
    if (root < 0 || (root > 0 && position.halfmove_clock + root >= 100)) return false;

    const bool attacking = position.side_to_move == pawnSide;
    int best = -1000;
    for (int i = 0; i < moves.count; ++i) {
        Position after = position;
        const Move move = moves.moves[i];
        if (!engine_apply_move(&after, move)) continue;
        Side pawnAfter;
        int plies = distance(after, pawnAfter);
        if (plies < 0) plies = winningPromotion(after, pawnSide) ? 1 : 0;
        const int rank = !plies ? 0 : attacking ? 128 - plies : plies - 128;
        if (rank > best) {
            best = rank;
            result.best_move = move;
        }
    }
    if (best == -1000) return false;
    result.score = root == 0 ? 0 : (attacking ? 1 : -1) * (10000 - root);
    return true;
}
}
