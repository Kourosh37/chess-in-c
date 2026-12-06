#pragma once

#include <cstdint>

namespace sliding {

inline constexpr int directions[2][4][2] = {
    {{1, 0}, {-1, 0}, {0, 1}, {0, -1}},
    {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}},
};

inline bool on_board(int file, int rank)
{
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

inline uint64_t rays(int square, uint64_t blockers, int bishop, bool inner_only = false)
{
    uint64_t attacks = 0;
    for (const auto& direction : directions[bishop]) {
        for (int file = square % 8 + direction[0], rank = square / 8 + direction[1];
             on_board(file, rank); file += direction[0], rank += direction[1]) {
            if (inner_only && !on_board(file + direction[0], rank + direction[1])) break;
            const auto bit = UINT64_C(1) << (rank * 8 + file);
            attacks |= bit;
            if (blockers & bit) break;
        }
    }
    return attacks;
}

}
