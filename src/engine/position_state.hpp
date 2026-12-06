#pragma once

#include "types.h"

#include <cassert>

namespace position_state {

uint64_t piece_key(Side side, PieceType piece, int square);
uint64_t state_key(const Position& position);
void make_null(Position& position);

struct Undo {
    uint64_t key;
    uint64_t pawn_key;
    uint16_t halfmove;
    uint16_t fullmove;
    uint8_t castling;
    int8_t en_passant;
    uint8_t captured;
};

bool make(Position& position, Move move, Undo& undo);
void unmake(Position& position, Move move, const Undo& undo);

inline uint8_t encode(Side side, PieceType piece)
{
    return static_cast<uint8_t>((side << 3) | (piece + 1));
}

inline void put(Position& position, Side side, PieceType piece, int square)
{
    assert(position.squares[square] == 0);
    const auto bit = UINT64_C(1) << square;
    position.pieces[side][piece] |= bit;
    position.occupied[side] |= bit;
    position.all_occupied |= bit;
    position.squares[square] = encode(side, piece);
}

inline void remove(Position& position, Side side, PieceType piece, int square)
{
    assert(position.squares[square] == encode(side, piece));
    const auto mask = ~(UINT64_C(1) << square);
    position.pieces[side][piece] &= mask;
    position.occupied[side] &= mask;
    position.all_occupied &= mask;
    position.squares[square] = 0;
}

}
