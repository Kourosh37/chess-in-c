#include "engine.h"
#include "position_state.hpp"
#include "sliding_attacks.hpp"

#include <ctype.h>
#include <string.h>
#include <mutex>
#ifdef _MSC_VER
#include <intrin.h>
#endif

#if defined(CHESS_ENGINE_USE_BMI2) && (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
#include <immintrin.h>
#define CHESS_HAS_PEXT_BACKEND 1
#endif

/* File masks used for pawn attack shifts to avoid board wrap-around. */
#define NOT_FILE_A 0xFEFEFEFEFEFEFEFEULL
#define NOT_FILE_H 0x7F7F7F7F7F7F7F7FULL

namespace {
#include "slider_magics.inc"

struct Slider {
    uint64_t mask;
    uint64_t magic;
    unsigned offset;
    int shift;
};

Slider g_sliders[2][BOARD_SQUARES];
constexpr unsigned slider_table_size = 102400 + 5248;
Bitboard g_slider_attacks[slider_table_size];

#ifdef CHESS_HAS_PEXT_BACKEND
bool g_use_pext = false;

__attribute__((target("bmi2"))) unsigned extract_index(uint64_t occupancy, uint64_t mask)
{
    return static_cast<unsigned>(_pext_u64(occupancy, mask));
}
#endif

unsigned slider_index(const Slider& slider, uint64_t occupancy)
{
#ifdef CHESS_HAS_PEXT_BACKEND
    if (g_use_pext) return slider.offset + extract_index(occupancy, slider.mask);
#endif
    return slider.offset + static_cast<unsigned>(((occupancy & slider.mask) * slider.magic) >> slider.shift);
}

Bitboard slider_attacks(int square, uint64_t occupancy, int bishop)
{
    return g_slider_attacks[slider_index(g_sliders[bishop][square], occupancy)];
}
}

/* Precomputed attack tables. */
static Bitboard g_knight_attacks[BOARD_SQUARES];
static Bitboard g_king_attacks[BOARD_SQUARES];
static Bitboard g_pawn_attacks[2][BOARD_SQUARES];

/* Zobrist hash random tables. */
static uint64_t g_zobrist_piece[2][6][BOARD_SQUARES];
static uint64_t g_zobrist_castling[16];
static uint64_t g_zobrist_ep_file[8];
static uint64_t g_zobrist_side;

static std::once_flag g_engine_init;
static uint64_t g_rng_state = 0xA5A5A5A5D3C1F27BULL;

/* Returns a single-bit bitboard for one square index. */
static Bitboard bb_square(int square) {
    return 1ULL << square;
}

/* Fast popcount helper (with portable fallback). */
static int bit_count(Bitboard bb) {
#if defined(__GNUC__) || defined(__clang__)
    return (int)__builtin_popcountll((unsigned long long)bb);
#elif defined(_MSC_VER) && defined(_M_X64)
    return (int)__popcnt64((unsigned __int64)bb);
#else
    int count = 0;
    while (bb != 0ULL) {
        bb &= (bb - 1ULL);
        count++;
    }
    return count;
#endif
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

/* Xorshift-based pseudo-random generator for zobrist initialization. */
static uint64_t rng_next_u64(void) {
    uint64_t x = g_rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng_state = x;
    return x * 2685821657736338717ULL;
}

/* True when square index is in [0, 63]. */
static bool is_square_on_board(int square) {
    return square >= 0 && square < BOARD_SQUARES;
}

/* Parses one piece designator from FEN board field. */
static bool fen_piece_from_char(char ch, Side* out_side, PieceType* out_piece) {
    if (out_side == NULL || out_piece == NULL) {
        return false;
    }

    switch (ch) {
        case 'P':
            *out_side = SIDE_WHITE;
            *out_piece = PIECE_PAWN;
            return true;
        case 'N':
            *out_side = SIDE_WHITE;
            *out_piece = PIECE_KNIGHT;
            return true;
        case 'B':
            *out_side = SIDE_WHITE;
            *out_piece = PIECE_BISHOP;
            return true;
        case 'R':
            *out_side = SIDE_WHITE;
            *out_piece = PIECE_ROOK;
            return true;
        case 'Q':
            *out_side = SIDE_WHITE;
            *out_piece = PIECE_QUEEN;
            return true;
        case 'K':
            *out_side = SIDE_WHITE;
            *out_piece = PIECE_KING;
            return true;
        case 'p':
            *out_side = SIDE_BLACK;
            *out_piece = PIECE_PAWN;
            return true;
        case 'n':
            *out_side = SIDE_BLACK;
            *out_piece = PIECE_KNIGHT;
            return true;
        case 'b':
            *out_side = SIDE_BLACK;
            *out_piece = PIECE_BISHOP;
            return true;
        case 'r':
            *out_side = SIDE_BLACK;
            *out_piece = PIECE_ROOK;
            return true;
        case 'q':
            *out_side = SIDE_BLACK;
            *out_piece = PIECE_QUEEN;
            return true;
        case 'k':
            *out_side = SIDE_BLACK;
            *out_piece = PIECE_KING;
            return true;
        default:
            break;
    }

    return false;
}

/* Parses one non-negative integer field from FEN. */
static bool fen_parse_uint_field(const char** cursor, unsigned* out_value) {
    const char* p;
    unsigned value = 0U;
    bool has_digit = false;

    if (cursor == NULL || *cursor == NULL || out_value == NULL) {
        return false;
    }

    p = *cursor;
    while (*p == ' ') {
        p++;
    }

    while (isdigit((unsigned char)*p) != 0) {
        has_digit = true;
        const auto digit = static_cast<unsigned>(*p - '0');
        if (value > (UINT16_MAX - digit) / 10U) return false;
        value = value * 10U + digit;
        p++;
    }

    if (!has_digit) {
        return false;
    }

    *cursor = p;
    *out_value = value;
    return true;
}

/* Builds knight attack lookup table for all squares. */
static void init_knight_attacks(void) {
    static const int offsets[8][2] = {
        {1, 2}, {2, 1}, {2, -1}, {1, -2},
        {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}
    };

    for (int sq = 0; sq < BOARD_SQUARES; ++sq) {
        int file = sq & 7;
        int rank = sq >> 3;
        Bitboard attacks = 0ULL;

        for (int i = 0; i < 8; ++i) {
            int nf = file + offsets[i][0];
            int nr = rank + offsets[i][1];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                attacks |= bb_square((nr << 3) | nf);
            }
        }

        g_knight_attacks[sq] = attacks;
    }
}

/* Builds king attack lookup table for all squares. */
static void init_king_attacks(void) {
    for (int sq = 0; sq < BOARD_SQUARES; ++sq) {
        int file = sq & 7;
        int rank = sq >> 3;
        Bitboard attacks = 0ULL;

        for (int df = -1; df <= 1; ++df) {
            for (int dr = -1; dr <= 1; ++dr) {
                if (df == 0 && dr == 0) {
                    continue;
                }

                {
                    int nf = file + df;
                    int nr = rank + dr;
                    if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                        attacks |= bb_square((nr << 3) | nf);
                    }
                }
            }
        }

        g_king_attacks[sq] = attacks;
    }
}

/* Builds pawn capture attack lookup table for both sides. */
static void init_pawn_attacks(void) {
    for (int sq = 0; sq < BOARD_SQUARES; ++sq) {
        int file = sq & 7;
        int rank = sq >> 3;

        Bitboard white_attacks = 0ULL;
        Bitboard black_attacks = 0ULL;

        if (file > 0 && rank < 7) {
            white_attacks |= bb_square(sq + 7);
        }
        if (file < 7 && rank < 7) {
            white_attacks |= bb_square(sq + 9);
        }

        if (file > 0 && rank > 0) {
            black_attacks |= bb_square(sq - 9);
        }
        if (file < 7 && rank > 0) {
            black_attacks |= bb_square(sq - 7);
        }

        g_pawn_attacks[SIDE_WHITE][sq] = white_attacks;
        g_pawn_attacks[SIDE_BLACK][sq] = black_attacks;
    }
}

/* Seeds all zobrist lookup tables. */
static void init_zobrist(void) {
    for (int side = 0; side < 2; ++side) {
        for (int piece = 0; piece < 6; ++piece) {
            for (int sq = 0; sq < BOARD_SQUARES; ++sq) {
                g_zobrist_piece[side][piece][sq] = rng_next_u64();
            }
        }
    }

    for (int i = 0; i < 16; ++i) {
        g_zobrist_castling[i] = rng_next_u64();
    }

    for (int i = 0; i < 8; ++i) {
        g_zobrist_ep_file[i] = rng_next_u64();
    }

    g_zobrist_side = rng_next_u64();
}

static void init_sliders() {
#ifdef CHESS_HAS_PEXT_BACKEND
    g_use_pext = __builtin_cpu_supports("bmi2");
#endif
    unsigned offset = 0;
    for (int bishop = 0; bishop < 2; ++bishop) {
        const auto* magics = bishop ? bishop_magics : rook_magics;
        for (int square = 0; square < BOARD_SQUARES; ++square) {
            const auto mask = sliding::rays(square, 0, bishop, true);
            const int bits = bit_count(mask);
            auto& slider = g_sliders[bishop][square];
            slider = {mask, magics[square], offset, 64 - bits};
            offset += 1U << bits;
            uint64_t occupancy = 0;
            do {
                g_slider_attacks[slider_index(slider, occupancy)] = sliding::rays(square, occupancy, bishop);
                occupancy = (occupancy - mask) & mask;
            } while (occupancy);
        }
    }
}

bool engine_verify_sliding_attacks() {
    engine_init();
    for (int bishop = 0; bishop < 2; ++bishop) {
        for (int square = 0; square < BOARD_SQUARES; ++square) {
            const auto& slider = g_sliders[bishop][square];
            uint64_t occupancy = 0;
            do {
                if (slider_attacks(square, occupancy, bishop) != sliding::rays(square, occupancy, bishop))
                    return false;
                const auto full = occupancy | ~slider.mask;
                if (slider_attacks(square, full, bishop) != sliding::rays(square, full, bishop))
                    return false;
                occupancy = (occupancy - slider.mask) & slider.mask;
            } while (occupancy);
        }
    }
    return true;
}

/* Engine one-time initialization for tables/hashes. */
void engine_init(void) {
    std::call_once(g_engine_init, [] {
        init_knight_attacks();
        init_king_attacks();
        init_pawn_attacks();
        init_sliders();
        init_zobrist();
    });
}

/* Clears position object to a deterministic empty state. */
void position_set_empty(Position* pos) {
    memset(pos, 0, sizeof(*pos));
    pos->en_passant_square = -1;
    pos->side_to_move = SIDE_WHITE;
    pos->fullmove_number = 1;
}

/* Recomputes side and total occupancy bitboards from piece bitboards. */
void position_refresh_occupancy(Position* pos) {
    engine_init();
    pos->occupied[SIDE_WHITE] = 0;
    pos->occupied[SIDE_BLACK] = 0;
    pos->all_occupied = 0;
    pos->evaluation_mg = pos->evaluation_eg = pos->phase = 0;
    memset(pos->squares, 0, sizeof(pos->squares));
    for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
        for (int type = PIECE_PAWN; type <= PIECE_KING; ++type) {
            auto pieces = pos->pieces[side][type];
            pos->occupied[side] |= pieces;
            while (pieces) {
                const int square = pop_lsb(&pieces);
                const auto piece = static_cast<PieceType>(type);
                pos->squares[square] = position_state::encode(side, piece);
                position_state::update_evaluation(*pos, side, piece, square, 1);
            }
        }
        pos->all_occupied |= pos->occupied[side];
    }
    pos->pawn_key = position_compute_pawn_key(pos);
}

/* Loads standard chess starting position. */
void position_set_start(Position* pos) {
    engine_init();
    position_set_empty(pos);

    pos->pieces[SIDE_WHITE][PIECE_PAWN] = 0x000000000000FF00ULL;
    pos->pieces[SIDE_WHITE][PIECE_KNIGHT] = 0x0000000000000042ULL;
    pos->pieces[SIDE_WHITE][PIECE_BISHOP] = 0x0000000000000024ULL;
    pos->pieces[SIDE_WHITE][PIECE_ROOK] = 0x0000000000000081ULL;
    pos->pieces[SIDE_WHITE][PIECE_QUEEN] = 0x0000000000000008ULL;
    pos->pieces[SIDE_WHITE][PIECE_KING] = 0x0000000000000010ULL;

    pos->pieces[SIDE_BLACK][PIECE_PAWN] = 0x00FF000000000000ULL;
    pos->pieces[SIDE_BLACK][PIECE_KNIGHT] = 0x4200000000000000ULL;
    pos->pieces[SIDE_BLACK][PIECE_BISHOP] = 0x2400000000000000ULL;
    pos->pieces[SIDE_BLACK][PIECE_ROOK] = 0x8100000000000000ULL;
    pos->pieces[SIDE_BLACK][PIECE_QUEEN] = 0x0800000000000000ULL;
    pos->pieces[SIDE_BLACK][PIECE_KING] = 0x1000000000000000ULL;

    pos->side_to_move = SIDE_WHITE;
    pos->castling_rights = 0x0F;
    pos->en_passant_square = -1;
    pos->halfmove_clock = 0;
    pos->fullmove_number = 1;

    position_refresh_occupancy(pos);
    pos->zobrist_key = position_compute_zobrist(pos);
}

static bool parse_fen_fields(Position* pos, const char* fen) {
    const char* p;
    int rank = 7;
    int file = 0;

    if (pos == NULL || fen == NULL) {
        return false;
    }

    position_set_empty(pos);
    p = fen;

    while (*p != '\0' && *p != ' ') {
        char ch = *p;

        if (ch == '/') {
            if (file != 8 || rank <= 0) {
                return false;
            }
            rank--;
            file = 0;
            p++;
            continue;
        }

        if (ch >= '1' && ch <= '8') {
            file += (int)(ch - '0');
            if (file > 8) {
                return false;
            }
            p++;
            continue;
        }

        {
            Side side;
            PieceType piece;
            int square;

            if (!fen_piece_from_char(ch, &side, &piece)) {
                return false;
            }
            if (file >= 8) {
                return false;
            }

            square = (rank << 3) | file;
            pos->pieces[side][piece] |= bb_square(square);
            file++;
            p++;
        }
    }

    if (rank != 0 || file != 8) {
        return false;
    }
    if (*p != ' ') {
        return false;
    }

    while (*p == ' ') {
        p++;
    }
    if (*p == 'w') {
        pos->side_to_move = SIDE_WHITE;
        p++;
    } else if (*p == 'b') {
        pos->side_to_move = SIDE_BLACK;
        p++;
    } else {
        return false;
    }
    if (*p != ' ') {
        return false;
    }

    while (*p == ' ') {
        p++;
    }
    if (*p == '-') {
        ++p;
    } else {
        const char rights[] = "KQkq";
        while (*p && *p != ' ') {
            const auto* right = strchr(rights, *p++);
            if (!right) return false;
            const auto bit = static_cast<uint8_t>(1U << (right - rights));
            if (pos->castling_rights & bit) return false;
            pos->castling_rights |= bit;
        }
    }
    if (*p != ' ') {
        return false;
    }

    while (*p == ' ') {
        p++;
    }
    if (*p == '-') {
        pos->en_passant_square = -1;
        p++;
    } else {
        int ep_file;
        int ep_rank;

        if (p[0] < 'a' || p[0] > 'h' || p[1] < '1' || p[1] > '8') {
            return false;
        }

        ep_file = p[0] - 'a';
        ep_rank = p[1] - '1';
        if (ep_rank != (pos->side_to_move == SIDE_WHITE ? 5 : 2)) return false;
        int target = ep_rank * 8 + ep_file;
        Side them = pos->side_to_move == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
        int offset = pos->side_to_move == SIDE_WHITE ? 8 : -8;
        position_refresh_occupancy(pos);
        if ((pos->all_occupied & (bb_square(target) | bb_square(target + offset))) ||
            !(pos->pieces[them][PIECE_PAWN] & bb_square(target - offset))) return false;
        pos->en_passant_square = (int8_t)target;
        p += 2;
    }

    if (*p && *p != ' ') return false;

    // Four-field EPD input defaults to an opening clock. If a counter is supplied,
    // require both counters and reject overflow or trailing fields.
    while (*p == ' ') ++p;
    if (*p) {
        unsigned halfmove = 0, fullmove = 0;
        if (!fen_parse_uint_field(&p, &halfmove) || *p != ' ' ||
            !fen_parse_uint_field(&p, &fullmove) || fullmove == 0) return false;
        while (*p == ' ') ++p;
        if (*p) return false;
        pos->halfmove_clock = static_cast<uint16_t>(halfmove);
        pos->fullmove_number = static_cast<uint16_t>(fullmove);
    }

    return true;
}

static bool validate_position(const Position* pos, bool strict_material) {
    if (!pos || (pos->side_to_move != SIDE_WHITE && pos->side_to_move != SIDE_BLACK) ||
        !pos->fullmove_number || (pos->castling_rights & 0xF0)) return false;
    engine_init();
    constexpr Bitboard backRanks = UINT64_C(0xff000000000000ff);
    Bitboard occupied = 0;
    for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
        const auto& pieces = pos->pieces[side];
        if (bit_count(pieces[PIECE_KING]) != 1 || (pieces[PIECE_PAWN] & backRanks))
            return false;
        const int pawns = bit_count(pieces[PIECE_PAWN]);
        int promotions = 0;
        Bitboard sideOccupancy = 0;
        for (int type = PIECE_KNIGHT; type <= PIECE_QUEEN; ++type) {
            const int extras = bit_count(pieces[type]) - (type == PIECE_QUEEN ? 1 : 2);
            if (extras > 0) promotions += extras;
        }
        if (strict_material && pawns + promotions > 8) return false;
        for (const auto bb : pieces) {
            if (occupied & bb) return false;
            occupied |= bb;
            sideOccupancy |= bb;
        }
        if (sideOccupancy != pos->occupied[side]) return false;
        const int home = side == SIDE_WHITE ? 0 : 56;
        const int castle = (pos->castling_rights >> (2 * side)) & 3;
        if (castle && (!(pieces[PIECE_KING] & bb_square(home + 4)) ||
            ((castle & 1) && !(pieces[PIECE_ROOK] & bb_square(home + 7))) ||
            ((castle & 2) && !(pieces[PIECE_ROOK] & bb_square(home))))) return false;
    }
    if (occupied != pos->all_occupied) return false;
    for (int square = 0; square < BOARD_SQUARES; ++square) {
        const auto code = pos->squares[square];
        if (!code) {
            if (occupied & bb_square(square)) return false;
            continue;
        }
        const auto side = code >> 3;
        const int type = (code & 7) - 1;
        if (side > SIDE_BLACK || type < PIECE_PAWN || type > PIECE_KING ||
            !(pos->pieces[side][type] & bb_square(square))) return false;
    }
    const auto side = pos->side_to_move;
    const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const int ep = pos->en_passant_square;
    if (ep != -1) {
        const int offset = side == SIDE_WHITE ? 8 : -8;
        if (ep < 0 || ep >= BOARD_SQUARES || ep / 8 != (side == SIDE_WHITE ? 5 : 2) ||
            pos->halfmove_clock || (occupied & (bb_square(ep) | bb_square(ep + offset))) ||
            !(pos->pieces[other][PIECE_PAWN] & bb_square(ep - offset))) return false;
    }
    // This also rejects adjacent kings. The moving side is allowed to be in check.
    return !engine_in_check(pos, other);
}

bool position_is_playable(const Position* pos) {
    return validate_position(pos, true);
}

static bool load_position(Position* pos, const char* fen, bool strict_material) {
    Position candidate;
    if (!pos || !parse_fen_fields(&candidate, fen)) return false;
    position_refresh_occupancy(&candidate);
    if (!validate_position(&candidate, strict_material)) return false;
    candidate.zobrist_key = position_compute_zobrist(&candidate);
    *pos = candidate;
    return true;
}

bool position_set_from_fen(Position* pos, const char* fen) {
    return load_position(pos, fen, true);
}

bool position_set_perft_fixture(Position* pos, const char* fen) {
    return load_position(pos, fen, false);
}

/* Only a legal en passant capture changes which position is being repeated. */
static bool legal_en_passant(const Position* pos) {
    const int to = pos->en_passant_square;
    if (to < 0 || to >= BOARD_SQUARES) return false;
    const Side us = pos->side_to_move;
    const Side them = us == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const int captured = to + (us == SIDE_WHITE ? -8 : 8);
    if (!is_square_on_board(captured) || (pos->all_occupied & bb_square(to)) ||
        !(pos->pieces[them][PIECE_PAWN] & bb_square(captured))) return false;
    Bitboard candidates = engine_get_pawn_attacks(them, to) & pos->pieces[us][PIECE_PAWN];
    while (candidates) {
        const int from = pop_lsb(&candidates);
        Position after = *pos;
        position_state::remove(after, us, PIECE_PAWN, from);
        position_state::remove(after, them, PIECE_PAWN, captured);
        position_state::put(after, us, PIECE_PAWN, to);
        if (!engine_in_check(&after, us)) return true;
    }
    return false;
}

bool engine_dead_material(const Position* pos) {
    const Bitboard bishops = pos->pieces[0][PIECE_BISHOP] | pos->pieces[1][PIECE_BISHOP];
    const Bitboard knights = pos->pieces[0][PIECE_KNIGHT] | pos->pieces[1][PIECE_KNIGHT];
    const Bitboard pieces = pos->all_occupied & ~(pos->pieces[0][PIECE_KING] | pos->pieces[1][PIECE_KING]);
    if (pieces & ~(bishops | knights)) return false;
    if (bit_count(pieces) <= 1) return true;
    constexpr Bitboard dark = UINT64_C(0xaa55aa55aa55aa55);
    return !knights && (!(bishops & dark) || !(bishops & ~dark));
}

bool engine_can_mate(const Position* pos, Side side) {
    const auto& own = pos->pieces[side];
    const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const auto& opponent = pos->pieces[other];
    if (own[PIECE_PAWN] || own[PIECE_ROOK] || own[PIECE_QUEEN]) return true;
    if (own[PIECE_KNIGHT]) {
        return bit_count(pos->occupied[side]) > 2 ||
               (pos->occupied[other] & ~(opponent[PIECE_KING] | opponent[PIECE_QUEEN]));
    }
    if (!own[PIECE_BISHOP]) return false;
    constexpr Bitboard dark = UINT64_C(0xaa55aa55aa55aa55);
    const auto bishops = own[PIECE_BISHOP] | opponent[PIECE_BISHOP];
    return ((bishops & dark) && (bishops & ~dark)) || opponent[PIECE_PAWN] || opponent[PIECE_KNIGHT];
}

int engine_repetition_count(uint64_t key, const uint64_t* history, int count) {
    int occurrences = 0;
    for (int i = 0; i < count; ++i) occurrences += history[i] == key;
    return occurrences;
}

uint64_t position_state::piece_key(Side side, PieceType piece, int square) {
    return g_zobrist_piece[side][piece][square];
}

uint64_t position_state::state_key(const Position& position) {
    auto key = g_zobrist_castling[position.castling_rights & 0x0F];
    if (legal_en_passant(&position)) key ^= g_zobrist_ep_file[position.en_passant_square & 7];
    if (position.side_to_move == SIDE_BLACK) key ^= g_zobrist_side;
    return key;
}

void position_state::make_null(Position& position) {
    position.zobrist_key ^= state_key(position);
    position.side_to_move = position.side_to_move == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    position.en_passant_square = -1;
    position.zobrist_key ^= state_key(position);
}

uint64_t position_compute_pawn_key(const Position* position) {
    uint64_t key = 0;
    for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
        auto pawns = position->pieces[side][PIECE_PAWN];
        while (pawns) key ^= position_state::piece_key(side, PIECE_PAWN, pop_lsb(&pawns));
    }
    return key;
}

/* Computes full zobrist hash for a position snapshot. */
uint64_t position_compute_zobrist(const Position* pos) {
    uint64_t key = 0ULL;

    for (int side = 0; side < 2; ++side) {
        for (int piece = 0; piece < 6; ++piece) {
            Bitboard bb = pos->pieces[side][piece];
            while (bb != 0ULL) {
                int sq = pop_lsb(&bb);
                key ^= g_zobrist_piece[side][piece][sq];
            }
        }
    }

    return key ^ position_state::state_key(*pos);
}

/* Lookup helpers for precomputed attack tables. */
Bitboard engine_get_knight_attacks(int square) {
    return is_square_on_board(square) ? g_knight_attacks[square] : 0ULL;
}

Bitboard engine_get_king_attacks(int square) {
    return is_square_on_board(square) ? g_king_attacks[square] : 0ULL;
}

Bitboard engine_get_pawn_attacks(Side side, int square) {
    if (!is_square_on_board(square) || (side != SIDE_WHITE && side != SIDE_BLACK)) {
        return 0ULL;
    }

    return g_pawn_attacks[side][square];
}

Bitboard engine_get_bishop_attacks(int square, Bitboard occupancy) {
    return is_square_on_board(square) ? slider_attacks(square, occupancy, 1) : 0;
}

Bitboard engine_get_rook_attacks(int square, Bitboard occupancy) {
    return is_square_on_board(square) ? slider_attacks(square, occupancy, 0) : 0;
}

/* Returns king square index for a side, or -1 if not present. */
int engine_find_king_square(const Position* pos, Side side) {
    Bitboard king = pos->pieces[side][PIECE_KING];
    if (king == 0ULL) {
        return -1;
    }

    return bit_scan_forward(king);
}

Bitboard engine_attackers_to(const Position* pos, int square, Bitboard occupancy, Side side) {
    if (!is_square_on_board(square)) return 0;
    const auto& pieces = pos->pieces[side];
    const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const auto bishops = (pieces[PIECE_BISHOP] | pieces[PIECE_QUEEN]) & occupancy;
    const auto rooks = (pieces[PIECE_ROOK] | pieces[PIECE_QUEEN]) & occupancy;
    return (((g_pawn_attacks[other][square] & pieces[PIECE_PAWN]) |
            (g_knight_attacks[square] & pieces[PIECE_KNIGHT]) |
            (g_king_attacks[square] & pieces[PIECE_KING])) & occupancy)
         | (bishops ? slider_attacks(square, occupancy, 1) & bishops : 0)
         | (rooks ? slider_attacks(square, occupancy, 0) & rooks : 0);
}

bool engine_is_square_attacked(const Position* pos, int square, Side side) {
    if (!is_square_on_board(square)) return false;
    const auto& pieces = pos->pieces[side];
    const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    if ((g_pawn_attacks[other][square] & pieces[PIECE_PAWN]) ||
        (g_knight_attacks[square] & pieces[PIECE_KNIGHT]) ||
        (g_king_attacks[square] & pieces[PIECE_KING])) return true;
    const auto bishops = pieces[PIECE_BISHOP] | pieces[PIECE_QUEEN];
    const auto rooks = pieces[PIECE_ROOK] | pieces[PIECE_QUEEN];
    return (bishops && (slider_attacks(square, pos->all_occupied, 1) & bishops)) ||
           (rooks && (slider_attacks(square, pos->all_occupied, 0) & rooks));
}

/* Piece lookup helper for GUI and debug validation paths. */
bool position_piece_at(const Position* pos, int square, Side* out_side, PieceType* out_piece) {
    if (!is_square_on_board(square)) return false;
    const auto piece = pos->squares[square];
    if (!piece) return false;
    if (out_side) *out_side = static_cast<Side>(piece >> 3);
    if (out_piece) *out_piece = static_cast<PieceType>((piece & 7) - 1);
    return true;
}

/* Converts piece identity to a simple character representation. */
char piece_to_char(Side side, PieceType piece) {
    static const char white_map[6] = {'P', 'N', 'B', 'R', 'Q', 'K'};
    static const char black_map[6] = {'p', 'n', 'b', 'r', 'q', 'k'};

    if (piece < PIECE_PAWN || piece > PIECE_KING) {
        return '.';
    }

    return (side == SIDE_WHITE) ? white_map[piece] : black_map[piece];
}

/* Encodes move coordinates in UCI coordinate notation. */
void move_to_uci(Move move, char out[6]) {
    out[0] = (char)('a' + (move.from & 7));
    out[1] = (char)('1' + (move.from >> 3));
    out[2] = (char)('a' + (move.to & 7));
    out[3] = (char)('1' + (move.to >> 3));

    if ((move.flags & MOVE_FLAG_PROMOTION) != 0U) {
        char promo = 'q';
        if (move.promotion == PIECE_ROOK) {
            promo = 'r';
        } else if (move.promotion == PIECE_BISHOP) {
            promo = 'b';
        } else if (move.promotion == PIECE_KNIGHT) {
            promo = 'n';
        }

        out[4] = promo;
        out[5] = '\0';
    } else {
        out[4] = '\0';
    }
}

/* Parses UCI coordinate notation into internal move format. */
bool move_from_uci(const char* text, Move* out_move) {
    size_t len;
    int from_file;
    int from_rank;
    int to_file;
    int to_rank;
    Move move;

    if (text == NULL || out_move == NULL) {
        return false;
    }

    len = strlen(text);
    if (len < 4 || len > 5) {
        return false;
    }

    from_file = text[0] - 'a';
    from_rank = text[1] - '1';
    to_file = text[2] - 'a';
    to_rank = text[3] - '1';

    if (from_file < 0 || from_file > 7 || from_rank < 0 || from_rank > 7 ||
        to_file < 0 || to_file > 7 || to_rank < 0 || to_rank > 7) {
        return false;
    }

    move.from = (uint8_t)((from_rank << 3) | from_file);
    move.to = (uint8_t)((to_rank << 3) | to_file);
    move.flags = MOVE_FLAG_NONE;
    move.promotion = PIECE_NONE;
    move.score = 0;

    if (len == 5) {
        char promo = text[4];
        move.flags |= MOVE_FLAG_PROMOTION;

        if (promo == 'q' || promo == 'Q') {
            move.promotion = PIECE_QUEEN;
        } else if (promo == 'r' || promo == 'R') {
            move.promotion = PIECE_ROOK;
        } else if (promo == 'b' || promo == 'B') {
            move.promotion = PIECE_BISHOP;
        } else if (promo == 'n' || promo == 'N') {
            move.promotion = PIECE_KNIGHT;
        } else {
            return false;
        }
    }

    *out_move = move;
    return true;
}
