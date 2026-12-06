#include "engine.h"
#include "position_state.hpp"
#include "kpk.hpp"
#include "syzygy.hpp"

#include <stdlib.h>
#include <string.h>
#ifdef _MSC_VER
#include <intrin.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <memory>
#include <random>
#include <new>
#include <vector>

/* Transposition-table size (must be power-of-two for mask indexing). */
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__))
#define TT_SIZE (1U << 17)
#else
#define TT_SIZE (1U << 19)
#endif

/* Search score sentinels. */
#define INF_SCORE 300000
#define MATE_SCORE EngineMateScore
#define MATE_BOUND EngineMateBound

/* Search limits and internal stack caps. */
#define SEARCH_MIN_DEPTH 1
#define SEARCH_MAX_DEPTH EngineMaxDepth
#define MAX_SEARCH_PLY SEARCH_PV_MAX
#define MAX_HISTORY_PLY (MAX_SEARCH_PLY + REVERSIBLE_HISTORY_MAX)
constexpr int MaxCheckExtensions = 4;
#define ASPIRATION_BASE_WINDOW 35
#define ASPIRATION_MIN_DEPTH 3
#define ASPIRATION_RETRY_LIMIT 4

/* Castling rights bit layout (KQkq) used by evaluation heuristics. */
#define CASTLE_WHITE_KING  0x01
#define CASTLE_WHITE_QUEEN 0x02
#define CASTLE_BLACK_KING  0x04
#define CASTLE_BLACK_QUEEN 0x08

/* Built-in opening book limits. */
#define OPENING_BOOK_MAX_ENTRIES 2048

typedef enum TTFlag {
    TT_FLAG_EXACT = 0,
    TT_FLAG_LOWER = 1,
    TT_FLAG_UPPER = 2
} TTFlag;

/* One transposition-table entry. */
struct TTEntry {
    uint64_t board;
    uint64_t key;
    Move best_move;
    int score;
    int16_t depth;
    uint8_t generation;
    uint8_t flag;
};
static_assert(sizeof(TTEntry) == 32, "Keep four TT entries in two cache lines");

struct alignas(64) TTBucket {
    TTEntry entries[4];
};

struct PrincipalLine {
    Move moves[MAX_SEARCH_PLY];
    int length;
};

static PrincipalLine prepend_move(Move move, const PrincipalLine& child, int ply) {
    PrincipalLine line{};
    line.moves[0] = move;
    const int child_length = std::min(MAX_SEARCH_PLY - ply - 1, child.length);
    std::copy_n(child.moves, child_length, line.moves + 1);
    line.length = child_length + 1;
    return line;
}

struct PawnFeatures {
    Bitboard passed;
    Bitboard supported;
    int score;
};

struct PawnEntry {
    Bitboard pawns[2];
    PawnFeatures features[2];
};

constexpr unsigned pawn_cache_entries = 2048;
constexpr unsigned correction_entries = 4096;
constexpr int CorrectionScale = 8;
constexpr int MaxCorrectionCp = 144;

/* Shared recursive-search context. */
typedef struct SearchContext {
    SearchLimits limits;
    uint64_t start_ms;
    uint64_t next_clock_poll;
    uint64_t nodes;
    SearchStats stats;
    std::unique_ptr<PrincipalLine[]> pv;
    std::unique_ptr<PawnEntry[]> pawn_cache;
    std::unique_ptr<int16_t[]> pawn_corrections;
    bool stop;
    const std::atomic_bool* canceled;
    uint8_t generation;
    TTBucket* table;
    unsigned table_mask;

    uint64_t path_keys[MAX_HISTORY_PLY];
    uint64_t path_sums[MAX_HISTORY_PLY + 1];
    int path_len;
    int null_ancestor;
    bool verifying_null;

    Move killer_moves[MAX_SEARCH_PLY][2];
    Move preceding[MAX_SEARCH_PLY];
    Move replies[2][BOARD_SQUARES];
    int history[2][BOARD_SQUARES][BOARD_SQUARES];
    int16_t captures[2][6][BOARD_SQUARES][6];
} SearchContext;

typedef struct OpeningBookSeed {
    const char* line;
    int weight;
} OpeningBookSeed;

typedef struct OpeningBookEntry {
    uint64_t key;
    Move move;
    int weight;
} OpeningBookEntry;

static OpeningBookEntry g_opening_book[OPENING_BOOK_MAX_ENTRIES];
static int g_opening_book_count = 0;
static std::once_flag g_opening_book_once;


/* Capture ordering values (king remains very high for MVV/LVA ranking). */
static const int g_capture_values[6] = {100, 320, 330, 500, 900, 20000};
using evaluation_terms::g_eval_values;

static const OpeningBookSeed g_opening_book_seeds[] = {
    {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7", 90},
    {"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 e8g8", 88},
    {"e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 f8c5 d4b3 c5b6 b1c3", 68},
    {"e2e4 e7e5 g1f3 g8f6 f3e5 d7d6 e5f3 f6e4 d2d4", 60},
    {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6", 95},
    {"e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g7g6 b1c3 f8g7", 74},
    {"e2e4 c7c5 c2c3 d7d5 e4d5 d8d5 d2d4", 56},
    {"e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 e4e5 f6d7 g1f3 c7c5", 82},
    {"e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5 a2a3 b4c3 b2c3", 63},
    {"e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5", 84},
    {"e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 g1f3", 57},
    {"d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7 e2e3 e8g8", 92},
    {"d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4", 77},
    {"d2d4 d7d5 c2c4 d5c4 g1f3 g8f6 e2e3 e7e6 f1c4 c7c5 e1g1", 52},
    {"d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3 d7d5", 79},
    {"d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8", 86},
    {"d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 f2f4", 55},
    {"c2c4 e7e5 b1c3 g8f6 g2g3 d7d5 c4d5 f6d5 f1g2", 58},
    {"g1f3 d7d5 c2c4 e7e6 g2g3 g8f6 f1g2 f8e7 e1g1", 54},
    {"d2d4 d7d5 g1f3 g8f6 c1f4 c7c5 e2e3 b8c6 c2c3", 61},
    {"e2e4 d7d6 d2d4 g8f6 b1c3 g7g6 g1f3 f8g7", 70},
    {"e2e4 g7g6 d2d4 f8g7 b1c3 d7d6 g1f3", 46},
    {"e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6 b1c3 d7d6", 72},
    {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e6", 69},
    {"d2d4 g8f6 c2c4 e7e6 g1f3 d7d5 b1c3 f8e7 c1g5 e8g8", 73},
    {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8", 85},
    {"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 b2b4 c5b4 c2c3 b4a5 d2d4", 62},
    {"e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 d2d3 f8c5 c2c3 d7d6 e1g1 e8g8", 67},
    {"e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 b1c3 f8b4", 58},
    {"e2e4 e7e5 g1f3 g8f6 f3e5 d7d6 e5f3 f6e4 d2d4 d6d5", 54},
    {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1e3 e7e5 d4b3 c8e6", 88},
    {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 g7g6 c1e3 f8g7 f2f3", 76},
    {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 b8c6 b1c3 g8f6", 64},
    {"e2e4 e7e6 d2d4 d7d5 b1d2 c7c5 e4d5 e6d5 g1f3 b8c6", 61},
    {"e2e4 e7e6 d2d4 d7d5 e4d5 e6d5 g1f3 c7c5", 47},
    {"e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6", 74},
    {"e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 g1f3 e7e6 f1e2 c6c5", 59},
    {"d2d4 d7d5 c2c4 e7e6 c4d5 e6d5 b1c3 g8f6 c1g5", 65},
    {"d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7 e2e3 h7h6 g5h4", 72},
    {"d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4 c8f5", 69},
    {"d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 c7c5 g1f3 b8c6", 71},
    {"d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5", 83},
    {"d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3", 63},
    {"c2c4 e7e5 b1c3 g8f6 g2g3 d7d5 c4d5 f6d5 f1g2 d5c3", 52},
    {"c2c4 e7e5 g2g3 g8f6 f1g2 d7d5 c4d5 f6d5 b1c3", 49},
    {"g1f3 d7d5 c2c4 e7e6 g2g3 g8f6 f1g2 f8e7 e1g1 e8g8", 57},
    {"d2d4 d7d5 g1f3 g8f6 c1f4 c7c5 e2e3 b8c6 c2c3 e7e6", 62},
    {"e2e4 d7d6 d2d4 g8f6 b1c3 g7g6 f2f4 f8g7 g1f3", 66},
    {"e2e4 g7g6 d2d4 f8g7 b1c3 d7d6 g1f3 c7c6", 44},
    /* Ruy Lopez (Berlin), Italian (Giuoco Pianissimo and Two Knights). */
    {"e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4 d2d4 e4d6 b5c6 d7c6 d4e5 d6f5 d1d8 e8d8", 80},
    {"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 d2d3 g8f6 e1g1 d7d6 c2c3 e8g8", 86},
    {"e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 f3g5 d7d5 e4d5 c6a5 c4b5 c7c6 d5c6 b7c6", 60},
    /* Vienna, Four Knights and the Open Sicilian (Sveshnikov, Classical). */
    {"e2e4 e7e5 b1c3 g8f6 f2f4 d7d5 f4e5 f6e4 g1f3", 60},
    {"e2e4 e7e5 g1f3 b8c6 b1c3 g8f6 f1b5 f8b4 e1g1 e8g8", 68},
    {"e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e5 d4b5 d7d6 c1g5 a7a6", 83},
    {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 b8c6 c1g5 e7e6", 79},
    /* Closed Sicilian, Scandinavian, Alekhine and Petroff. */
    {"e2e4 c7c5 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7 d2d3 d7d6", 69},
    {"e2e4 d7d5 e4d5 d8d5 b1c3 d5a5 d2d4 g8f6 g1f3 c7c6", 52},
    {"e2e4 g8f6 e4e5 f6d5 d2d4 d7d6 g1f3 d6e5 f3e5 c7c6", 42},
    {"e2e4 e7e5 g1f3 g8f6 d2d4 f6e4 f1d3 d7d5 f3e5", 55},
    /* Advance French, Panov Caro-Kann and the London System. */
    {"e2e4 e7e6 d2d4 d7d5 e4e5 c7c5 c2c3 b8c6 g1f3 d8b6", 74},
    {"e2e4 c7c6 d2d4 d7d5 e4d5 c6d5 c2c4 g8f6 b1c3 e7e6", 70},
    {"d2d4 g8f6 g1f3 d7d5 c1f4 c7c5 e2e3 b8c6 c2c3", 70},
    /* Catalan, Semi-Slav, Grünfeld, Queen's Indian, Benoni and Dutch. */
    {"d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2 f8e7 g1f3 e8g8 e1g1", 80},
    {"d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 e7e6 e2e3 b8d7 f1d3", 82},
    {"d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 g1f3 f8g7 d1b3 d5c4 b3c4 e8g8", 70},
    {"d2d4 g8f6 c2c4 e7e6 g1f3 b7b6 g2g3 c8b7 f1g2 f8e7 e1g1 e8g8", 73},
    {"d2d4 g8f6 c2c4 c7c5 d4d5 e7e6 b1c3 e6d5 c4d5 d7d6", 60},
    {"d2d4 f7f5 g2g3 g8f6 f1g2 g7g6 g1f3 f8g7 e1g1 e8g8", 52},
    /* English (Symmetrical and Reversed Sicilian), and the Réti. */
    {"c2c4 c7c5 b1c3 b8c6 g1f3 g8f6 g2g3 g7g6 f1g2 f8g7", 78},
    {"c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 f8b4 f1g2 e8g8", 82},
    {"c2c4 g8f6 b1c3 e7e5 g1f3 b8c6 g2g3 f8b4", 67},
    {"g1f3 g8f6 c2c4 g7g6 b1c3 f8g7 g2g3 e8g8 f1g2 d7d6 e1g1", 75},
    {"g1f3 d7d5 c2c4 d5d4 g2g3 b8c6 f1g2 e7e5 e1g1 g8f6", 74}
};

/* Portable popcount for C11 baseline. */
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

/* Move equality helper used for ordering and bookkeeping. */
static bool move_same(Move a, Move b) {
    if (a.from != b.from || a.to != b.to) {
        return false;
    }

    if ((a.flags & MOVE_FLAG_PROMOTION) != 0U || (b.flags & MOVE_FLAG_PROMOTION) != 0U) {
        return a.promotion == b.promotion;
    }

    return true;
}

/* Returns single-bit mask for one board square. */
static Bitboard bb_square(int square) {
    return 1ULL << square;
}

/* Returns full file mask (a-file when file = 0). */
static Bitboard file_mask(int file) {
    return 0x0101010101010101ULL << file;
}

/* True when side still has at least one piece other than king/pawns. */
static bool rich_middlegame(const Position* pos) {
    const auto pawns_and_kings = pos->pieces[SIDE_WHITE][PIECE_PAWN] | pos->pieces[SIDE_BLACK][PIECE_PAWN] |
                                 pos->pieces[SIDE_WHITE][PIECE_KING] | pos->pieces[SIDE_BLACK][PIECE_KING];
    const auto pieces = pos->all_occupied & ~pawns_and_kings;
    return bit_count(pieces) >= 6 && (pieces & pos->occupied[SIDE_WHITE]) && (pieces & pos->occupied[SIDE_BLACK]);
}

static uint64_t search_key(const Position* pos, const SearchContext* ctx) {
    // Reversible positions affect which future draws can be claimed.
    const int count = pos->halfmove_clock < ctx->path_len ? pos->halfmove_clock : ctx->path_len;
    const auto history_key = ctx->path_sums[ctx->path_len] - ctx->path_sums[ctx->path_len - count];
    const uint64_t options = (ctx->limits.use_kpk ? 0 : UINT64_C(0x159a55cfa374cbbb)) ^
                             (ctx->limits.use_selectivity ? 0 : UINT64_C(0x4768ad94983e5876)) ^
                             (ctx->limits.experimental_history ? UINT64_C(0x797abc71117a59fa) : 0) ^
                             (ctx->limits.bounded_check_extensions ? UINT64_C(0xb69aa903d48654cf) : 0) ^
                             (ctx->limits.verified_null ? UINT64_C(0x5c82fe09f8cb306d) : 0) ^
                             (ctx->limits.pawn_correction ? UINT64_C(0x88afda735cae75d3) : 0);
    return pos->zobrist_key ^ options ^
        ((uint64_t(pos->halfmove_clock) + history_key) * UINT64_C(0x9e3779b97f4a7c15));
}

static const TTEntry* probe(const SearchContext& ctx, uint64_t board, uint64_t key,
                            Move* ordering = nullptr) {
    const TTEntry* legal_hint = nullptr;
    for (const auto& entry : ctx.table[board & ctx.table_mask].entries) {
        if (!entry.generation || entry.board != board) continue;
        if (entry.key == key) {
            if (ordering) *ordering = entry.best_move;
            return &entry;
        }
        if (!legal_hint || entry.depth > legal_hint->depth) legal_hint = &entry;
    }
    if (ordering && legal_hint) *ordering = legal_hint->best_move;
    return nullptr;
}

static void store(SearchContext& ctx, uint64_t board, uint64_t key, Move move,
                  int score, int depth, uint8_t flag) {
    auto& entries = ctx.table[board & ctx.table_mask].entries;
    auto* slot = &entries[0];
    const auto quality = [&](const TTEntry& entry) {
        if (!entry.generation) return -10000;
        const auto age = static_cast<uint8_t>(ctx.generation - entry.generation);
        return entry.depth + (entry.flag == TT_FLAG_EXACT ? 4 : 0) - 4 * age;
    };
    for (auto& entry : entries) {
        if (entry.generation && entry.board == board && entry.key == key) {
            if (entry.depth > depth + (flag == TT_FLAG_EXACT ? 2 : 0) &&
                entry.generation == ctx.generation) return;
            slot = &entry;
            break;
        }
        if (quality(entry) < quality(*slot)) slot = &entry;
    }
    *slot = {board, key, move, score, static_cast<int16_t>(depth), ctx.generation, flag};
}

static void push_position(SearchContext* ctx, uint64_t key) {
    ctx->path_keys[ctx->path_len] = key;
    ctx->path_sums[ctx->path_len + 1] = ctx->path_sums[ctx->path_len] + key;
    ++ctx->path_len;
}

/* Adds or merges one opening-book entry for a position key. */
static void opening_book_add_entry(uint64_t key, Move move, int weight) {
    int clamped_weight = (weight > 0) ? weight : 1;

    for (int i = 0; i < g_opening_book_count; ++i) {
        if (g_opening_book[i].key == key && move_same(g_opening_book[i].move, move)) {
            /* A well-documented branch should not win just by having more lines. */
            if (clamped_weight > g_opening_book[i].weight) {
                g_opening_book[i].weight = clamped_weight;
            }
            return;
        }
    }

    if (g_opening_book_count >= OPENING_BOOK_MAX_ENTRIES) {
        return;
    }

    g_opening_book[g_opening_book_count].key = key;
    g_opening_book[g_opening_book_count].move = move;
    g_opening_book[g_opening_book_count].weight = clamped_weight;
    g_opening_book_count++;
}

/* Parses one UCI token from a whitespace-separated line. */
static bool parse_next_uci_token(const char** cursor, char out[6]) {
    const char* p;
    int len = 0;

    if (cursor == NULL || *cursor == NULL || out == NULL) {
        return false;
    }

    p = *cursor;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }

    if (*p == '\0') {
        *cursor = p;
        return false;
    }

    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
        if (len >= 5) {
            return false;
        }
        out[len++] = *p;
        p++;
    }
    out[len] = '\0';
    *cursor = p;

    return len >= 4 && len <= 5;
}

/* Ignore unavailable en passant captures when matching opening transpositions. */
/* Builds key->move opening map from curated opening seeds. */
static void opening_book_build(void) {
    for (int i = 0; i < (int)(sizeof(g_opening_book_seeds) / sizeof(g_opening_book_seeds[0])); ++i) {
        Position pos;
        const char* cursor = g_opening_book_seeds[i].line;
        int ply = 0;

        position_set_start(&pos);

        while (true) {
            char token[6];
            Move parsed;
            MoveList legal;
            Move canonical{};
            bool found = false;

            if (!parse_next_uci_token(&cursor, token)) {
                break;
            }
            if (!move_from_uci(token, &parsed)) {
                break;
            }

            generate_legal_moves(&pos, &legal);
            for (int m = 0; m < legal.count; ++m) {
                if (move_same(legal.moves[m], parsed)) {
                    canonical = legal.moves[m];
                    found = true;
                    break;
                }
            }
            if (!found) {
                break;
            }

            opening_book_add_entry(pos.zobrist_key, canonical, g_opening_book_seeds[i].weight - (ply / 2));
            if (!engine_apply_move(&pos, canonical)) {
                break;
            }

            ply++;
            if (ply >= 24) {
                break;
            }
        }
    }
}

/* Probes opening book and returns one candidate move when available. */
static bool opening_book_pick_move(const Position* pos, bool vary_opening, Move* out_move, std::mt19937_64& rng) {
    MoveList legal;
    int weights[MAX_MOVES] = {0};
    int best = -1;
    int total = 0;
    uint64_t key;

    if (pos->fullmove_number > 16 || pos->halfmove_clock > 14 ||
        bit_count(pos->pieces[SIDE_WHITE][PIECE_QUEEN] | pos->pieces[SIDE_BLACK][PIECE_QUEEN]) < 2) {
        return false;
    }

    std::call_once(g_opening_book_once, opening_book_build);
    key = pos->zobrist_key;
    generate_legal_moves(pos, &legal);

    for (int i = 0; i < g_opening_book_count; ++i) {
        const OpeningBookEntry* entry = &g_opening_book[i];
        if (entry->key != key) {
            continue;
        }

        for (int m = 0; m < legal.count; ++m) {
            if (move_same(entry->move, legal.moves[m])) {
                weights[m] = entry->weight;
                total += entry->weight;
                if (best < 0 || weights[m] > weights[best]) {
                    best = m;
                }
                break;
            }
        }
    }

    if (best < 0) {
        return false;
    }

    if (vary_opening && total > weights[best]) {
        int pick = std::uniform_int_distribution<int>(0, total - 1)(rng);
        for (int m = 0; m < legal.count; ++m) {
            pick -= weights[m];
            if (pick < 0) {
                best = m;
                break;
            }
        }
    }

    *out_move = legal.moves[best];
    return true;
}

/* Monotonic-ish millisecond timestamp for search time control. */
static uint64_t now_ms(void) {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

/* Converts mate score for TT storage so distance-to-mate remains stable by ply. */
static int score_to_tt(int score, int ply) {
    if (score > MATE_BOUND) {
        return score + ply;
    }
    if (score < -MATE_BOUND) {
        return score - ply;
    }
    return score;
}

/* Converts TT mate score back to current ply distance. */
static int score_from_tt(int score, int ply) {
    if (score > MATE_BOUND) {
        return score - ply;
    }
    if (score < -MATE_BOUND) {
        return score + ply;
    }
    return score;
}

static int repetitions(const SearchContext* ctx, const Position* pos) {
    if (ctx->null_ancestor || pos->halfmove_clock < 4) return 1;
    const int first = ctx->path_len - pos->halfmove_clock;
    int count = 1;
    for (int i = ctx->path_len - 2; i >= 0 && i >= first; i -= 2)
        count += ctx->path_keys[i] == pos->zobrist_key;
    return count;
}

/* Periodic timeout check (amortized to avoid expensive clock calls every node). */
static bool search_should_stop(SearchContext* ctx, bool check_clock = false) {
    if (ctx->stop || (ctx->canceled && ctx->canceled->load(std::memory_order_relaxed))) {
        ctx->stop = true;
        return true;
    }
    if (ctx->limits.max_nodes && ctx->nodes >= ctx->limits.max_nodes) {
        ctx->stop = true;
        return true;
    }
    if (ctx->limits.max_time_ms <= 0) {
        return false;
    }
    if (!check_clock && ctx->nodes < ctx->next_clock_poll) return false;
    const auto elapsed = now_ms() - ctx->start_ms;
    const auto budget = static_cast<uint64_t>(ctx->limits.max_time_ms);
    if (elapsed >= budget) {
        ctx->stop = true;
        return true;
    }
    const auto left = budget - elapsed;
    ctx->next_clock_poll = ctx->nodes + (left <= 4 ? 8 : left <= 16 ? 32 : 256);
    return false;
}

/* Static exchange-inspired capture bonus used in move ordering. */
static int score_capture(const Position* pos, Move move) {
    Side us;
    Side them;
    Side side;
    PieceType piece;
    int captured_value = g_capture_values[PIECE_PAWN];
    int attacker_value = g_capture_values[PIECE_PAWN];

    if ((move.flags & MOVE_FLAG_CAPTURE) == 0U) {
        return 0;
    }

    us = pos->side_to_move;
    them = (us == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;

    if ((move.flags & MOVE_FLAG_EN_PASSANT) != 0U) {
        captured_value = g_capture_values[PIECE_PAWN];
    } else if (position_piece_at(pos, move.to, &side, &piece) && side == them) {
        captured_value = g_capture_values[piece];
    }

    if (position_piece_at(pos, move.from, &side, &piece) && side == us) {
        attacker_value = g_capture_values[piece];
    }

    return (captured_value * 16) - attacker_value;
}

/* Static exchange uses legal recaptures on one square. It is an ordering
 * heuristic, so a tactical sacrifice is still searched. */
static void exchange_capture(Position& pos, Side us, PieceType attacker, PieceType placed,
                             PieceType victim, int from, int to) {
    const Side them = us == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    position_state::remove(pos, them, victim, to);
    position_state::remove(pos, us, attacker, from);
    position_state::put(pos, us, placed, to);
}

static int recapture_gain(const Position& pos, Side us, PieceType victim, int to) {
    if (victim == PIECE_KING) return 0;
    const Side them = us == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const auto attackers = engine_attackers_to(&pos, to, pos.all_occupied, us);
    for (int kind = PIECE_PAWN; kind <= PIECE_KING; ++kind) {
        const auto attacker = static_cast<PieceType>(kind);
        Bitboard candidates = attackers & pos.pieces[us][attacker];
        while (candidates) {
            const int from = pop_lsb(&candidates);
            const auto placed = attacker == PIECE_PAWN && (to / 8 == (us == SIDE_WHITE ? 7 : 0))
                ? PIECE_QUEEN : attacker;
            Position next = pos;
            exchange_capture(next, us, attacker, placed, victim, from, to);
            if (engine_in_check(&next, us)) continue;
            const int gain = g_capture_values[victim] + g_capture_values[placed] -
                             g_capture_values[attacker] - recapture_gain(next, them, placed, to);
            return gain > 0 ? gain : 0;
        }
    }
    return 0;
}

static bool losing_exchange(const Position* pos, Move move) {
    if (move.flags & (MOVE_FLAG_EN_PASSANT | MOVE_FLAG_PROMOTION)) return false;
    const Side us = pos->side_to_move;
    const Side them = us == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    PieceType attacker;
    PieceType victim;
    if (!position_piece_at(pos, move.from, nullptr, &attacker) ||
        !position_piece_at(pos, move.to, nullptr, &victim) || attacker == PIECE_KING) return false;
    Position next = *pos;
    exchange_capture(next, us, attacker, attacker, victim, move.from, move.to);
    return recapture_gain(next, them, attacker, move.to) > g_capture_values[victim];
}

static int16_t* capture_history(SearchContext& ctx, const Position& position, Move move) {
    if (!(move.flags & MOVE_FLAG_CAPTURE)) return nullptr;
    PieceType moving;
    PieceType victim = PIECE_PAWN;
    if (!position_piece_at(&position, move.from, nullptr, &moving) ||
        (!(move.flags & MOVE_FLAG_EN_PASSANT) && !position_piece_at(&position, move.to, nullptr, &victim)))
        return nullptr;
    return &ctx.captures[position.side_to_move][moving][move.to][victim];
}

static int update_history(int current, int bonus) {
    constexpr int bound = 8000;
    const int weight = std::clamp(bonus, -bound, bound);
    return current + weight - current * std::abs(weight) / bound;
}

/* Scores one move for ordering with TT move, MVV/LVA, killers and history. */
static int score_move(const Position* pos, Move move, Move tt_move, SearchContext* ctx, int ply, bool qsearch) {
    int score = 0;
    bool is_capture = (move.flags & MOVE_FLAG_CAPTURE) != 0U;
    bool is_promo = (move.flags & MOVE_FLAG_PROMOTION) != 0U;

    if (move_same(move, tt_move)) return 1000000;

    if (is_capture) {
        const int capture = score_capture(pos, move);
        score += !qsearch && losing_exchange(pos, move) ? -2000 + capture / 16 : 10000 + capture;
        if (ctx->limits.experimental_history) {
            if (const auto* history = capture_history(*ctx, *pos, move)) score += *history / 16;
        }
    }

    if (is_promo) {
        score += 9000 + g_capture_values[move.promotion == PIECE_NONE ? static_cast<int>(PIECE_QUEEN) : move.promotion];
    }

    if (!qsearch && (move.flags & (MOVE_FLAG_KING_CASTLE | MOVE_FLAG_QUEEN_CASTLE)) != 0U) {
        score += 2200;
    }

    if (!qsearch && !is_capture && !is_promo && ply >= 0 && ply < MAX_SEARCH_PLY) {
        if (move_same(move, ctx->killer_moves[ply][0])) {
            score += 7000;
        } else if (move_same(move, ctx->killer_moves[ply][1])) {
            score += 6500;
        }

        const Move previous = ctx->preceding[ply];
        if (ctx->limits.experimental_history && previous.from != previous.to &&
            move_same(move, ctx->replies[pos->side_to_move][previous.to]))
            score += 4500;
        score += ctx->history[pos->side_to_move][move.from][move.to];
    }

    return score;
}

/* Orders moves by score in descending order (insertion sort fits small lists). */
static void sort_moves(const Position* pos,
                       MoveList* list,
                       Move tt_move,
                       SearchContext* ctx,
                       int ply,
                       bool qsearch) {
    for (int i = 0; i < list->count; ++i) {
        list->moves[i].score = score_move(pos, list->moves[i], tt_move, ctx, ply, qsearch);
    }

    for (int i = 1; i < list->count; ++i) {
        Move key = list->moves[i];
        int j = i - 1;

        while (j >= 0 && list->moves[j].score < key.score) {
            list->moves[j + 1] = list->moves[j];
            j--;
        }

        list->moves[j + 1] = key;
    }
}

// Search the legal TT move without first scoring the remaining move list.
// Otherwise select the best remaining move only when search asks for it.
class MovePicker {
public:
    MovePicker(const Position& position, MoveList& moves, Move tt_move, SearchContext& ctx, int ply)
        : position_(position), moves_(moves), tt_move_(tt_move), ctx_(ctx), ply_(ply) {}

    Move next(int index)
    {
        auto* const end = moves_.moves + moves_.count;
        if (index == 0 && tt_move_.from != tt_move_.to) {
            auto* const legal = std::find_if(moves_.moves, end, [&](Move move) { return move_same(move, tt_move_); });
            if (legal != end) {
                std::rotate(moves_.moves, legal, legal + 1);
                return moves_.moves[0];
            }
        }
        auto* const first = moves_.moves + index;
        if (!scored_) {
            scored_ = true;
            for (auto* move = first; move != end; ++move) {
                const bool tactical = move->flags & (MOVE_FLAG_CAPTURE | MOVE_FLAG_PROMOTION);
                int score = score_move(&position_, *move, Move{}, &ctx_, ply_, false);
                if (tactical) score += score >= 0 ? 20000 : -20000;
                move->score = score;
            }
        }
        auto* const highest = std::max_element(first, end, [](Move a, Move b) { return a.score < b.score; });
        std::rotate(first, highest, highest + 1);
        return *first;
    }

private:
    const Position& position_;
    MoveList& moves_;
    const Move tt_move_;
    SearchContext& ctx_;
    const int ply_;
    bool scored_ = false;
};

/* Looks up previous-iteration root score for one move (or -INF when unknown). */
static int root_score_for_move(const MoveList* root_moves, const int root_scores[MAX_MOVES], Move move) {
    for (int i = 0; i < root_moves->count; ++i) {
        if (move_same(root_moves->moves[i], move)) {
            return root_scores[i];
        }
    }
    return -INF_SCORE;
}

/* Reorders already-scored root moves using previous-depth scores first. */
static void sort_root_moves_by_previous_scores(MoveList* depth_moves,
                                               const MoveList* root_moves,
                                               const int root_scores[MAX_MOVES]) {
    for (int i = 1; i < depth_moves->count; ++i) {
        Move key = depth_moves->moves[i];
        int key_prev = root_score_for_move(root_moves, root_scores, key);
        int j = i - 1;

        while (j >= 0) {
            int cur_prev = root_score_for_move(root_moves, root_scores, depth_moves->moves[j]);
            if (cur_prev >= key_prev) {
                break;
            }
            depth_moves->moves[j + 1] = depth_moves->moves[j];
            j--;
        }

        depth_moves->moves[j + 1] = key;
    }
}

/* True when king already reached classical castled squares. */
static bool side_is_castled(const Position* pos, Side side) {
    Bitboard king = pos->pieces[side][PIECE_KING];
    if (side == SIDE_WHITE) {
        return (king & (bb_square(6) | bb_square(2))) != 0ULL;
    }
    return (king & (bb_square(62) | bb_square(58))) != 0ULL;
}

static int king_distance(int a, int b) {
    const int files = abs((a % 8) - (b % 8));
    const int ranks = abs((a / 8) - (b / 8));
    return files > ranks ? files : ranks;
}

static PawnFeatures analyze_pawns(const Position& position, Side side) {
    const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const auto own = position.pieces[side][PIECE_PAWN];
    const auto enemy = position.pieces[other][PIECE_PAWN];
    PawnFeatures features{};
    Bitboard scan = own;
    for (int file = 0; file < 8; ++file) {
        const int count = bit_count(own & file_mask(file));
        if (count > 1) features.score -= 14 * (count - 1);
    }
    while (scan) {
        const int square = pop_lsb(&scan);
        const int file = square & 7;
        const int rank = square >> 3;
        const auto adjacent = (file ? file_mask(file - 1) : 0) | (file < 7 ? file_mask(file + 1) : 0);
        const auto column = file_mask(file);
        const auto ahead = side == SIDE_WHITE ? ~UINT64_C(0) << (8 * (rank + 1))
                                              : (UINT64_C(1) << (8 * rank)) - 1;
        if (!(own & adjacent)) features.score -= 11;
        if (engine_get_pawn_attacks(other, square) & own) {
            features.supported |= bb_square(square);
            features.score += 4;
        }
        if (!(own & column & ahead) && !(enemy & (column | adjacent) & ahead)) {
            features.passed |= bb_square(square);
            const int advance = side == SIDE_WHITE ? rank : 7 - rank;
            features.score += 18 + advance * 8;
        }
    }
    return features;
}

static PawnEntry pawn_features(const Position& position, SearchContext* ctx) {
    const auto white = position.pieces[SIDE_WHITE][PIECE_PAWN];
    const auto black = position.pieces[SIDE_BLACK][PIECE_PAWN];
    if (!ctx) return {{white, black}, {analyze_pawns(position, SIDE_WHITE), analyze_pawns(position, SIDE_BLACK)}};
    if (!ctx->pawn_cache) ctx->pawn_cache = std::make_unique<PawnEntry[]>(pawn_cache_entries);
    auto& entry = ctx->pawn_cache[position.pawn_key & (pawn_cache_entries - 1)];
    if (entry.pawns[SIDE_WHITE] != white || entry.pawns[SIDE_BLACK] != black) {
        entry = {{white, black}, {analyze_pawns(position, SIDE_WHITE), analyze_pawns(position, SIDE_BLACK)}};
    }
    return entry;
}

static int passed_pawn_endgame(const Position& position, Side side, const PawnFeatures& features) {
    if (!features.passed) return 0;
    const auto them = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    const int own_king = engine_find_king_square(&position, side);
    const int enemy_king = engine_find_king_square(&position, them);
    if (own_king < 0 || enemy_king < 0) return 0;
    int score = 0;
    auto passed = features.passed;
    while (passed) {
        const int square = pop_lsb(&passed);
        const int advance = side == SIDE_WHITE ? square / 8 : 7 - square / 8;
        if (advance < 3) continue;
        const int next = square + (side == SIDE_WHITE ? 8 : -8);
        score += advance * (king_distance(enemy_king, next) - king_distance(own_king, next));
        if (position.all_occupied & bb_square(next)) score -= advance * 3;
        if (features.supported & bb_square(square)) score += advance * 3;
        const auto behind = side == SIDE_WHITE ? bb_square(square) - 1 : ~(bb_square(square) - 1);
        const auto ray = engine_get_rook_attacks(square, position.all_occupied) & file_mask(square & 7) & behind;
        if (ray & position.pieces[side][PIECE_ROOK]) score += 14;
        if (ray & position.pieces[them][PIECE_ROOK]) score -= 14;
    }
    return score;
}

/* Piece activity and rook file-quality evaluation for one side. */
static int mobility_score(const Position* pos, Side side) {
    Side them = (side == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    Bitboard own = pos->occupied[side];
    int score = 0;
    Bitboard bb;

    bb = pos->pieces[side][PIECE_KNIGHT];
    while (bb != 0ULL) {
        int sq = pop_lsb(&bb);
        score += bit_count(engine_get_knight_attacks(sq) & ~own) * 4;
    }

    bb = pos->pieces[side][PIECE_BISHOP];
    while (bb != 0ULL) {
        int sq = pop_lsb(&bb);
        score += bit_count(engine_get_bishop_attacks(sq, pos->all_occupied) & ~own) * 4;
    }

    bb = pos->pieces[side][PIECE_ROOK];
    while (bb != 0ULL) {
        int sq = pop_lsb(&bb);
        Bitboard mask = file_mask(sq & 7);

        score += bit_count(engine_get_rook_attacks(sq, pos->all_occupied) & ~own) * 2;

        if ((pos->pieces[side][PIECE_PAWN] & mask) == 0ULL) {
            score += ((pos->pieces[them][PIECE_PAWN] & mask) == 0ULL) ? 18 : 9;
        }
    }

    bb = pos->pieces[side][PIECE_QUEEN];
    while (bb != 0ULL) {
        int sq = pop_lsb(&bb);
        Bitboard attacks = engine_get_bishop_attacks(sq, pos->all_occupied) |
                           engine_get_rook_attacks(sq, pos->all_occupied);
        score += bit_count(attacks & ~own);
    }

    return score;
}

/* King safety and castling incentives for one side. */
static int king_safety_score(const Position* pos, Side side, int phase) {
    Side them = (side == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    int king_sq = engine_find_king_square(pos, side);
    int score = 0;

    if (king_sq < 0) {
        return 0;
    }

    if (side_is_castled(pos, side)) {
        score += 52;
    } else {
        bool rights = false;
        if (side == SIDE_WHITE) {
            rights = (pos->castling_rights & (CASTLE_WHITE_KING | CASTLE_WHITE_QUEEN)) != 0U;
            if (king_sq == 4 || king_sq == 3 || king_sq == 5) {
                score -= 24;
            }
        } else {
            rights = (pos->castling_rights & (CASTLE_BLACK_KING | CASTLE_BLACK_QUEEN)) != 0U;
            if (king_sq == 60 || king_sq == 59 || king_sq == 61) {
                score -= 24;
            }
        }

        if (rights) {
            score += 6;
        } else {
            score -= 34;
        }
    }

    {
        Bitboard pawns = pos->pieces[side][PIECE_PAWN];
        int file = king_sq & 7;
        int rank = king_sq >> 3;
        int shield_rank = rank + ((side == SIDE_WHITE) ? 1 : -1);

        for (int df = -1; df <= 1; ++df) {
            int f = file + df;
            if (f < 0 || f > 7 || shield_rank < 0 || shield_rank > 7) {
                continue;
            }

            if ((pawns & bb_square(shield_rank * 8 + f)) != 0ULL) {
                score += 7;
            } else {
                score -= 9;
            }
        }
    }

    {
        Bitboard zone = engine_get_king_attacks(king_sq) | bb_square(king_sq);
        int attackers = 0;
        Bitboard bb_attackers;

        bb_attackers = pos->pieces[them][PIECE_PAWN];
        while (bb_attackers != 0ULL) {
            int sq = pop_lsb(&bb_attackers);
            if ((engine_get_pawn_attacks(them, sq) & zone) != 0ULL) {
                attackers++;
            }
        }

        bb_attackers = pos->pieces[them][PIECE_KNIGHT];
        while (bb_attackers != 0ULL) {
            int sq = pop_lsb(&bb_attackers);
            if ((engine_get_knight_attacks(sq) & zone) != 0ULL) {
                attackers++;
            }
        }

        bb_attackers = pos->pieces[them][PIECE_BISHOP];
        while (bb_attackers != 0ULL) {
            int sq = pop_lsb(&bb_attackers);
            if ((engine_get_bishop_attacks(sq, pos->all_occupied) & zone) != 0ULL) {
                attackers++;
            }
        }

        bb_attackers = pos->pieces[them][PIECE_ROOK];
        while (bb_attackers != 0ULL) {
            int sq = pop_lsb(&bb_attackers);
            if ((engine_get_rook_attacks(sq, pos->all_occupied) & zone) != 0ULL) {
                attackers++;
            }
        }

        bb_attackers = pos->pieces[them][PIECE_QUEEN];
        while (bb_attackers != 0ULL) {
            int sq = pop_lsb(&bb_attackers);
            Bitboard attacks = engine_get_bishop_attacks(sq, pos->all_occupied) |
                               engine_get_rook_attacks(sq, pos->all_occupied);
            if ((attacks & zone) != 0ULL) {
                attackers++;
            }
        }

        score -= attackers * ((phase >= 14) ? 11 : 6);
    }

    return score;
}

/* Penalizes tactically loose pieces (attacked and weakly defended). */
static int piece_safety_score(const Position* pos, Side side) {
    Side them = (side == SIDE_WHITE) ? SIDE_BLACK : SIDE_WHITE;
    int score = 0;

    for (int piece = PIECE_PAWN; piece <= PIECE_QUEEN; ++piece) {
        Bitboard bb = pos->pieces[side][piece];

        while (bb != 0ULL) {
            int sq = pop_lsb(&bb);
            bool attacked = engine_is_square_attacked(pos, sq, them);
            bool defended = engine_is_square_attacked(pos, sq, side);

            if (!attacked) {
                continue;
            }

            if (!defended) {
                score -= g_capture_values[piece] / 5;
            } else {
                score -= g_capture_values[piece] / 10;
            }
        }
    }

    return score;
}

/* Opening development incentives to improve early move choices. */
static int opening_development_score(const Position* pos, Side side, int phase) {
    int score = 0;
    int undeveloped = 0;
    bool queen_moved = false;

    if (phase < 12) {
        return 0;
    }

    if (side == SIDE_WHITE) {
        if ((pos->pieces[side][PIECE_KNIGHT] & bb_square(1)) != 0ULL) {
            undeveloped++;
            score -= 11;
        }
        if ((pos->pieces[side][PIECE_KNIGHT] & bb_square(6)) != 0ULL) {
            undeveloped++;
            score -= 11;
        }
        if ((pos->pieces[side][PIECE_BISHOP] & bb_square(2)) != 0ULL) {
            undeveloped++;
            score -= 9;
        }
        if ((pos->pieces[side][PIECE_BISHOP] & bb_square(5)) != 0ULL) {
            undeveloped++;
            score -= 9;
        }
        if ((pos->pieces[side][PIECE_PAWN] & bb_square(11)) == 0ULL) {
            score += 4;
        }
        if ((pos->pieces[side][PIECE_PAWN] & bb_square(12)) == 0ULL) {
            score += 6;
        }
        queen_moved = (pos->pieces[side][PIECE_QUEEN] & bb_square(3)) == 0ULL;
    } else {
        if ((pos->pieces[side][PIECE_KNIGHT] & bb_square(57)) != 0ULL) {
            undeveloped++;
            score -= 11;
        }
        if ((pos->pieces[side][PIECE_KNIGHT] & bb_square(62)) != 0ULL) {
            undeveloped++;
            score -= 11;
        }
        if ((pos->pieces[side][PIECE_BISHOP] & bb_square(58)) != 0ULL) {
            undeveloped++;
            score -= 9;
        }
        if ((pos->pieces[side][PIECE_BISHOP] & bb_square(61)) != 0ULL) {
            undeveloped++;
            score -= 9;
        }
        if ((pos->pieces[side][PIECE_PAWN] & bb_square(51)) == 0ULL) {
            score += 4;
        }
        if ((pos->pieces[side][PIECE_PAWN] & bb_square(52)) == 0ULL) {
            score += 6;
        }
        queen_moved = (pos->pieces[side][PIECE_QUEEN] & bb_square(59)) == 0ULL;
    }

    if (queen_moved && undeveloped >= 3) {
        score -= 12;
    }

    return score;
}

static bool exact_kpk_score(const Position* pos, int& score) {
    Side pawn_side;
    const int distance = kpk::distance(*pos, pawn_side);
    if (distance < 0 || (distance > 0 && pos->halfmove_clock + distance >= 100)) return false;
    score = distance == 0 ? 0 : (pos->side_to_move == pawn_side ? 1 : -1) * (10000 - distance);
    return true;
}

static int conversion_bonus(const Position* pos, Side side) {
    const Side defender = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    if (pos->occupied[defender] != pos->pieces[defender][PIECE_KING] ||
        !(pos->pieces[side][PIECE_ROOK] | pos->pieces[side][PIECE_QUEEN])) return 0;
    const int king = engine_find_king_square(pos, side);
    const int target = engine_find_king_square(pos, defender);
    if (king < 0 || target < 0) return 0;
    const int file = target % 8;
    const int rank = target / 8;
    const int file_edge = file < 4 ? file : 7 - file;
    const int rank_edge = rank < 4 ? rank : 7 - rank;
    const int edge = file_edge < rank_edge ? file_edge : rank_edge;
    return (3 - edge) * 28 + (7 - king_distance(king, target)) * 14;
}

/* Blend MG/EG PST-evaluation and convert to side-to-move perspective. */
static int evaluate_for_side(const Position* pos, SearchContext* ctx = nullptr,
                             EvaluationTrace* trace = nullptr) {
    int mg = pos->evaluation_mg;
    int eg = pos->evaluation_eg;
    const int phase = std::min(24, pos->phase);
    const auto pawns = pawn_features(*pos, ctx);
    if (trace) {
        *trace = {};
        trace->phase = phase;
        trace->middlegame[0] = mg;
        trace->endgame[0] = eg;
    }
    for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
        const int sign = side == SIDE_WHITE ? 1 : -1;
        const bool pair = bit_count(pos->pieces[side][PIECE_BISHOP]) >= 2;
        const auto& pawn = pawns.features[side];
        const int passed = passed_pawn_endgame(*pos, side, pawn);
        const int mobility = mobility_score(pos, side);
        const int king = king_safety_score(pos, side, phase);
        const int safety = piece_safety_score(pos, side);
        const int development = opening_development_score(pos, side, phase);
        const int conversion = conversion_bonus(pos, side);
        const int endgame_king = phase >= 6 ? king / 2 : 0;

        mg += sign * ((pair ? 35 : 0) + pawn.score + mobility + king + safety + development);
        eg += sign * ((pair ? 45 : 0) + pawn.score + passed + mobility + endgame_king + safety + conversion);
        if (trace) {
            const int mid_terms[] = {0, pair ? 35 : 0, pawn.score, 0, mobility, king, safety, development, 0};
            const int end_terms[] = {0, pair ? 45 : 0, pawn.score, passed, mobility, endgame_king, safety, 0, conversion};
            for (int i = 1; i < EngineEvaluationTerms; ++i) {
                trace->middlegame[i] += sign * mid_terms[i];
                trace->endgame[i] += sign * end_terms[i];
            }
        }
    }

    int score_white = (mg * phase + eg * (24 - phase)) / 24;
    score_white += pos->side_to_move == SIDE_WHITE ? 10 : -10;
    score_white = std::clamp(score_white, -6000, 6000);
    if (trace) trace->score_white = score_white;
    return pos->side_to_move == SIDE_WHITE ? score_white : -score_white;
}

bool engine_trace_evaluation(const Position& position, EvaluationTrace& trace) {
    if (!position_is_playable(&position)) return false;
    evaluate_for_side(&position, nullptr, &trace);
    return true;
}

/* Lightweight killer/history update after quiet beta cutoff. */
static void update_cutoff_heuristics(SearchContext* ctx,
                                     const Position* pos,
                                     Move move,
                                     const Move quiet_tried[64],
                                     int quiet_count,
                                     int depth,
                                     int ply) {
    if (ply < 0 || ply >= MAX_SEARCH_PLY) return;
    const bool experimental = ctx->limits.experimental_history;
    const int bonus = experimental ? std::min(1400, 3 * depth * depth) : std::max(1, depth * depth);
    if (move.flags & MOVE_FLAG_CAPTURE) {
        if (experimental) {
            if (auto* capture = capture_history(*ctx, *pos, move))
                *capture = static_cast<int16_t>(update_history(*capture, bonus));
        }
        return;
    }
    if (move.flags & MOVE_FLAG_PROMOTION) return;

    if (!move_same(move, ctx->killer_moves[ply][0])) {
        ctx->killer_moves[ply][1] = ctx->killer_moves[ply][0];
        ctx->killer_moves[ply][0] = move;
    }

    const auto side = pos->side_to_move;
    const Move previous = ctx->preceding[ply];
    if (experimental && previous.from != previous.to) ctx->replies[side][previous.to] = move;
    int& best = ctx->history[side][move.from][move.to];
    best = experimental ? update_history(best, bonus) : std::min(8000, best + bonus);

    for (int i = 0; i < quiet_count; ++i) {
        const auto tried = quiet_tried[i];
        if (move_same(tried, move)) continue;
        int& history = ctx->history[side][tried.from][tried.to];
        const int malus = bonus / 2 + 1;
        history = experimental ? update_history(history, -malus) : std::max(-8000, history - malus);
    }
}

static int quiescence(const Position* pos, int alpha, int beta, int ply, int qdepth, SearchContext* ctx);

/* Negamax with alpha-beta, TT, PVS, LMR, repetition and 50-move draw handling. */
static int negamax(const Position* pos, int depth, int alpha, int beta, int ply, SearchContext* ctx,
                   int extensions_left = MaxCheckExtensions) {
    int alpha_orig;
    int beta_orig;
    int result = 0;
    bool pushed = false;
    const TTEntry* entry;
    Move tt_move{};
    bool in_check;
    int16_t* correction = nullptr;
    int raw_eval = 0, static_eval = 0;
    bool best_quiet = false;
    int best_score = -INF_SCORE;
    Move best_move{};
    MoveList moves;
    Move quiet_tried[64];
    int quiet_count = 0;

    if (ctx->pv) ctx->pv[ply].length = 0;
    if (search_should_stop(ctx)) {
        return 0;
    }

    if (alpha < (-MATE_SCORE + ply)) {
        alpha = -MATE_SCORE + ply;
    }
    if (beta > (MATE_SCORE - ply - 1)) {
        beta = MATE_SCORE - ply - 1;
    }
    if (alpha >= beta) {
        return alpha;
    }

    if (depth <= 0)
        return quiescence(pos, alpha, beta, ply, 0, ctx);
    ++ctx->nodes;
    ++ctx->stats.normal_nodes;
    ctx->stats.seldepth = std::max(ctx->stats.seldepth, ply);

    in_check = engine_in_check(pos, pos->side_to_move);
    generate_legal_moves(pos, &moves);
    if (moves.count == 0) return in_check ? (-MATE_SCORE + ply) : 0;
    const int repeat_count = repetitions(ctx, pos);
    if ((!ctx->null_ancestor && pos->halfmove_clock >= 150) || repeat_count >= 5 ||
        engine_dead_material(pos)) return 0;
    const bool may_claim = !ctx->null_ancestor && (pos->halfmove_clock >= 100 || repeat_count >= 3);
    if (may_claim && beta <= 0) return 0;
    if (may_claim && alpha < 0) alpha = 0;
    int exact;
    if (!ctx->null_ancestor && repeat_count == 1 && ctx->limits.use_kpk && exact_kpk_score(pos, exact)) {
        ++ctx->stats.tablebase_hits;
        return may_claim && exact < 0 ? 0 : exact;
    }

    alpha_orig = alpha;
    beta_orig = beta;
    const auto key = search_key(pos, ctx) ^
        (uint64_t(MaxCheckExtensions - extensions_left) * UINT64_C(0xd6e8feb86659fd93));
    const bool reference = ctx->limits.reference_search;
    const bool selective = ctx->limits.use_selectivity && !reference && !ctx->verifying_null &&
        !in_check && beta == alpha + 1 && alpha > -MATE_BOUND && beta < MATE_BOUND && rich_middlegame(pos);
    if (!reference && ctx->limits.use_selectivity && in_check) {
        if (ctx->limits.bounded_check_extensions) {
            if (moves.count <= 2 && extensions_left > 0) {
                ++depth;
                --extensions_left;
                ++ctx->stats.check_extensions;
                ctx->stats.max_check_extensions = std::max(ctx->stats.max_check_extensions,
                                                           MaxCheckExtensions - extensions_left);
            }
        } else if (depth < SEARCH_MAX_DEPTH + 2) {
            ++depth;
            ++ctx->stats.check_extensions;
        }
    }

    if (ply >= MAX_SEARCH_PLY - 1) {
        return evaluate_for_side(pos, ctx);
    }

    if (ctx->path_len < MAX_HISTORY_PLY) {
        push_position(ctx, pos->zobrist_key);
        pushed = true;
    }

    entry = reference ? nullptr : probe(*ctx, pos->zobrist_key, key, &tt_move);
    ctx->stats.tt_probes += !reference;
    if (entry) {
        ++ctx->stats.tt_hits;
        const int tt_score = score_from_tt(entry->score, ply);
        if (!ctx->null_ancestor && !ctx->verifying_null && (!ctx->pv || beta == alpha + 1) && entry->depth >= depth &&
            (entry->flag == TT_FLAG_EXACT ||
             (entry->flag == TT_FLAG_LOWER && tt_score >= beta) ||
             (entry->flag == TT_FLAG_UPPER && tt_score <= alpha))) {
            ++ctx->stats.tt_cutoffs;
            result = tt_score;
            goto cleanup;
        }
    }

    raw_eval = static_eval = evaluate_for_side(pos, ctx);
    if (ctx->pawn_corrections && !reference && ctx->limits.use_selectivity && !in_check &&
        !ctx->null_ancestor && !ctx->verifying_null && !may_claim && pos->halfmove_clock < 80) {
        const auto bucket = pos->pawn_key & (correction_entries - 1);
        correction = &ctx->pawn_corrections[pos->side_to_move * correction_entries + bucket];
        if (selective) static_eval += *correction / CorrectionScale;
    }

    if (selective && depth <= 2) {
        const int margin = 130 * depth;
        if (static_eval - margin >= beta) {
            result = static_eval - margin;
            goto cleanup;
        }
    }

    if (selective && depth >= 4 && !ctx->null_ancestor &&
        pos->halfmove_clock < 80 && static_eval >= beta + 70) {
        const auto us = pos->side_to_move;
        const auto pieces = pos->occupied[us] & ~(pos->pieces[us][PIECE_PAWN] | pos->pieces[us][PIECE_KING]);
        const bool verify = ctx->limits.verified_null;
        if (!verify || bit_count(pieces) >= 2) {
            Position null_pos = *pos;
            const int reduction = verify
                ? std::min(depth - 2, 2 + depth / 6 + std::min((static_eval - beta) / 180, 2))
                : 2 + (depth >= 7);
            position_state::make_null(null_pos);
            ++ctx->stats.null_attempts;
            ctx->preceding[ply + 1] = {};
            ++ctx->null_ancestor;
            const int score = -negamax(&null_pos, depth - 1 - reduction, -beta, -beta + 1,
                                       ply + 1, ctx, extensions_left);
            --ctx->null_ancestor;
            if (ctx->stop) goto cleanup;
            if (score >= beta) {
                int confirmation = beta;
                if (verify && depth >= 7) {
                    // This is the same real position, before it was added to the search path.
                    ctx->path_len -= pushed;
                    ++ctx->stats.null_verifications;
                    ctx->verifying_null = true;
                    confirmation = negamax(pos, depth - reduction, beta - 1, beta, ply, ctx, extensions_left);
                    ctx->verifying_null = false;
                    if (ctx->pv) ctx->pv[ply].length = 0;
                    if (pushed) push_position(ctx, pos->zobrist_key);
                    if (ctx->stop) goto cleanup;
                    ctx->stats.null_refutations += confirmation < beta;
                }
                if (confirmation >= beta) {
                    ++ctx->stats.null_cutoffs;
                    result = beta;
                    goto cleanup;
                }
            }
        }
    }

    {
        MovePicker picker(*pos, moves, tt_move, *ctx, ply);
        best_move = moves.moves[0];
        if (may_claim) best_score = 0;

        for (int i = 0; i < moves.count; ++i) {
            Move move = picker.next(i);
            Position next = *pos;
            int child_depth = depth - 1;
            int score;
            bool tactical = ((move.flags & MOVE_FLAG_CAPTURE) != 0U) || ((move.flags & MOVE_FLAG_PROMOTION) != 0U);
            bool quiet_non_castle = !tactical &&
                (move.flags & (MOVE_FLAG_KING_CASTLE | MOVE_FLAG_QUEEN_CASTLE)) == 0U;
            bool gives_check;

            if (!engine_apply_move(&next, move)) {
                continue;
            }

            gives_check = engine_in_check(&next, next.side_to_move);

            if (selective && !gives_check && quiet_non_castle && i > 0) {
                if (depth <= 2) {
                    int lmp_threshold = 8 + (depth * depth);
                    int futility_margin = 140 * depth + ((i >= 8) ? 50 : 0);

                    if (i >= lmp_threshold) {
                        continue;
                    }
                    if (static_eval + futility_margin <= alpha) {
                        continue;
                    }
                }
            }

            if (selective &&
                !gives_check &&
                quiet_non_castle &&
                depth >= 5 &&
                i >= 4) {
                int reduction = 1;
                if (depth >= 9) {
                    reduction++;
                }
                if (i >= 10) {
                    reduction++;
                }

                ++ctx->stats.lmr_reductions;
                child_depth -= reduction;
                if (child_depth < 1) {
                    child_depth = 1;
                }
            }

            ctx->preceding[ply + 1] = move;
            if (reference) {
                score = -negamax(&next, child_depth, -INF_SCORE, INF_SCORE, ply + 1, ctx, extensions_left);
            } else if (i == 0) {
                score = -negamax(&next, child_depth, -beta, -alpha, ply + 1, ctx, extensions_left);
            } else {
                score = -negamax(&next, child_depth, -alpha - 1, -alpha, ply + 1, ctx, extensions_left);
                if (!ctx->stop && score > alpha && score < beta) {
                    ctx->stats.lmr_researches += child_depth != depth - 1;
                    score = -negamax(&next, depth - 1, -beta, -alpha, ply + 1, ctx, extensions_left);
                } else if (!ctx->stop && child_depth != (depth - 1) && score > alpha) {
                    ++ctx->stats.lmr_researches;
                    score = -negamax(&next, depth - 1, -beta, -alpha, ply + 1, ctx, extensions_left);
                }
            }

            if (ctx->stop) {
                result = 0;
                goto cleanup;
            }

            if (quiet_non_castle && quiet_count < (int)(sizeof(quiet_tried) / sizeof(quiet_tried[0]))) {
                quiet_tried[quiet_count++] = move;
            }

            if (score > best_score) {
                best_score = score;
                best_move = move;
                best_quiet = quiet_non_castle && !gives_check;
            }

            if (score > alpha) {
                if (ctx->pv) ctx->pv[ply] = prepend_move(move, ctx->pv[ply + 1], ply);
                alpha = score;
            }

            if (alpha >= beta) {
                ++ctx->stats.beta_cutoffs;
                ctx->stats.first_move_cutoffs += i == 0;
                ctx->stats.cutoff_move_index_sum += i;
                update_cutoff_heuristics(ctx, pos, move, quiet_tried, quiet_count, depth, ply);
                break;
            }
        }
    }

    {
        const auto bound = best_score <= alpha_orig ? TT_FLAG_UPPER
            : best_score >= beta_orig ? TT_FLAG_LOWER : TT_FLAG_EXACT;
        if (correction && depth >= 3 && best_quiet && best_score != 0 && std::abs(best_score) < 9000 &&
            (bound == TT_FLAG_EXACT || (bound == TT_FLAG_LOWER && best_score > static_eval))) {
            const int target = std::clamp(best_score - raw_eval, -MaxCorrectionCp, MaxCorrectionCp) * CorrectionScale;
            const int weight = std::min(depth, 16);
            *correction = static_cast<int16_t>((*correction * (64 - weight) + target * weight) / 64);
            ++ctx->stats.correction_samples;
            ctx->stats.max_correction_cp = std::max(ctx->stats.max_correction_cp,
                                                    std::abs(*correction) / CorrectionScale);
        }
        if (!reference && !ctx->null_ancestor && !ctx->verifying_null)
            store(*ctx, pos->zobrist_key, key, best_move, score_to_tt(best_score, ply), depth, bound);
    }

    result = best_score;

cleanup:
    if (pushed && ctx->path_len > 0) {
        ctx->path_len--;
    }
    return result;
}

static bool quiet_gives_check(const Position& position, Move move, int king) {
    const auto side = position.side_to_move;
    const auto occupied = (position.all_occupied & ~bb_square(move.from)) | bb_square(move.to);
    if (engine_attackers_to(&position, king, occupied, side)) return true;

    PieceType piece;
    if (!position_piece_at(&position, move.from, nullptr, &piece)) return false;
    const auto to = bb_square(move.to);
    switch (piece) {
    case PIECE_PAWN: {
        const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
        return (engine_get_pawn_attacks(other, king) & to) != 0;
    }
    case PIECE_KNIGHT: return (engine_get_knight_attacks(king) & to) != 0;
    case PIECE_BISHOP: return (engine_get_bishop_attacks(king, occupied) & to) != 0;
    case PIECE_ROOK: return (engine_get_rook_attacks(king, occupied) & to) != 0;
    case PIECE_QUEEN:
        return ((engine_get_bishop_attacks(king, occupied) | engine_get_rook_attacks(king, occupied)) & to) != 0;
    default: return false;
    }
}

/* Quiescence search to stabilize tactical leaf evaluations. */
static int quiescence(const Position* pos, int alpha, int beta, int ply, int qdepth, SearchContext* ctx) {
    int result = 0;
    bool pushed = false;
    bool in_check;
    MoveList moves;
    int stand_pat;
    int best_score;
    Move tt_move{};

    if (ctx->pv) ctx->pv[ply].length = 0;
    if (search_should_stop(ctx)) {
        return 0;
    }

    ++ctx->nodes;
    ++ctx->stats.qnodes;
    ctx->stats.seldepth = std::max(ctx->stats.seldepth, ply);
    in_check = engine_in_check(pos, pos->side_to_move);
    const int repeat_count = repetitions(ctx, pos);
    const bool may_claim = !ctx->null_ancestor && (pos->halfmove_clock >= 100 || repeat_count >= 3);
    int exact = 0;
    const bool forced_draw = (!ctx->null_ancestor && pos->halfmove_clock >= 150) || repeat_count >= 5 ||
                             engine_dead_material(pos) || (may_claim && beta <= 0);
    const bool table_score = !ctx->null_ancestor && repeat_count == 1 &&
                             ctx->limits.use_kpk && exact_kpk_score(pos, exact);
    stand_pat = in_check ? -INF_SCORE : evaluate_for_side(pos, ctx);
    if (forced_draw || table_score || stand_pat >= beta || ply >= MAX_SEARCH_PLY - 1) {
        if (!engine_has_legal_move(pos)) return in_check ? -MATE_SCORE + ply : 0;
        if (forced_draw) return 0;
        if (table_score) {
            ++ctx->stats.tablebase_hits;
            return may_claim && exact < 0 ? 0 : exact;
        }
        return in_check ? evaluate_for_side(pos, ctx) : stand_pat;
    }

    if (!in_check && qdepth >= 2) {
        generate_tactical_moves(pos, &moves);
        if (!moves.count && !engine_has_legal_move(pos)) return 0;
    } else {
        generate_legal_moves(pos, &moves);
        if (!moves.count) return in_check ? -MATE_SCORE + ply : 0;
    }

    if (ctx->path_len < MAX_HISTORY_PLY) {
        push_position(ctx, pos->zobrist_key);
        pushed = true;
    }

    best_score = may_claim && stand_pat < 0 ? 0 : stand_pat;
    if (best_score > alpha) alpha = best_score;

    sort_moves(pos, &moves, tt_move, ctx, ply, true);
    const int enemy_king = engine_find_king_square(pos, pos->side_to_move == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE);

    for (int i = 0; i < moves.count; ++i) {
        Move move = moves.moves[i];
        Position next = *pos;
        int score;
        bool tactical = ((move.flags & MOVE_FLAG_CAPTURE) != 0U) ||
                        ((move.flags & MOVE_FLAG_PROMOTION) != 0U);

        if (!in_check && !tactical &&
            (qdepth >= 2 || (move.flags & (MOVE_FLAG_KING_CASTLE | MOVE_FLAG_QUEEN_CASTLE)) ||
             !quiet_gives_check(*pos, move, enemy_king))) continue;

        if (!engine_apply_move(&next, move)) continue;

        score = -quiescence(&next, -beta, -alpha, ply + 1, qdepth + 1, ctx);
        if (ctx->stop) {
            result = 0;
            goto cleanup;
        }

        if (score > best_score) {
            best_score = score;
        }
        if (score > alpha) {
            if (ctx->pv) ctx->pv[ply] = prepend_move(move, ctx->pv[ply + 1], ply);
            alpha = score;
        }
        if (alpha >= beta) {
            break;
        }
    }

    result = best_score;

cleanup:
    if (pushed && ctx->path_len > 0) {
        ctx->path_len--;
    }
    return result;
}

struct ChessEngine::State {
    std::mutex mutex;
    std::vector<TTBucket> table;
    uint8_t generation = 1;
};

ChessEngine::ChessEngine() : state_(std::make_unique<State>()) {}
ChessEngine::~ChessEngine() = default;

void ChessEngine::clear_hash() {
    const std::lock_guard<std::mutex> lock(state_->mutex);
    std::fill(state_->table.begin(), state_->table.end(), TTBucket{});
    state_->generation = 1;
}

bool ChessEngine::set_hash_size(unsigned mib) {
    if (mib < 1 || mib > 256) return false;
    const size_t max_entries = (size_t(mib) << 20) / sizeof(TTBucket);
    size_t entries = 1;
    while (entries <= max_entries / 2) entries *= 2;
    const std::lock_guard<std::mutex> lock(state_->mutex);
    try {
        std::vector<TTBucket>(entries).swap(state_->table);
    } catch (const std::bad_alloc&) {
        return false;
    }
    state_->generation = 1;
    return true;
}

static ChessEngine& default_engine() {
    static ChessEngine engine;
    return engine;
}

void engine_reset_transposition_table(void) {
    default_engine().clear_hash();
}

bool engine_set_hash_size(unsigned mib) {
    return default_engine().set_hash_size(mib);
}

bool engine_set_syzygy_path(const char* directory) {
    return directory && syzygy::configure(directory);
}

static void set_line(SearchResult& result, const PrincipalLine& line) {
    std::copy_n(line.moves, line.length, result.pv);
    result.pv_length = line.length;
}

static void score_root_iteration(const Position& before, const MoveList& moves, int depth,
                                 SearchContext& ctx, int* scores,
                                 std::vector<PrincipalLine>* lines, int line_count) {
    std::fill_n(scores, moves.count, -INF_SCORE);
    int leaders[MAX_MOVES];
    std::fill_n(leaders, line_count, -INF_SCORE);
    for (int i = 0; i < moves.count && !search_should_stop(&ctx, true); ++i) {
        Position next = before;
        engine_apply_move(&next, moves.moves[i]);
        ctx.preceding[1] = moves.moves[i];
        auto* worst = std::min_element(leaders, leaders + line_count);
        const int cutoff = line_count ? *worst : -INF_SCORE;
        if (cutoff != -INF_SCORE) {
            const int probe_score = -negamax(&next, depth - 1, -cutoff - 1, -cutoff, 1, &ctx);
            if (ctx.stop) break;
            if (probe_score <= cutoff) continue;
        }

        const int score = -negamax(&next, depth - 1, -INF_SCORE, INF_SCORE, 1, &ctx);
        if (ctx.stop) break;
        scores[i] = score;
        if (line_count && score > cutoff) *worst = score;
        if (lines) (*lines)[i] = prepend_move(moves.moves[i], ctx.pv[1], 0);
    }
}

static void rank_root_scores(const int* scores, int move_count, int line_count, int* order) {
    for (int i = 0; i < move_count; ++i) order[i] = i;
    std::partial_sort(order, order + line_count, order + move_count, [&](int a, int b) {
        return scores[a] == scores[b] ? a < b : scores[a] > scores[b];
    });
}

static SearchScoreKind score_kind(int score) {
    if (std::abs(score) > MATE_BOUND) return SEARCH_SCORE_MATE;
    return std::abs(score) >= 9000 ? SEARCH_SCORE_TABLEBASE : SEARCH_SCORE_CP;
}

static bool find_announced_claim(const Position& position, const MoveList& moves,
                                 const SearchContext& ctx, Move& announced) {
    if (position.halfmove_clock < 99 && ctx.path_len < 8) return false;
    for (int i = 0; i < moves.count; ++i) {
        auto after = position;
        engine_apply_move(&after, moves.moves[i]);
        if (after.halfmove_clock >= 100 || repetitions(&ctx, &after) >= 3) {
            announced = moves.moves[i];
            return true;
        }
    }
    return false;
}

void search_best_move(const Position* pos, const SearchLimits* limits, SearchResult* result) {
    search_best_move_cancelable(pos, limits, result, nullptr);
}

void search_best_move_cancelable(const Position* pos, const SearchLimits* limits,
                                 SearchResult* out, const std::atomic_bool* canceled,
                                 const uint64_t* history, int history_count, const SearchReporter& report) {
    default_engine().search(pos, limits, out, canceled, history, history_count, report);
}

void ChessEngine::search(const Position* pos, const SearchLimits* limits,
                         SearchResult* out, const std::atomic_bool* canceled,
                         const uint64_t* history, int history_count, const SearchReporter& report) {
    if (!out) return;
    *out = {};
    if (!limits || !position_is_playable(pos)) return;
    const std::lock_guard<std::mutex> lock(state_->mutex);
    SearchContext ctx{};
    ctx.start_ms = now_ms();
    ctx.limits = *limits;
    ctx.limits.depth = std::clamp(limits->depth, SEARCH_MIN_DEPTH,
                                  limits->reference_search ? 4 : SEARCH_MAX_DEPTH);
    if (limits->reference_search) ctx.limits.use_kpk = false;
    const bool multiple_lines = limits->multi_pv > 1;
    if (multiple_lines) ctx.limits.use_selectivity = false;
    ctx.canceled = canceled;
    if (++state_->generation == 0) state_->generation = 1;
    ctx.generation = state_->generation;
    std::mt19937_64 rng(limits->seed);

    if (history && history_count > 0) {
        const bool includes_root = history[history_count - 1] == pos->zobrist_key;
        const int end = history_count - includes_root;
        for (int i = std::max(0, end - (REVERSIBLE_HISTORY_MAX - 1)); i < end; ++i)
            push_position(&ctx, history[i]);
    }
    const auto root_key = search_key(pos, &ctx);
    const int root_repeats = repetitions(&ctx, pos);
    push_position(&ctx, pos->zobrist_key);

    MoveList root{};
    generate_legal_moves(pos, &root);
    SearchResult& result = *out;
    result.complete = true;
    result.bound = SEARCH_EXACT;
    if (!root.count) {
        const bool mate = engine_in_check(pos, pos->side_to_move);
        result.status = mate ? SEARCH_CHECKMATE : SEARCH_STALEMATE;
        result.score = mate ? -MATE_SCORE : 0;
        result.score_kind = score_kind(result.score);
        return;
    }
    if (engine_dead_material(pos) || pos->halfmove_clock >= 150 || root_repeats >= 5) {
        result.status = SEARCH_AUTOMATIC_DRAW;
        return;
    }

    const bool current_claim = limits->allow_root_claim && (pos->halfmove_clock >= 100 || root_repeats >= 3);
    Move announced{};
    const bool intended_claim = limits->allow_root_claim && !current_claim &&
        find_announced_claim(*pos, root, ctx, announced);
    const bool claim_available = current_claim || intended_claim;
    auto claim = [&] {
        result.status = SEARCH_CLAIM_DRAW;
        result.has_move = false;
        result.best_move = {};
        result.score = 0;
        result.score_kind = SEARCH_SCORE_CP;
        result.bound = SEARCH_EXACT;
        result.claim_by_move = intended_claim;
        result.announced_move = announced;
        result.pv_length = 0;
    };

    if (limits->root_moves) {
        root.count = static_cast<int>(std::remove_if(root.moves, root.moves + root.count, [&](Move move) {
            for (int i = 0; i < limits->root_move_count; ++i)
                if (move_same(move, limits->root_moves[i])) return false;
            return true;
        }) - root.moves);
        if (!root.count) {
            result.complete = false;
            result.bound = SEARCH_UNSCORED;
            return;
        }
    }

    result.status = SEARCH_MOVE;
    result.has_move = true;
    result.best_move = root.moves[0];
    result.pv[0] = result.best_move;
    result.pv_length = 1;
    result.bound = SEARCH_UNSCORED;
    auto interrupted = [&] {
        result.complete = false;
        if (canceled && canceled->load(std::memory_order_relaxed)) result.status = SEARCH_CANCELED;
    };
    if (search_should_stop(&ctx, true)) {
        interrupted();
        return;
    }

    if (!multiple_lines && !limits->reference_search && !limits->root_moves && limits->use_book && !claim_available && root_repeats == 1 &&
        opening_book_pick_move(pos, limits->vary_opening || limits->randomness > 0, &result.best_move, rng)) {
        auto next = *pos;
        engine_apply_move(&next, result.best_move);
        result.pv[0] = result.best_move;
        result.score = -evaluate_for_side(&next, &ctx);
        result.source = SEARCH_BOOK;
        return;
    }
    const bool can_probe = !multiple_lines && !limits->reference_search && !limits->root_moves && root_repeats == 1;
    const bool syzygy_hit = can_probe && (limits->max_time_ms == 0 || limits->max_time_ms >= 50) &&
        syzygy::root_move(*pos, root, result);
    if (syzygy_hit || (can_probe && ctx.limits.use_kpk && kpk::bestMove(*pos, root, result))) {
        result.stats.tablebase_hits = 1;
        result.source = SEARCH_TABLEBASE;
        result.score_kind = SEARCH_SCORE_TABLEBASE;
        result.bound = result.score == 0 ? SEARCH_EXACT : result.score > 0 ? SEARCH_LOWER : SEARCH_UPPER;
        result.pv[0] = result.best_move;
        if (claim_available && result.score <= 0) claim();
        return;
    }

    if (state_->table.empty()) {
        try {
            state_->table.resize(TT_SIZE);
        } catch (const std::bad_alloc&) {
            state_->table.resize(8192);
        }
    }
    ctx.table = state_->table.data();
    ctx.table_mask = static_cast<unsigned>(state_->table.size() - 1);
    ctx.pv = std::make_unique<PrincipalLine[]>(MAX_SEARCH_PLY);
    if (limits->pawn_correction && ctx.limits.use_selectivity && !limits->reference_search)
        ctx.pawn_corrections = std::make_unique<int16_t[]>(2 * correction_entries);
    sort_moves(pos, &root, Move{}, &ctx, 0, false);
    result.best_move = root.moves[0];
    result.pv[0] = result.best_move;
    auto finish_search = [&] {
        result.nodes = ctx.nodes;
        result.stats = ctx.stats;
        if (ctx.stop) interrupted();
        if (result.status != SEARCH_CANCELED && claim_available && result.depth_reached > 0 && result.score <= 0)
            claim();
    };
    if (multiple_lines) {
        const int count = std::min(limits->multi_pv, root.count);
        std::vector<PrincipalLine> lines(root.count);
        for (int depth = 1; depth <= ctx.limits.depth && !search_should_stop(&ctx, true); ++depth) {
            int scores[MAX_MOVES];
            score_root_iteration(*pos, root, depth, ctx, scores, &lines, count);
            if (ctx.stop) break;
            int order[MAX_MOVES];
            rank_root_scores(scores, root.count, count, order);
            for (int rank = 0; rank < count; ++rank) {
                const int index = order[rank];
                auto line = result;
                line.depth_reached = depth;
                line.multipv = rank + 1;
                line.score = scores[index];
                line.score_kind = score_kind(line.score);
                line.bound = SEARCH_EXACT;
                line.best_move = root.moves[index];
                line.nodes = ctx.nodes;
                line.stats = ctx.stats;
                set_line(line, lines[index]);
                if (rank == 0) result = line;
                if (report) report(line);
            }
            if (limits->soft_time_ms > 0 &&
                now_ms() - ctx.start_ms >= static_cast<uint64_t>(limits->soft_time_ms)) break;
        }
        finish_search();
        return;
    }

    int previous_scores[MAX_MOVES];
    std::fill_n(previous_scores, MAX_MOVES, -INF_SCORE);
    const bool varied = !limits->reference_search && limits->randomness > 0;
    const bool full_window = varied || limits->reference_search;
    std::vector<PrincipalLine> variations(varied ? root.count : 0);
    int last_score_swing = 0;


    for (int depth = 1; depth <= ctx.limits.depth && !search_should_stop(&ctx, true); ++depth) {
        Move tt_move{};
        if (!limits->reference_search) probe(ctx, pos->zobrist_key, root_key, &tt_move);
        const bool aspiration = !full_window && depth >= ASPIRATION_MIN_DEPTH &&
            result.score_kind == SEARCH_SCORE_CP;
        int lower_margin = ASPIRATION_BASE_WINDOW + depth * 8 + std::min(last_score_swing, 100);
        int upper_margin = lower_margin;
        int lower = aspiration ? result.score - lower_margin : -INF_SCORE;
        int upper = aspiration ? result.score + upper_margin : INF_SCORE;
        int retries = 0;

        for (;;) {
            auto moves = root;
            sort_moves(pos, &moves, tt_move, &ctx, 0, false);
            if (depth > 1) sort_root_moves_by_previous_scores(&moves, &root, previous_scores);

            int alpha = lower, best = -INF_SCORE;
            PrincipalLine best_line{};
            int scores[MAX_MOVES];
            std::fill_n(scores, root.count, -INF_SCORE);

            for (int i = 0; i < moves.count && !search_should_stop(&ctx, true); ++i) {
                const auto move = moves.moves[i];
                auto next = *pos;
                engine_apply_move(&next, move);
                ctx.preceding[1] = move;
                int score;
                if (full_window || i == 0) {
                    score = -negamax(&next, depth - 1, -upper, full_window ? INF_SCORE : -alpha, 1, &ctx);
                } else {
                    score = -negamax(&next, depth - 1, -alpha - 1, -alpha, 1, &ctx);
                    if (!ctx.stop && score > alpha && score < upper)
                        score = -negamax(&next, depth - 1, -upper, -alpha, 1, &ctx);
                }
                if (ctx.stop) break;

                const auto original = std::find_if(root.moves, root.moves + root.count,
                    [&](Move candidate) { return move_same(move, candidate); }) - root.moves;
                scores[original] = score;
                if (varied) variations[original] = prepend_move(move, ctx.pv[1], 0);
                if (score > best) {
                    best = score;
                    best_line = prepend_move(move, ctx.pv[1], 0);
                }
                alpha = std::max(alpha, score);
                if (alpha >= upper) break;
            }

            if (ctx.stop || best_line.length == 0) break;
            if (best <= lower || best >= upper) {
                ++ctx.stats.aspiration_retries;
                if (++retries >= ASPIRATION_RETRY_LIMIT || score_kind(best) != SEARCH_SCORE_CP) {
                    lower = -INF_SCORE;
                    upper = INF_SCORE;
                } else if (best <= lower) {
                    lower_margin *= 2;
                    lower = result.score - lower_margin;
                } else {
                    upper_margin *= 2;
                    upper = result.score + upper_margin;
                }
                continue;
            }

            std::copy_n(scores, root.count, previous_scores);
            if (!limits->reference_search && !limits->root_moves && !claim_available) {
                store(ctx, pos->zobrist_key, root_key, best_line.moves[0], score_to_tt(best, 0), depth, TT_FLAG_EXACT);
            }
            if (varied && std::abs(best) < MATE_BOUND) {
                int candidates[MAX_MOVES], count = 0;
                for (int i = 0; i < root.count; ++i)
                    if (scores[i] >= best - std::min(limits->randomness, INF_SCORE) && (!claim_available || scores[i] > 0))
                        candidates[count++] = i;
                if (count > 1) {
                    const int chosen = candidates[std::uniform_int_distribution<int>(0, count - 1)(rng)];
                    best = scores[chosen];
                    best_line = variations[chosen];
                }
            }
            last_score_swing = std::abs(result.score - best);
            result.depth_reached = depth;
            result.best_move = best_line.moves[0];
            result.score = best;
            result.score_kind = score_kind(best);
            result.bound = SEARCH_EXACT;
            set_line(result, best_line);
            if (report) {
                result.nodes = ctx.nodes;
                result.stats = ctx.stats;
                report(result);
            }
            break;
        }

        if (result.score >= MATE_BOUND && MATE_SCORE - result.score <= depth) break;
        if (limits->soft_time_ms > 0 && result.depth_reached > 0 &&
            now_ms() - ctx.start_ms >= static_cast<uint64_t>(limits->soft_time_ms)) break;
    }

    finish_search();
}


namespace {
double expected_points(int score)
{
    if (score >= MATE_BOUND) return 1.0;
    if (score <= -MATE_BOUND) return 0.0;
    // Chess37 calibration of centipawns to expected points, symmetric for both colours.
    return 1.0 / (1.0 + std::exp(-score / 210.0));
}

bool offers_piece(const Position& before, const Position& after, Move played)
{
    if (played.flags & (MOVE_FLAG_KING_CASTLE | MOVE_FLAG_QUEEN_CASTLE)) return false;
    PieceType victim;
    int alreadyWon = 0;
    if (played.flags & MOVE_FLAG_EN_PASSANT)
        alreadyWon = g_eval_values[PIECE_PAWN];
    else if (position_piece_at(&before, played.to, nullptr, &victim))
        alreadyWon = g_eval_values[victim];
    for (int kind = PIECE_KNIGHT; kind <= PIECE_QUEEN; ++kind) {
        const auto piece = static_cast<PieceType>(kind);
        auto pieces = after.pieces[before.side_to_move][piece];
        while (pieces) {
            const int square = pop_lsb(&pieces);
            if (square == played.to && (played.flags & MOVE_FLAG_PROMOTION)) continue;
            const int gain = recapture_gain(after, after.side_to_move, piece, square);
            const int origin = square == played.to ? played.from : square;
            // Look for a new material offer, including a piece exposed by moving another one.
            if (gain - alreadyWon >= 150 &&
                gain - recapture_gain(before, after.side_to_move, piece, origin) >= 150)
                return true;
        }
    }
    return false;
}

int score_roots(const Position& before, const MoveList& moves, SearchContext& ctx, int* completed,
                std::vector<PrincipalLine>* lines = nullptr, int line_count = 0)
{
    std::vector<PrincipalLine> pending;
    if (lines) {
        ctx.pv = std::make_unique<PrincipalLine[]>(MAX_SEARCH_PLY);
        lines->resize(moves.count);
        pending.resize(moves.count);
    }
    for (int i = 0; i < moves.count; ++i) {
        if (lines) (*lines)[i] = prepend_move(moves.moves[i], PrincipalLine{}, 0);
        if (search_should_stop(&ctx, true)) return 0;
        Position next = before;
        engine_apply_move(&next, moves.moves[i]);
        if (!engine_has_legal_move(&next))
            completed[i] = engine_in_check(&next, next.side_to_move) ? MATE_SCORE - 1 : 0;
        else if (!engine_dead_material(&next) && next.halfmove_clock < 150)
            completed[i] = -evaluate_for_side(&next, &ctx);
    }
    int completedDepth = 0;
    for (int depth = 1; depth <= ctx.limits.depth; ++depth) {
        int scores[MAX_MOVES];
        score_root_iteration(before, moves, depth, ctx, scores, lines ? &pending : nullptr, line_count);
        if (ctx.stop) break;
        std::copy_n(scores, moves.count, completed);
        if (lines) lines->swap(pending);
        completedDepth = depth;
    }
    return completedDepth;
}

bool winning_chance_is_new(const Position* beforeOpponent, SearchContext& ctx)
{
    if (!beforeOpponent) return false;
    // The opponent could still choose their best reply in the preceding position.
    ctx.path_len = 0;
    ctx.path_sums[0] = 0;
    ctx.start_ms = now_ms();
    ctx.next_clock_poll = ctx.nodes;
    if (ctx.limits.max_time_ms > 0) ctx.limits.max_time_ms = 80;
    ctx.stop = false;
    const int score = -negamax(beforeOpponent, 3, -INF_SCORE, INF_SCORE, 0, &ctx);
    return !ctx.stop && expected_points(score) < 0.65;
}
}

MoveReview engine_review_move(const Position& before, Move played, const Position* beforeOpponent,
                              const uint64_t* history, int historyCount,
                              const std::atomic_bool* canceled, int max_time_ms)
{
    MoveList moves;
    generate_legal_moves(&before, &moves);
    int playedIndex = -1;
    for (int i = 0; i < moves.count; ++i) {
        if (move_same(moves.moves[i], played))
            playedIndex = i;
    }
    if (playedIndex < 0 || (canceled && canceled->load()))
        return {};
    played = moves.moves[playedIndex];

    if (before.fullmove_number <= 16 &&
        (!history || engine_repetition_count(before.zobrist_key, history, historyCount) < 2)) {
        std::call_once(g_opening_book_once, opening_book_build);
        const auto key = before.zobrist_key;
        for (int i = 0; i < g_opening_book_count; ++i) {
            if (g_opening_book[i].key == key && move_same(g_opening_book[i].move, played))
                return {MoveGrade::Book, played, 0.0};
        }
    }

    // A separate table lets review run alongside the computer opponent without sharing search state.
    std::vector<TTBucket> table(1U << 12);
    SearchContext ctx{};
    ctx.limits = {5, max_time_ms, 0, false};
    ctx.table = table.data();
    ctx.table_mask = static_cast<unsigned>(table.size() - 1);
    ctx.canceled = canceled;
    ctx.generation = 1;
    ctx.start_ms = now_ms();
    if (history && historyCount > 1) {
        for (int i = std::max(0, historyCount - REVERSIBLE_HISTORY_MAX); i + 1 < historyCount; ++i)
            push_position(&ctx, history[i]);
    }
    push_position(&ctx, before.zobrist_key);

    int completed[MAX_MOVES]{};
    score_roots(before, moves, ctx, completed);
    if (canceled && canceled->load()) return {};

    const int best = static_cast<int>(std::max_element(completed, completed + moves.count) - completed);
    const double bestPoints = expected_points(completed[best]);
    const double playedPoints = expected_points(completed[playedIndex]);
    const double loss = bestPoints - playedPoints;
    double alternative = 0.0;
    for (int i = 0; i < moves.count; ++i) {
        if (i != playedIndex)
            alternative = std::max(alternative, expected_points(completed[i]));
    }

    Position after = before;
    engine_apply_move(&after, played);
    MoveGrade grade;
    if (moves.count > 1 && loss < 0.02 && playedPoints >= 0.48 && alternative < 0.86 &&
        offers_piece(before, after, played)) {
        grade = MoveGrade::Brilliant;
    } else if (moves.count > 1 && loss < 0.02 && playedPoints >= 0.45 &&
               (playedPoints - alternative >= 0.15 ||
                (playedPoints >= 0.72 && alternative < 0.58))) {
        grade = MoveGrade::Great;
    } else if (bestPoints >= 0.72 && playedPoints < 0.64 && loss >= 0.10 &&
               winning_chance_is_new(beforeOpponent, ctx)) {
        grade = MoveGrade::Miss;
    } else if (completed[playedIndex] == completed[best]) {
        grade = MoveGrade::Best;
    } else if (loss < 0.02) {
        grade = MoveGrade::Excellent;
    } else if (loss < 0.05) {
        grade = MoveGrade::Good;
    } else if (loss < 0.10) {
        grade = MoveGrade::Inaccuracy;
    } else if (loss < 0.20) {
        grade = MoveGrade::Mistake;
    } else {
        grade = MoveGrade::Blunder;
    }
    return {grade, moves.moves[best], loss};
}

std::vector<AnalysisLine> engine_analyse(const Position& position, const std::atomic_bool* canceled,
                                         const uint64_t* history, int history_count)
{
    if (!position_is_playable(&position)) return {};
    MoveList moves;
    generate_legal_moves(&position, &moves);
    if (!moves.count || engine_dead_material(&position) || position.halfmove_clock >= 150) return {};

    std::vector<TTBucket> table(1U << 13);
    SearchContext ctx{};
    ctx.limits = {6, 750, 0, false};
    ctx.limits.use_selectivity = false;
    ctx.table = table.data();
    ctx.table_mask = static_cast<unsigned>(table.size() - 1);
    ctx.canceled = canceled;
    ctx.generation = 1;
    ctx.start_ms = now_ms();
    if (history && history_count > 0) {
        const int end = history_count - (history[history_count - 1] == position.zobrist_key);
        for (int i = std::max(0, end - (REVERSIBLE_HISTORY_MAX - 1)); i < end; ++i)
            push_position(&ctx, history[i]);
    }
    if (repetitions(&ctx, &position) >= 5) return {};
    push_position(&ctx, position.zobrist_key);
    int scores[MAX_MOVES]{};
    std::vector<PrincipalLine> variations;
    const int count = std::min(3, moves.count);
    const int depth = score_roots(position, moves, ctx, scores, &variations, count);
    if (canceled && canceled->load()) return {};

    int order[MAX_MOVES];
    rank_root_scores(scores, moves.count, count, order);
    std::vector<AnalysisLine> lines;
    for (int i = 0; i < count; ++i) {
        const auto index = order[i];
        const auto& variation = variations[index];
        if (!variation.length) continue;
        AnalysisLine line;
        const int score = scores[index];
        const int perspective = position.side_to_move == SIDE_WHITE ? 1 : -1;
        line.evaluation = perspective * score;
        line.depth = depth;
        line.scoreKind = score_kind(score);
        line.bound = depth ? SEARCH_EXACT : SEARCH_UNSCORED;
        if (line.scoreKind == SEARCH_SCORE_MATE)
            line.mateIn = perspective * (score < 0 ? -1 : 1) * ((MATE_SCORE - std::abs(score) + 1) / 2);
        line.moves.assign(variation.moves, variation.moves + variation.length);
        lines.push_back(std::move(line));
    }
    return lines;
}
