#ifndef ENGINE_H
#define ENGINE_H

/*
 * Public API for the chess engine layer:
 * - position setup and helpers
 * - legal move generation
 * - move application/validation
 * - evaluation and search
 */

#include "types.h"

#ifdef __cplusplus
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
inline constexpr int EngineMateScore = 250000;
inline constexpr int EngineMateBound = EngineMateScore - 1024;
inline constexpr int EngineMaxDepth = 96;
using SearchReporter = std::function<void(const SearchResult&)>;
class ChessEngine {
public:
    ChessEngine();
    ~ChessEngine();
    ChessEngine(const ChessEngine&) = delete;
    ChessEngine& operator=(const ChessEngine&) = delete;

    void clear_hash();
    bool set_hash_size(unsigned mib);
    // The reporter runs on the search thread and must not re-enter this engine.
    void search(const Position* pos, const SearchLimits* limits, SearchResult* result,
                const std::atomic_bool* canceled = nullptr, const uint64_t* history = nullptr,
                int history_count = 0, const SearchReporter& report = {});

private:
    struct State;
    std::unique_ptr<State> state_;
};

bool engine_set_hash_size(unsigned mib);
bool engine_set_syzygy_path(const char* directory);
void search_best_move_cancelable(const Position* pos, const SearchLimits* limits,
                                 SearchResult* result, const std::atomic_bool* canceled,
                                 const uint64_t* history = nullptr, int history_count = 0,
                                 const SearchReporter& report = {});

inline constexpr int EngineEvaluationTerms = 9;
struct EvaluationTrace {
    int phase;
    int score_white;
    // Material/PST, bishop pair, pawns, passed pawns, mobility, king safety,
    // vulnerability, development and conversion, in that order.
    int middlegame[EngineEvaluationTerms];
    int endgame[EngineEvaluationTerms];
};
bool engine_trace_evaluation(const Position& position, EvaluationTrace& trace);

enum class MoveGrade {
    None, Pending, Book, Brilliant, Great, Best, Excellent, Good, Inaccuracy, Mistake, Blunder, Miss
};

struct MoveReview {
    MoveGrade grade = MoveGrade::None;
    Move bestMove{};
    double expectedPointsLost = 0.0;
};

MoveReview engine_review_move(const Position& before, Move played, const Position* beforeOpponent,
                              const uint64_t* history, int historyCount,
                              const std::atomic_bool* canceled = nullptr, int max_time_ms = 400);

struct AnalysisLine {
    std::vector<Move> moves;
    int evaluation = 0;
    int mateIn = 0;
    int depth = 0;
    SearchScoreKind scoreKind = SEARCH_SCORE_CP;
    SearchBound bound = SEARCH_UNSCORED;
};

std::vector<AnalysisLine> engine_analyse(const Position& position, const std::atomic_bool* canceled,
                                         const uint64_t* history = nullptr, int history_count = 0);
#endif

#ifdef __cplusplus
extern "C" {
#endif

void engine_init(void);
void engine_reset_transposition_table(void);

/* Position lifecycle helpers. */
void position_set_empty(Position* pos);
void position_set_start(Position* pos);
/* Accepts six-field FEN or four position fields with default move counters.
 * Invalid input leaves the destination unchanged.
 */
bool position_set_from_fen(Position* pos, const char* fen);
bool position_is_playable(const Position* pos);
/* Synthetic perft fixtures may violate historical material counts. */
bool position_set_perft_fixture(Position* pos, const char* fen);
void position_refresh_occupancy(Position* pos);
uint64_t position_compute_zobrist(const Position* pos);
uint64_t position_compute_pawn_key(const Position* pos);

/* Attack table/ray helpers used by move generation. */
Bitboard engine_get_knight_attacks(int square);
Bitboard engine_get_king_attacks(int square);
Bitboard engine_get_pawn_attacks(Side side, int square);
Bitboard engine_get_bishop_attacks(int square, Bitboard occupancy);
Bitboard engine_get_rook_attacks(int square, Bitboard occupancy);

/* Occupancy can exclude removed pieces. Update piece bitboards too if
 * a hypothetical move replaces an occupied source with a different piece.
 */
Bitboard engine_attackers_to(const Position* pos, int square, Bitboard occupancy, Side side);
bool engine_verify_sliding_attacks(void);

/* Tactical helpers. */
int engine_find_king_square(const Position* pos, Side side);
bool engine_is_square_attacked(const Position* pos, int square, Side by_side);
bool engine_in_check(const Position* pos, Side side);
bool engine_dead_material(const Position* pos);
bool engine_can_mate(const Position* pos, Side side);
int engine_repetition_count(uint64_t key, const uint64_t* history, int count);

/* Board inspection and piece presentation helpers. */
bool position_piece_at(const Position* pos, int square, Side* out_side, PieceType* out_piece);
char piece_to_char(Side side, PieceType piece);

/* Move generation and application. */
void generate_legal_moves(const Position* pos, MoveList* list);
/* Captures and all promotions, or every legal evasion when in check. */
void generate_tactical_moves(const Position* pos, MoveList* list);
bool engine_has_legal_move(const Position* pos);
/* Fast path for a canonical move from the generator. External coordinates should
 * go through engine_make_move, which checks geometry and king safety.
 */
bool engine_apply_move(Position* pos, Move move);
bool engine_make_move(Position* pos, Move move);

/* Search entry point. */
void search_best_move(const Position* pos, const SearchLimits* limits, SearchResult* out_result);

/* UCI coordinate helpers (e.g. e2e4, e7e8q). */
void move_to_uci(Move move, char out[6]);
bool move_from_uci(const char* text, Move* out_move);

#ifdef __cplusplus
}
#endif

#endif
