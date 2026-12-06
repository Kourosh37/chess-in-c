#include "engine.h"
#include "position_state.hpp"

#include <array>

#include <string.h>
#ifdef _MSC_VER
#include <intrin.h>
#endif

/* Castling rights bit layout (KQkq). */
#define CASTLE_WHITE_KING  0x01
#define CASTLE_WHITE_QUEEN 0x02
#define CASTLE_BLACK_KING  0x04
#define CASTLE_BLACK_QUEEN 0x08

/* Returns a single-bit bitboard for one square index. */
static Bitboard bb_square(int square) {
    return 1ULL << square;
}

/* Returns index of least-significant one bit from a non-zero bitboard. */
static int bit_scan_forward(Bitboard bb) {
#if defined(__GNUC__) || defined(__clang__)
    return (int)__builtin_ctzll((unsigned long long)bb);
#elif defined(_MSC_VER) && defined(_M_X64)
    unsigned long index = 0UL;
    _BitScanForward64(&index, (unsigned __int64)bb);
    return (int)index;
#else
    int index = 0;
    while ((bb & 1ULL) == 0ULL) {
        bb >>= 1U;
        index++;
    }
    return index;
#endif
}

/* Pops and returns least-significant set bit index from a non-zero bitboard. */
static int pop_lsb(Bitboard* bb) {
    int index = bit_scan_forward(*bb);
    *bb &= (*bb - 1ULL);
    return index;
}

/* Move equality for external move validation (promotion-sensitive). */
static bool move_same_for_validation(Move a, Move b) {
    if (a.from != b.from || a.to != b.to) {
        return false;
    }

    if ((b.flags & MOVE_FLAG_PROMOTION) != 0U) {
        return a.promotion == b.promotion;
    }

    return true;
}

/* Appends move if list capacity allows it. */
static void add_move(MoveList* list, uint8_t from, uint8_t to, uint8_t flags, uint8_t promotion) {
    if (list->count >= MAX_MOVES) {
        return;
    }

    list->moves[list->count].from = from;
    list->moves[list->count].to = to;
    list->moves[list->count].flags = flags;
    list->moves[list->count].promotion = promotion;
    list->moves[list->count].score = 0;
    list->count++;
}

/* Generates four promotion variants for one pawn destination. */
static void add_promotion_moves(MoveList* list, uint8_t from, uint8_t to, uint8_t base_flags) {
    add_move(list, from, to, (uint8_t)(base_flags | MOVE_FLAG_PROMOTION), PIECE_QUEEN);
    add_move(list, from, to, (uint8_t)(base_flags | MOVE_FLAG_PROMOTION), PIECE_ROOK);
    add_move(list, from, to, (uint8_t)(base_flags | MOVE_FLAG_PROMOTION), PIECE_BISHOP);
    add_move(list, from, to, (uint8_t)(base_flags | MOVE_FLAG_PROMOTION), PIECE_KNIGHT);
}

/* Generates all pseudo-legal pawn moves for one side. */
static void generate_pawn_moves(const Position* pos, Side us, MoveList* list, bool tactical) {
    Side them = (us == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    Bitboard pawns = pos->pieces[us][PIECE_PAWN];

    while (pawns != 0ULL) {
        int from = pop_lsb(&pawns);
        int file = from & 7;
        int rank = from >> 3;

        {
            int forward = (us == SIDE_WHITE) ? (from + 8) : (from - 8);
            if (forward >= 0 && forward < BOARD_SQUARES && ((pos->all_occupied & bb_square(forward)) == 0ULL)) {
                int promote_rank = (us == SIDE_WHITE) ? 7 : 0;

                if ((forward >> 3) == promote_rank) {
                    add_promotion_moves(list, (uint8_t)from, (uint8_t)forward, MOVE_FLAG_NONE);
                } else if (!tactical) {
                    add_move(list, (uint8_t)from, (uint8_t)forward, MOVE_FLAG_NONE, PIECE_NONE);

                    {
                        int start_rank = (us == SIDE_WHITE) ? 1 : 6;
                        int double_forward = (us == SIDE_WHITE) ? (from + 16) : (from - 16);
                        if (rank == start_rank && ((pos->all_occupied & bb_square(double_forward)) == 0ULL)) {
                            add_move(list, (uint8_t)from, (uint8_t)double_forward, MOVE_FLAG_DOUBLE_PAWN, PIECE_NONE);
                        }
                    }
                }
            }
        }

        {
            int cap_left = (us == SIDE_WHITE) ? (from + 7) : (from - 9);
            if (file > 0 && cap_left >= 0 && cap_left < BOARD_SQUARES) {
                bool is_capture = (pos->occupied[them] & bb_square(cap_left)) != 0ULL;
                bool is_ep = cap_left == pos->en_passant_square;
                if (is_capture || is_ep) {
                    uint8_t flags = MOVE_FLAG_CAPTURE;
                    if (is_ep) {
                        flags = (uint8_t)(flags | MOVE_FLAG_EN_PASSANT);
                    }

                    if ((cap_left >> 3) == ((us == SIDE_WHITE) ? 7 : 0)) {
                        add_promotion_moves(list, (uint8_t)from, (uint8_t)cap_left, flags);
                    } else {
                        add_move(list, (uint8_t)from, (uint8_t)cap_left, flags, PIECE_NONE);
                    }
                }
            }
        }

        {
            int cap_right = (us == SIDE_WHITE) ? (from + 9) : (from - 7);
            if (file < 7 && cap_right >= 0 && cap_right < BOARD_SQUARES) {
                bool is_capture = (pos->occupied[them] & bb_square(cap_right)) != 0ULL;
                bool is_ep = cap_right == pos->en_passant_square;
                if (is_capture || is_ep) {
                    uint8_t flags = MOVE_FLAG_CAPTURE;
                    if (is_ep) {
                        flags = (uint8_t)(flags | MOVE_FLAG_EN_PASSANT);
                    }

                    if ((cap_right >> 3) == ((us == SIDE_WHITE) ? 7 : 0)) {
                        add_promotion_moves(list, (uint8_t)from, (uint8_t)cap_right, flags);
                    } else {
                        add_move(list, (uint8_t)from, (uint8_t)cap_right, flags, PIECE_NONE);
                    }
                }
            }
        }
    }
}

/* Generates all pseudo-legal knight moves for one side. */
static void generate_knight_moves(const Position* pos, Side us, MoveList* list, bool tactical) {
    Side them = (us == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    Bitboard knights = pos->pieces[us][PIECE_KNIGHT];

    while (knights != 0ULL) {
        int from = pop_lsb(&knights);
        Bitboard attacks = engine_get_knight_attacks(from) &
            (tactical ? pos->occupied[them] : ~pos->occupied[us]);

        while (attacks != 0ULL) {
            int to = pop_lsb(&attacks);
            const auto flags = static_cast<uint8_t>(
                (pos->occupied[them] & bb_square(to)) ? MOVE_FLAG_CAPTURE : MOVE_FLAG_NONE);
            add_move(list, (uint8_t)from, (uint8_t)to, flags, PIECE_NONE);
        }
    }
}

/* Generates pseudo-legal sliding moves for bishops/rooks/queens. */
static void generate_slider_moves(const Position* pos, Side us, PieceType piece, MoveList* list, bool tactical) {
    Side them = (us == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    Bitboard sliders = pos->pieces[us][piece];

    while (sliders != 0ULL) {
        int from = pop_lsb(&sliders);
        Bitboard attacks = 0ULL;

        if (piece == PIECE_BISHOP) {
            attacks = engine_get_bishop_attacks(from, pos->all_occupied);
        } else if (piece == PIECE_ROOK) {
            attacks = engine_get_rook_attacks(from, pos->all_occupied);
        } else if (piece == PIECE_QUEEN) {
            attacks = engine_get_bishop_attacks(from, pos->all_occupied) |
                      engine_get_rook_attacks(from, pos->all_occupied);
        }

        attacks &= tactical ? pos->occupied[them] : ~pos->occupied[us];

        while (attacks != 0ULL) {
            int to = pop_lsb(&attacks);
            const auto flags = static_cast<uint8_t>(
                (pos->occupied[them] & bb_square(to)) ? MOVE_FLAG_CAPTURE : MOVE_FLAG_NONE);
            add_move(list, (uint8_t)from, (uint8_t)to, flags, PIECE_NONE);
        }
    }
}

/* Generates pseudo-legal king moves, including castling checks. */
static void generate_king_moves(const Position* pos, Side us, MoveList* list, bool tactical) {
    Side them = (us == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    Bitboard king = pos->pieces[us][PIECE_KING];
    int from = 0;

    if (king == 0ULL) {
        return;
    }

    from = bit_scan_forward(king);

    {
        Bitboard attacks = engine_get_king_attacks(from) &
            (tactical ? pos->occupied[them] : ~pos->occupied[us]);
        while (attacks != 0ULL) {
            int to = pop_lsb(&attacks);
            const auto flags = static_cast<uint8_t>(
                (pos->occupied[them] & bb_square(to)) ? MOVE_FLAG_CAPTURE : MOVE_FLAG_NONE);
            add_move(list, (uint8_t)from, (uint8_t)to, flags, PIECE_NONE);
        }
    }

    if (tactical) return;

    if (us == SIDE_WHITE) {
        if (from == 4 && (pos->castling_rights & CASTLE_WHITE_KING) != 0U) {
            bool rook_present = (pos->pieces[SIDE_WHITE][PIECE_ROOK] & bb_square(7)) != 0ULL;
            bool empty = ((pos->all_occupied & (bb_square(5) | bb_square(6))) == 0ULL);
            bool safe = !engine_is_square_attacked(pos, 4, them) &&
                        !engine_is_square_attacked(pos, 5, them) &&
                        !engine_is_square_attacked(pos, 6, them);
            if (rook_present && empty && safe) {
                add_move(list, 4, 6, MOVE_FLAG_KING_CASTLE, PIECE_NONE);
            }
        }

        if (from == 4 && (pos->castling_rights & CASTLE_WHITE_QUEEN) != 0U) {
            bool rook_present = (pos->pieces[SIDE_WHITE][PIECE_ROOK] & bb_square(0)) != 0ULL;
            bool empty = ((pos->all_occupied & (bb_square(1) | bb_square(2) | bb_square(3))) == 0ULL);
            bool safe = !engine_is_square_attacked(pos, 4, them) &&
                        !engine_is_square_attacked(pos, 3, them) &&
                        !engine_is_square_attacked(pos, 2, them);
            if (rook_present && empty && safe) {
                add_move(list, 4, 2, MOVE_FLAG_QUEEN_CASTLE, PIECE_NONE);
            }
        }
    } else {
        if (from == 60 && (pos->castling_rights & CASTLE_BLACK_KING) != 0U) {
            bool rook_present = (pos->pieces[SIDE_BLACK][PIECE_ROOK] & bb_square(63)) != 0ULL;
            bool empty = ((pos->all_occupied & (bb_square(61) | bb_square(62))) == 0ULL);
            bool safe = !engine_is_square_attacked(pos, 60, them) &&
                        !engine_is_square_attacked(pos, 61, them) &&
                        !engine_is_square_attacked(pos, 62, them);
            if (rook_present && empty && safe) {
                add_move(list, 60, 62, MOVE_FLAG_KING_CASTLE, PIECE_NONE);
            }
        }

        if (from == 60 && (pos->castling_rights & CASTLE_BLACK_QUEEN) != 0U) {
            bool rook_present = (pos->pieces[SIDE_BLACK][PIECE_ROOK] & bb_square(56)) != 0ULL;
            bool empty = ((pos->all_occupied & (bb_square(57) | bb_square(58) | bb_square(59))) == 0ULL);
            bool safe = !engine_is_square_attacked(pos, 60, them) &&
                        !engine_is_square_attacked(pos, 59, them) &&
                        !engine_is_square_attacked(pos, 58, them);
            if (rook_present && empty && safe) {
                add_move(list, 60, 58, MOVE_FLAG_QUEEN_CASTLE, PIECE_NONE);
            }
        }
    }
}

/* Generates pseudo-legal move list before king-safety filtering. */
static void generate_pseudo_legal_moves(const Position* pos, MoveList* list, bool tactical) {
    Side us = pos->side_to_move;

    list->count = 0;
    generate_pawn_moves(pos, us, list, tactical);
    generate_knight_moves(pos, us, list, tactical);
    generate_slider_moves(pos, us, PIECE_BISHOP, list, tactical);
    generate_slider_moves(pos, us, PIECE_ROOK, list, tactical);
    generate_slider_moves(pos, us, PIECE_QUEEN, list, tactical);
    generate_king_moves(pos, us, list, tactical);
}

static constexpr auto castle_rights_by_square = [] {
    std::array<uint8_t, BOARD_SQUARES> keep{};
    for (auto& mask : keep) mask = 15;
    keep[0] &= ~CASTLE_WHITE_QUEEN;
    keep[4] &= ~(CASTLE_WHITE_KING | CASTLE_WHITE_QUEEN);
    keep[7] &= ~CASTLE_WHITE_KING;
    keep[56] &= ~CASTLE_BLACK_QUEEN;
    keep[60] &= ~(CASTLE_BLACK_KING | CASTLE_BLACK_QUEEN);
    keep[63] &= ~CASTLE_BLACK_KING;
    return keep;
}();

/* Applies move without legality re-check (used by search and legal filtering). */
static bool apply_move_internal(Position* pos, Move move, bool update_key = true) {
    Side us = pos->side_to_move;
    Side them = (us == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    Side found_side;
    PieceType moved_piece;
    bool is_castle = false;
    bool is_capture = false;
    int castle_rook_from = -1;
    int castle_rook_to = -1;
    int castle_king_mid = -1;

    if (move.from >= BOARD_SQUARES || move.to >= BOARD_SQUARES || move.from == move.to ||
        ((pos->occupied[us] | pos->pieces[them][PIECE_KING]) & bb_square(move.to))) {
        return false;
    }

    if (!position_piece_at(pos, move.from, &found_side, &moved_piece) || found_side != us) {
        return false;
    }

    is_castle = ((move.flags & MOVE_FLAG_KING_CASTLE) != 0U) ||
                ((move.flags & MOVE_FLAG_QUEEN_CASTLE) != 0U);

    if (is_castle) {
        bool king_side = (move.flags & MOVE_FLAG_KING_CASTLE) != 0U;

        if ((move.flags & MOVE_FLAG_KING_CASTLE) != 0U &&
            (move.flags & MOVE_FLAG_QUEEN_CASTLE) != 0U) {
            return false;
        }
        if (moved_piece != PIECE_KING) {
            return false;
        }
        if ((move.flags & (MOVE_FLAG_CAPTURE | MOVE_FLAG_EN_PASSANT | MOVE_FLAG_PROMOTION)) != 0U) {
            return false;
        }

        if (us == SIDE_WHITE) {
            if (king_side) {
                if (move.from != 4 || move.to != 6 || (pos->castling_rights & CASTLE_WHITE_KING) == 0U) {
                    return false;
                }
                castle_rook_from = 7;
                castle_rook_to = 5;
                castle_king_mid = 5;
                if ((pos->all_occupied & (bb_square(5) | bb_square(6))) != 0ULL) {
                    return false;
                }
            } else {
                if (move.from != 4 || move.to != 2 || (pos->castling_rights & CASTLE_WHITE_QUEEN) == 0U) {
                    return false;
                }
                castle_rook_from = 0;
                castle_rook_to = 3;
                castle_king_mid = 3;
                if ((pos->all_occupied & (bb_square(1) | bb_square(2) | bb_square(3))) != 0ULL) {
                    return false;
                }
            }
        } else {
            if (king_side) {
                if (move.from != 60 || move.to != 62 || (pos->castling_rights & CASTLE_BLACK_KING) == 0U) {
                    return false;
                }
                castle_rook_from = 63;
                castle_rook_to = 61;
                castle_king_mid = 61;
                if ((pos->all_occupied & (bb_square(61) | bb_square(62))) != 0ULL) {
                    return false;
                }
            } else {
                if (move.from != 60 || move.to != 58 || (pos->castling_rights & CASTLE_BLACK_QUEEN) == 0U) {
                    return false;
                }
                castle_rook_from = 56;
                castle_rook_to = 59;
                castle_king_mid = 59;
                if ((pos->all_occupied & (bb_square(57) | bb_square(58) | bb_square(59))) != 0ULL) {
                    return false;
                }
            }
        }

        if ((pos->pieces[us][PIECE_ROOK] & bb_square(castle_rook_from)) == 0ULL) {
            return false;
        }
        if ((pos->all_occupied & bb_square(castle_rook_to)) != 0ULL) {
            return false;
        }
        if (engine_is_square_attacked(pos, move.from, them) ||
            engine_is_square_attacked(pos, castle_king_mid, them) ||
            engine_is_square_attacked(pos, move.to, them)) {
            return false;
        }
    }

    uint64_t key = update_key ? pos->zobrist_key ^ position_state::state_key(*pos) : 0;
    auto toggle_key = [&](Side side, PieceType piece, int square, int delta) {
        if (!update_key) return;
        const auto hash_delta = position_state::piece_key(side, piece, square);
        key ^= hash_delta;
        if (piece == PIECE_PAWN) pos->pawn_key ^= hash_delta;
        position_state::update_evaluation(*pos, side, piece, square, delta);
    };

    if (!is_castle && (move.flags & MOVE_FLAG_EN_PASSANT) != 0U) {
        int cap_square = (us == SIDE_WHITE) ? (move.to - 8) : (move.to + 8);
        if (moved_piece != PIECE_PAWN || move.to != pos->en_passant_square ||
            cap_square < 0 || cap_square >= BOARD_SQUARES ||
            !(pos->pieces[them][PIECE_PAWN] & bb_square(cap_square)) ||
            (pos->all_occupied & bb_square(move.to))) return false;

        toggle_key(them, PIECE_PAWN, cap_square, -1);
        position_state::remove(*pos, them, PIECE_PAWN, cap_square);
        is_capture = true;
    } else if (!is_castle) {
        Side cap_side;
        PieceType cap_piece;

        if (position_piece_at(pos, move.to, &cap_side, &cap_piece) && cap_side == them) {
            toggle_key(them, cap_piece, move.to, -1);
            position_state::remove(*pos, them, cap_piece, move.to);
            is_capture = true;
        }
    }

    toggle_key(us, moved_piece, move.from, -1);
    position_state::remove(*pos, us, moved_piece, move.from);

    {
        PieceType placed_piece = moved_piece;

        if ((move.flags & MOVE_FLAG_PROMOTION) != 0U && moved_piece == PIECE_PAWN) {
            if (move.promotion >= PIECE_KNIGHT && move.promotion <= PIECE_QUEEN) {
                placed_piece = (PieceType)move.promotion;
            } else {
                placed_piece = PIECE_QUEEN;
            }
        }

        toggle_key(us, placed_piece, move.to, 1);
        position_state::put(*pos, us, placed_piece, move.to);
    }

    if (is_castle) {
        toggle_key(us, PIECE_ROOK, castle_rook_from, -1);
        toggle_key(us, PIECE_ROOK, castle_rook_to, 1);
        position_state::remove(*pos, us, PIECE_ROOK, castle_rook_from);
        position_state::put(*pos, us, PIECE_ROOK, castle_rook_to);
    }

    pos->castling_rights &= castle_rights_by_square[move.from] & castle_rights_by_square[move.to];

    if ((move.flags & MOVE_FLAG_DOUBLE_PAWN) != 0U && moved_piece == PIECE_PAWN) {
        pos->en_passant_square = (int8_t)((us == SIDE_WHITE) ? (move.to - 8) : (move.to + 8));
    } else {
        pos->en_passant_square = -1;
    }

    if (moved_piece == PIECE_PAWN || is_capture) {
        pos->halfmove_clock = 0;
    } else if (pos->halfmove_clock < UINT16_MAX) {
        pos->halfmove_clock++;
    }

    if (us == SIDE_BLACK && pos->fullmove_number < UINT16_MAX) {
        pos->fullmove_number++;
    }

    pos->side_to_move = them;
    if (update_key) pos->zobrist_key = key ^ position_state::state_key(*pos);

    return true;
}

bool position_state::make(Position& position, Move move, Undo& undo) {
    if (move.from >= BOARD_SQUARES || move.to >= BOARD_SQUARES) return false;
    const auto captured = move.flags & MOVE_FLAG_EN_PASSANT
        ? encode(position.side_to_move == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE, PIECE_PAWN)
        : position.squares[move.to];
    undo = {position.zobrist_key, position.pawn_key, position.evaluation_mg, position.evaluation_eg,
            position.phase, position.halfmove_clock,
            position.fullmove_number, position.castling_rights, position.en_passant_square, captured};
    return apply_move_internal(&position, move);
}

void position_state::unmake(Position& position, Move move, const Undo& undo) {
    const auto opponent = position.side_to_move;
    const Side side = opponent == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const int direction = side == SIDE_WHITE ? 8 : -8;
    const bool castle = move.flags & (MOVE_FLAG_KING_CASTLE | MOVE_FLAG_QUEEN_CASTLE);
    const auto placed = static_cast<PieceType>((position.squares[move.to] & 7) - 1);
    remove(position, side, placed, move.to);
    put(position, side, move.flags & MOVE_FLAG_PROMOTION ? PIECE_PAWN : placed, move.from);
    if (castle) {
        const bool king_side = move.flags & MOVE_FLAG_KING_CASTLE;
        const int rook_to = move.from + (king_side ? 1 : -1);
        remove(position, side, PIECE_ROOK, rook_to);
        put(position, side, PIECE_ROOK, move.from + (king_side ? 3 : -4));
    }
    if (undo.captured) {
        const int square = move.flags & MOVE_FLAG_EN_PASSANT ? move.to - direction : move.to;
        put(position, opponent, static_cast<PieceType>((undo.captured & 7) - 1), square);
    }
    position.side_to_move = side;
    position.castling_rights = undo.castling;
    position.en_passant_square = undo.en_passant;
    position.halfmove_clock = undo.halfmove;
    position.fullmove_number = undo.fullmove;
    position.pawn_key = undo.pawn_key;
    position.evaluation_mg = undo.evaluation_mg;
    position.evaluation_eg = undo.evaluation_eg;
    position.phase = undo.phase;
    position.zobrist_key = undo.key;
}

// Build once without requiring compile-time evaluation of the full ray table.
static const auto between = [] {
    std::array<std::array<Bitboard, BOARD_SQUARES>, BOARD_SQUARES> result{};
    constexpr int steps[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    for (int origin = 0; origin < BOARD_SQUARES; ++origin) {
        for (const auto& step : steps) {
            Bitboard ray = 0;
            for (int file = (origin & 7) + step[0], rank = (origin >> 3) + step[1];
                 file >= 0 && file < 8 && rank >= 0 && rank < 8;
                 file += step[0], rank += step[1]) {
                const int target = rank * 8 + file;
                result[origin][target] = ray;
                ray |= UINT64_C(1) << target;
            }
        }
    }
    return result;
}();

static bool filter_legal_moves(const Position* pos, MoveList* list, bool tactical = false) {
    if (list) list->count = 0;
    const auto us = pos->side_to_move;
    const auto them = us == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const int king = engine_find_king_square(pos, us);
    if (king < 0) return false;
    const auto own = pos->occupied[us];
    const auto opponent = pos->occupied[them];
    const auto kings = pos->pieces[them][PIECE_KING];
    const auto queens = pos->pieces[them][PIECE_QUEEN];
    const auto checkers = engine_attackers_to(pos, king, pos->all_occupied, them);
    Bitboard evasions = ~UINT64_C(0);
    if (checkers) {
        evasions = 0;
        if (!(checkers & (checkers - 1))) evasions = checkers | between[king][bit_scan_forward(checkers)];
    }

    // See through our pieces to find hostile sliders. Only a sole piece between
    // the king and a slider is pinned.
    Bitboard pinners = (engine_get_rook_attacks(king, opponent) & (pos->pieces[them][PIECE_ROOK] | queens)) |
                       (engine_get_bishop_attacks(king, opponent) & (pos->pieces[them][PIECE_BISHOP] | queens));
    Bitboard pinned = 0;
    Bitboard pin_line[BOARD_SQUARES];
    while (pinners) {
        const int slider = pop_lsb(&pinners);
        const auto line = between[king][slider];
        const auto blockers = line & own;
        if (blockers && !(blockers & (blockers - 1))) {
            pinned |= blockers;
            pin_line[bit_scan_forward(blockers)] = line | bb_square(slider);
        }
    }

    MoveList pseudo;
    generate_pseudo_legal_moves(pos, &pseudo, tactical && !checkers);
    for (int i = 0; i < pseudo.count; ++i) {
        const auto move = pseudo.moves[i];
        const auto to = bb_square(move.to);
        if (kings & to) continue;
        if (move.flags & (MOVE_FLAG_EN_PASSANT | MOVE_FLAG_KING_CASTLE | MOVE_FLAG_QUEEN_CASTLE)) {
            auto next = *pos;
            if (!apply_move_internal(&next, move, false) || engine_in_check(&next, us)) continue;
        } else if (move.from == king) {
            const auto occupied = pos->all_occupied & ~(bb_square(king) | to);
            if (engine_attackers_to(pos, move.to, occupied, them)) continue;
        } else {
            if (!(evasions & to)) continue;
            if ((pinned & bb_square(move.from)) && !(pin_line[move.from] & to)) continue;
        }
        if (!list) return true;
        list->moves[list->count++] = move;
    }
    return list && list->count > 0;
}

void generate_legal_moves(const Position* pos, MoveList* list) {
    filter_legal_moves(pos, list);
}

void generate_tactical_moves(const Position* pos, MoveList* list) {
    filter_legal_moves(pos, list, true);
}

bool engine_has_legal_move(const Position* pos) {
    return filter_legal_moves(pos, nullptr);
}

/* Applies a move without generating legal list. */
bool engine_apply_move(Position* pos, Move move) {
    return apply_move_internal(pos, move);
}

/* Validates move against legal list and applies the canonical legal version. */
bool engine_make_move(Position* pos, Move move) {
    MoveList legal;

    generate_legal_moves(pos, &legal);
    for (int i = 0; i < legal.count; ++i) {
        if (move_same_for_validation(move, legal.moves[i])) {
            return apply_move_internal(pos, legal.moves[i]);
        }
    }

    return false;
}

/* True when side king square is currently attacked by opponent. */
bool engine_in_check(const Position* pos, Side side) {
    int king_square = engine_find_king_square(pos, side);
    if (king_square < 0) {
        return false;
    }

    return engine_is_square_attacked(pos, king_square, (side == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE);
}
