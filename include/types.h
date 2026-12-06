#ifndef TYPES_H
#define TYPES_H

/*
 * Shared project-wide data types for the chess engine and GUI
 * layers. Keeping these definitions in one header prevents type drift between
 * modules and helps preserve a clean, decoupled architecture.
 */

#include <stdbool.h>
#include <stdint.h>

/* Board and profile limits. */
#define BOARD_SQUARES 64
#define MAX_MOVES 256
#define MOVE_LOG_MAX 512
#define REVERSIBLE_HISTORY_MAX 151
#define PLAYER_NAME_MAX 31

typedef uint64_t Bitboard;

/* Piece side (color). */
typedef enum Side {
    SIDE_WHITE = 0,
    SIDE_BLACK = 1
} Side;

/* Piece kind index used in bitboard arrays. */
typedef enum PieceType {
    PIECE_PAWN = 0,
    PIECE_KNIGHT = 1,
    PIECE_BISHOP = 2,
    PIECE_ROOK = 3,
    PIECE_QUEEN = 4,
    PIECE_KING = 5,
    PIECE_NONE = 255
} PieceType;

/* High-level play modes exposed by the application. */
typedef enum GameMode {
    MODE_SINGLE = 0,
    MODE_LOCAL = 1
} GameMode;

/* Top-level GUI screens. */
typedef enum AppScreen {
    SCREEN_MENU = 0,
    SCREEN_PLAY = 1
} AppScreen;

/* Built-in visual themes exposed in the settings screen. */
typedef enum ColorTheme {
    THEME_CLASSIC = 0,
    THEME_EMERALD = 1,
    THEME_OCEAN = 2,
    THEME_LIGHT = 3
} ColorTheme;

/* Move flags used by move generation and validation. */
typedef enum DrawReason {
    DRAW_NONE,
    DRAW_STALEMATE,
    DRAW_DEAD_MATERIAL,
    DRAW_REPETITION,
    DRAW_MOVE_LIMIT,
    DRAW_TIMEOUT
} DrawReason;

typedef enum MoveFlags {
    MOVE_FLAG_NONE = 0,
    MOVE_FLAG_CAPTURE = 1 << 0,
    MOVE_FLAG_DOUBLE_PAWN = 1 << 1,
    MOVE_FLAG_EN_PASSANT = 1 << 2,
    MOVE_FLAG_KING_CASTLE = 1 << 3,
    MOVE_FLAG_QUEEN_CASTLE = 1 << 4,
    MOVE_FLAG_PROMOTION = 1 << 5
} MoveFlags;

/* Compact move structure; squares are 0..63. */
typedef struct Move {
    uint8_t from;
    uint8_t to;
    uint8_t promotion;
    uint8_t flags;
    int32_t score;
} Move;

/* Flat move list with fixed capacity for speed and allocation simplicity. */
typedef struct MoveList {
    Move moves[MAX_MOVES];
    int count;
} MoveList;

/*
 * Full game position represented with per-side/per-piece bitboards.
 * Castling rights are encoded as bit flags (KQkq in low 4 bits).
 */
typedef struct Position {
    Bitboard pieces[2][6];
    Bitboard occupied[2];
    Bitboard all_occupied;
    Side side_to_move;
    uint8_t castling_rights;
    int8_t en_passant_square;
    uint16_t halfmove_clock;
    uint16_t fullmove_number;
    uint64_t zobrist_key;
    uint64_t pawn_key;
    int evaluation_mg;
    int evaluation_eg;
    int phase;
    uint8_t squares[BOARD_SQUARES];
} Position;

/* Search limits configured by UI and consumed by engine search. */
typedef struct SearchLimits {
    int depth;
    int max_time_ms;
    int randomness;
    bool vary_opening;
    uint64_t max_nodes = 0;
    bool use_book = true;
    bool use_kpk = true;
    const Move* root_moves = nullptr;
    int root_move_count = 0;
    bool allow_root_claim = true;
    uint64_t seed = 37;
    int soft_time_ms = 0;
    bool use_selectivity = true;
    bool reference_search = false;
    bool experimental_history = false;
    bool bounded_check_extensions = false;
    bool verified_null = false;
    int multi_pv = 1;
    bool pawn_correction = false;
} SearchLimits;

typedef struct SearchStats {
    uint64_t normal_nodes;
    uint64_t qnodes;
    uint64_t tt_probes;
    uint64_t tt_hits;
    uint64_t tt_cutoffs;
    uint64_t beta_cutoffs;
    uint64_t first_move_cutoffs;
    uint64_t cutoff_move_index_sum;
    uint64_t aspiration_retries;
    uint64_t lmr_reductions;
    uint64_t lmr_researches;
    uint64_t null_attempts;
    uint64_t null_cutoffs;
    uint64_t null_verifications;
    uint64_t null_refutations;
    uint64_t tablebase_hits;
    uint64_t check_extensions;
    uint64_t correction_samples;
    int max_correction_cp;
    int max_check_extensions;
    int seldepth;
} SearchStats;

typedef enum SearchStatus {
    SEARCH_INVALID_POSITION,
    SEARCH_MOVE,
    SEARCH_CHECKMATE,
    SEARCH_STALEMATE,
    SEARCH_AUTOMATIC_DRAW,
    SEARCH_CLAIM_DRAW,
    SEARCH_CANCELED
} SearchStatus;

typedef enum SearchScoreKind {
    SEARCH_SCORE_CP,
    SEARCH_SCORE_MATE,
    SEARCH_SCORE_TABLEBASE
} SearchScoreKind;

typedef enum SearchBound {
    SEARCH_UNSCORED,
    SEARCH_EXACT,
    SEARCH_LOWER,
    SEARCH_UPPER
} SearchBound;

typedef enum SearchSource {
    SEARCH_TREE,
    SEARCH_BOOK,
    SEARCH_TABLEBASE
} SearchSource;

#define SEARCH_PV_MAX 128

/* Search output payload for GUI and logging. */
typedef struct SearchResult {
    Move best_move;
    int score;
    int depth_reached;
    int multipv;
    uint64_t nodes;
    SearchStats stats;
    SearchStatus status;
    SearchScoreKind score_kind;
    SearchBound bound;
    SearchSource source;
    bool has_move;
    bool complete;
    bool claim_by_move;
    Move announced_move;
    int pv_length;
    Move pv[SEARCH_PV_MAX];
} SearchResult;

/* Persisted user profile (local file-backed storage). */
typedef struct Profile {
    char username[PLAYER_NAME_MAX + 1];
    uint32_t wins;
    uint32_t losses;
} Profile;

#endif
