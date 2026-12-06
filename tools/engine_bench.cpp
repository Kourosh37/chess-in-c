#include "engine.h"
#include "../src/engine/position_state.hpp"
#include "../src/engine/nnue_reference.hpp"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <charconv>
#include <chrono>
#include <climits>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>

typedef struct PerftCase {
    const char* name;
    const char* fen;
    int depth;
    uint64_t expected_nodes;
} PerftCase;

typedef struct TacticalCase {
    const char* name;
    const char* fen;
    int depth;
    int max_time_ms;
    const char* expected_moves;
} TacticalCase;

static const PerftCase g_perft_cases_full[] = {
    {
        "Start Position D5",
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        5,
        4865609ULL
    },
    {
        "Kiwipete D4",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        4,
        4085603ULL
    },
    {
        "Endgame EP D5",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        5,
        674624ULL
    },
    {
        "Complex Castling D4",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/B1P1P3/5N2/Pp1P1PPP/R2Q1RK1 w kq - 0 1",
        4,
        1371859ULL
    },
    {
        "Promotion and check D3",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        3, 62379ULL
    },
    {
        "Middlegame pressure D3",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        3, 89890ULL
    }
};

static const PerftCase g_perft_cases_quick[] = {
    {
        "Start Position D4",
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        4,
        197281ULL
    },
    {
        "Kiwipete D3",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        3,
        97862ULL
    },
    {
        "Endgame EP D4",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        4,
        43238ULL
    }
};

static const TacticalCase g_tactical_cases[] = {
    {
        "Rook pawn: only the king's approach preserves the win",
        "3k4/8/1K6/8/8/8/P7/8 w - - 0 50",
        2, 800, "b6b7"
    },
    {
        "King opposition: premature pawn push draws",
        "4k3/8/8/3P1K2/8/8/8/8 w - - 0 50",
        2, 800, "f5e6"
    },
    {
        "Mirrored black pawn race",
        "8/8/3K4/p4k2/8/8/8/8 b - - 0 50",
        2, 800, "a5a4"
    },
    {
        "Mate takes precedence at halfmove 100",
        "7k/8/5KQ1/8/8/8/8/8 w - - 99 50",
        3,
        800,
        "g6g7"
    },
    {
        "Mate In 1 (Qxg7#)",
        "7k/5Qp1/6K1/8/8/8/8/8 w - - 0 1",
        4,
        800,
        "f7g7"
    },
    {
        "Win Queen Immediately",
        "4k3/8/8/8/3q4/8/8/3QK3 w - - 0 1",
        5,
        1200,
        "d1d4"
    },
    {
        "Opening Book Castling",
        "r1bqkb1r/1ppp1ppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 2 5",
        8,
        1200,
        "e1g1"
    },
    {
        "Take Free Queen",
        "r1b1kbnr/pppp1ppp/2n5/4p3/3q4/5N2/PPPP1PPP/RNBQKB1R w KQkq - 0 5",
        5,
        1500,
        "f3d4"
    }
};

static uint64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

/* Returns nodes count for one legal perft subtree. */
static uint64_t perft_recursive(const Position* pos, int depth) {
    MoveList legal;
    uint64_t nodes = 0ULL;

    if (depth <= 0) {
        return 1ULL;
    }

    generate_legal_moves(pos, &legal);
    if (depth == 1) {
        return (uint64_t)legal.count;
    }

    for (int i = 0; i < legal.count; ++i) {
        Position next = *pos;
        if (!engine_apply_move(&next, legal.moves[i])) {
            continue;
        }
        nodes += perft_recursive(&next, depth - 1);
    }

    return nodes;
}

static uint64_t perft_unmake(Position& position, int depth)
{
    if (depth <= 0) return 1;
    MoveList moves;
    generate_legal_moves(&position, &moves);
    if (depth == 1) return moves.count;
    uint64_t nodes = 0;
    for (int i = 0; i < moves.count; ++i) {
        const auto move = moves.moves[i];
        position_state::Undo undo;
        if (!position_state::make(position, move, undo)) continue;
        nodes += perft_unmake(position, depth - 1);
        position_state::unmake(position, move, undo);
    }
    return nodes;
}

static bool same_position(const Position& a, const Position& b)
{
    return a.side_to_move == b.side_to_move && a.castling_rights == b.castling_rights &&
           a.en_passant_square == b.en_passant_square && a.halfmove_clock == b.halfmove_clock &&
           a.fullmove_number == b.fullmove_number && a.zobrist_key == b.zobrist_key &&
           a.pawn_key == b.pawn_key && a.all_occupied == b.all_occupied &&
           a.evaluation_mg == b.evaluation_mg && a.evaluation_eg == b.evaluation_eg && a.phase == b.phase &&
           memcmp(a.pieces, b.pieces, sizeof(a.pieces)) == 0 &&
           memcmp(a.occupied, b.occupied, sizeof(a.occupied)) == 0 &&
           memcmp(a.squares, b.squares, sizeof(a.squares)) == 0;
}

/* True when move appears in a space-separated expected list. */
static bool move_in_expected_list(const char* expected_moves, const char* best_move) {
    const char* p;

    if (expected_moves == NULL || best_move == NULL || best_move[0] == '\0') {
        return false;
    }

    p = expected_moves;
    while (*p != '\0') {
        char token[8];
        int len = 0;

        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        while (*p != '\0' && *p != ' ' && *p != '\t' && len < (int)sizeof(token) - 1) {
            token[len++] = *p;
            p++;
        }
        token[len] = '\0';

        if (strcmp(token, best_move) == 0) {
            return true;
        }

        while (*p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
    }

    return false;
}

/* Runs one perft suite and returns number of failures. */
static int run_perft_suite(bool quick_mode) {
    const PerftCase* cases = quick_mode ? g_perft_cases_quick : g_perft_cases_full;
    int case_count = quick_mode
        ? (int)(sizeof(g_perft_cases_quick) / sizeof(g_perft_cases_quick[0]))
        : (int)(sizeof(g_perft_cases_full) / sizeof(g_perft_cases_full[0]));
    int failures = 0;

    printf("== Perft Suite (%s) ==\n", quick_mode ? "quick" : "full");

    for (int i = 0; i < case_count; ++i) {
        Position pos;
        uint64_t start_ms;
        uint64_t elapsed_ms;
        uint64_t nodes;

        if (!position_set_perft_fixture(&pos, cases[i].fen)) {
            printf("[FAIL] %s | invalid FEN\n", cases[i].name);
            failures++;
            continue;
        }

        start_ms = now_ms();
        nodes = perft_recursive(&pos, cases[i].depth);
        elapsed_ms = now_ms() - start_ms;

        if (nodes != cases[i].expected_nodes) {
            printf("[FAIL] %s | depth=%d | expected=%llu got=%llu | %llums\n",
                   cases[i].name,
                   cases[i].depth,
                   (unsigned long long)cases[i].expected_nodes,
                   (unsigned long long)nodes,
                   (unsigned long long)elapsed_ms);
            failures++;
        } else {
            printf("[ OK ] %s | depth=%d | nodes=%llu | %llums\n",
                   cases[i].name,
                   cases[i].depth,
                   (unsigned long long)nodes,
                   (unsigned long long)elapsed_ms);
        }
    }

    printf("\n");
    return failures;
}

/* Runs one tactical suite and returns number of failures. */
static int run_tactical_suite(void) {
    int case_count = (int)(sizeof(g_tactical_cases) / sizeof(g_tactical_cases[0]));
    int failures = 0;

    printf("== Tactical Suite ==\n");

    for (int i = 0; i < case_count; ++i) {
        Position pos;
        SearchLimits limits{};
        SearchResult result;
        char best_uci[6] = {0};
        uint64_t start_ms;
        uint64_t elapsed_ms;

        if (!position_set_from_fen(&pos, g_tactical_cases[i].fen)) {
            printf("[FAIL] %s | invalid FEN\n", g_tactical_cases[i].name);
            failures++;
            continue;
        }

        limits.depth = g_tactical_cases[i].depth;
        limits.max_time_ms = g_tactical_cases[i].max_time_ms;
        limits.randomness = 0;

        start_ms = now_ms();
        search_best_move(&pos, &limits, &result);
        elapsed_ms = now_ms() - start_ms;

        move_to_uci(result.best_move, best_uci);

        if (!move_in_expected_list(g_tactical_cases[i].expected_moves, best_uci)) {
            printf("[FAIL] %s | expected={%s} got=%s | depth=%d nodes=%llu score=%d | %llums\n",
                   g_tactical_cases[i].name,
                   g_tactical_cases[i].expected_moves,
                   best_uci,
                   result.depth_reached,
                   (unsigned long long)result.nodes,
                   result.score,
                   (unsigned long long)elapsed_ms);
            failures++;
        } else {
            printf("[ OK ] %s | best=%s | depth=%d nodes=%llu score=%d | %llums\n",
                   g_tactical_cases[i].name,
                   best_uci,
                   result.depth_reached,
                   (unsigned long long)result.nodes,
                   result.score,
                   (unsigned long long)elapsed_ms);
        }
    }

    printf("\n");
    return failures;
}

static int run_rules_suite() {
    int failures = 0;
    const auto report = [&](const char* name, bool pass) {
        printf("[%s] %s\n", pass ? " OK " : "FAIL", name);
        failures += !pass;
    };
    Position first{}, second{};
    SearchResult result{};
    SearchLimits limits{4, 800, 0, false};
    printf("== Position Rules Suite ==\n");
    report("All rook and bishop blocker subsets match the ray reference", engine_verify_sliding_attacks());
    bool loaded = position_set_from_fen(&first, "4k3/8/8/4p3/8/8/8/4K3 w - e6 0 2") &&
                  position_set_from_fen(&second, "4k3/8/8/4p3/8/8/8/4K3 w - - 0 2");
    report("Unavailable en passant shares the repetition key", loaded && first.zobrist_key == second.zobrist_key);

    loaded = position_set_from_fen(&first, "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 2") &&
             position_set_from_fen(&second, "4k3/8/8/3pP3/8/8/8/4K3 w - - 0 2");
    report("Legal en passant changes the repetition key", loaded && first.zobrist_key != second.zobrist_key);

    loaded = position_set_from_fen(&first, "k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 2") &&
             position_set_from_fen(&second, "k3r3/8/8/3pP3/8/8/8/4K3 w - - 0 2");
    report("Pinned en passant shares the repetition key", loaded && first.zobrist_key == second.zobrist_key);
    report("Missing en passant pawn is rejected",
           !position_set_from_fen(&first, "4k3/8/8/4P3/8/8/8/4K3 w - d6 0 2"));

    position_set_start(&first);
    const auto startKey = first.zobrist_key;
    const char* invalid[] = {
        "8/8/8/8/8/8/4k3/4K3 w - - 0 1",
        "4k3/8/8/8/8/8/8/4K3 w KQkq - 0 1",
        "4k3/8/8/8/8/8/4R3/4K3 w - - 0 1",
        "4k3/8/8/8/8/8/8/4K3 w - - 65536 1",
        "4k3/8/8/8/8/8/8/4K3 w - - 0 0",
        "4k3/8/8/8/8/8/8/4K3 w - - 0",
        "4k3/8/8/8/8/8/8/4K3 w - - 0 1 garbage",
    };
    for (const char* fen : invalid)
        report(fen, !position_set_from_fen(&first, fen) && first.zobrist_key == startKey &&
                    position_is_playable(&first));

    Move attempt{};
    loaded = position_set_from_fen(&first, "4k3/8/8/8/8/8/4R3/4K3 b - - 0 1");
    report("A playable position may start with the moving king in check",
           loaded && engine_in_check(&first, SIDE_BLACK));
    if (loaded) {
        first.side_to_move = SIDE_WHITE;
        const auto key = first.zobrist_key;
        report("Both application paths refuse king capture",
               move_from_uci("e2e8", &attempt) && !engine_apply_move(&first, attempt) &&
               !engine_make_move(&first, attempt) && first.zobrist_key == key &&
               first.pieces[SIDE_BLACK][PIECE_KING] != 0);
    }

    loaded = position_set_from_fen(&first, "7k/8/8/8/8/1B6/8/K7 w - - 0 50");
    if (loaded) search_best_move(&first, &limits, &result);
    report("King and bishop versus king draws", loaded && engine_dead_material(&first) && result.score == 0);

    loaded = position_set_from_fen(&first, "k7/2Q5/2K5/8/8/8/8/8 b - - 0 50");
    if (loaded) search_best_move(&first, &limits, &result);
    report("Stalemate has zero score", loaded && result.score == 0 && !engine_has_legal_move(&first));

    loaded = position_set_from_fen(&first, "7k/6Q1/5K2/8/8/8/8/8 b - - 150 50");
    if (loaded) search_best_move(&first, &limits, &result);
    report("Checkmate takes precedence at halfmove 150", loaded && result.score < -200000);
    report("Checkmate is explicitly terminal", result.status == SEARCH_CHECKMATE &&
           result.score_kind == SEARCH_SCORE_MATE && !result.has_move);
    loaded = position_set_from_fen(&first, "7k/8/8/8/8/1B6/8/K7 w - - 0 50");
    if (loaded) search_best_move(&first, &limits, &result);
    report("Automatic draw is terminal without a placeholder move",
           loaded && result.status == SEARCH_AUTOMATIC_DRAW && !result.has_move);

    loaded = position_set_from_fen(&first, "6k1/7q/8/8/8/8/8/K7 w - - 99 50");
    if (loaded) search_best_move(&first, &limits, &result);
    auto announced = first;
    report("A lost position can claim with an announced legal move",
           loaded && result.status == SEARCH_CLAIM_DRAW && result.claim_by_move && !result.has_move &&
           engine_make_move(&announced, result.announced_move) && announced.halfmove_clock == 100);

    loaded = position_set_from_fen(&first, "7k/8/5KQ1/8/8/8/8/8 w - - 100 50");
    if (loaded) search_best_move(&first, &limits, &result);
    report("Winning mate is preferred to an available draw claim",
           loaded && result.status == SEARCH_MOVE && result.has_move && result.score == EngineMateScore - 1);

    auto mate_limits = limits;
    mate_limits.depth = 6;
    mate_limits.max_time_ms = 0;
    mate_limits.use_book = false;
    mate_limits.bounded_check_extensions = true;
    loaded = position_set_from_fen(&first, "k7/8/2K5/8/8/8/8/7Q w - - 0 1");
    if (loaded) search_best_move(&first, &mate_limits, &result);
    report("Shortest forced mate remains mate in two",
           loaded && result.score == EngineMateScore - 3 && result.stats.check_extensions > 0 &&
           result.stats.max_check_extensions <= 4);
    loaded = position_set_from_fen(&first, "k7/8/8/2K5/8/8/1Q6/8 b - - 1 1");
    if (loaded) search_best_move(&first, &mate_limits, &result);
    report("A lost side chooses the move that delays checkmate",
           loaded && result.score == -EngineMateScore + 4 &&
           move_from_uci("a8a7", &attempt) && result.best_move.from == attempt.from &&
           result.best_move.to == attempt.to);

    loaded = position_set_from_fen(&first, "6kq/8/8/8/8/8/8/KN6 w - - 0 50");
    report("Timeout material is evaluated for the winning side",
           loaded && !engine_can_mate(&first, SIDE_WHITE) && engine_can_mate(&first, SIDE_BLACK));
    loaded = position_set_from_fen(&first, "7k/8/8/8/8/8/8/KNN5 w - - 0 50");
    report("Two knights can still mate with cooperation",
           loaded && !engine_dead_material(&first) && engine_can_mate(&first, SIDE_WHITE));

    loaded = position_set_from_fen(&first, "6k1/7q/8/8/8/8/8/K7 w - - 0 50");
    std::vector<uint64_t> history{first.zobrist_key};
    const char* cycle[] = {"a1a2", "g8f8", "a2a1", "f8g8"};
    bool first_walk = loaded;
    limits.allow_root_claim = true;
    for (int repeat = 1; repeat <= 4 && first_walk; ++repeat) {
        for (const char* uci : cycle) {
            Move move{};
            first_walk = move_from_uci(uci, &move) && engine_make_move(&first, move);
            if (!first_walk) break;
            history.push_back(first.zobrist_key);
        }
        if (!first_walk) break;
        search_best_move_cancelable(&first, &limits, &result, nullptr, history.data(), int(history.size()));
        if (repeat == 1) report("Twofold repetition keeps the game playable", result.status == SEARCH_MOVE);
        if (repeat == 2) {
            report("Threefold repetition is an optional claim", result.status == SEARCH_CLAIM_DRAW);
            search_best_move(&first, &limits, &result);
            report("The same board without history has no repetition claim", result.status == SEARCH_MOVE);
        }
        if (repeat == 4) report("Fivefold repetition is automatic", result.status == SEARCH_AUTOMATIC_DRAW);
    }
    report("All sides of the reversible repetition cycle are legal", first_walk);

    for (const int counter : {99, 100, 149, 150}) {
        const auto fen = "8/4P3/4K3/8/8/8/8/k7 w - - " + std::to_string(counter) + " 50";
        loaded = position_set_from_fen(&first, fen.c_str());
        if (loaded) search_best_move(&first, &limits, &result);
        const bool valid = counter == 150
            ? result.status == SEARCH_AUTOMATIC_DRAW && !result.has_move
            : result.status == SEARCH_MOVE && result.has_move && result.best_move.from == 52 &&
              result.best_move.to == 60 && result.score_kind == SEARCH_SCORE_TABLEBASE;
        report(fen.c_str(), loaded && valid);
    }

    position_set_start(&first);
    limits.use_book = false;
    limits.max_nodes = 1;
    search_best_move(&first, &limits, &result);
    auto next = first;
    report("Tiny node budget leaves a legal incomplete fallback",
           result.status == SEARCH_MOVE && !result.complete && result.nodes == 1 &&
           result.has_move && engine_make_move(&next, result.best_move));
    const std::atomic_bool canceled{true};
    search_best_move_cancelable(&first, &limits, &result, &canceled);
    next = first;
    report("Canceled search is distinguished from exhausting the budget",
           result.status == SEARCH_CANCELED && !result.complete && result.has_move &&
           engine_make_move(&next, result.best_move));

    limits.max_nodes = 0;
    limits.depth = 2;
    limits.randomness = 80;
    search_best_move(&first, &limits, &result);
    next = first;
    bool valid_pv = result.pv_length >= 2 && result.pv[0].from == result.best_move.from &&
        result.pv[0].to == result.best_move.to;
    for (int i = 0; i < result.pv_length; ++i) valid_pv &= engine_make_move(&next, result.pv[i]);
    report("Selected root and principal variation stay coherent with move variety",
           valid_pv && result.bound == SEARCH_EXACT);
    const char* exact_cases[] = {
        "4k3/8/8/8/3q4/8/8/3QK3 w - - 0 1",
        "k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 20",
        "7k/8/5KQ1/8/8/8/8/8 w - - 100 50",
    };
    SearchLimits exact{3, 0, 0, false};
    exact.use_book = exact.use_kpk = exact.use_selectivity = false;
    for (const char* fen : exact_cases) {
        SearchResult oracle{};
        loaded = position_set_from_fen(&first, fen);
        if (!loaded) { report(fen, false); continue; }
        search_best_move(&first, &exact, &result);
        auto reference = exact;
        reference.reference_search = true;
        search_best_move(&first, &reference, &oracle);
        report("PVS agrees with full-window reference", result.score == oracle.score && result.status == oracle.status);
    }
    loaded = position_set_from_fen(&first, "k7/8/2K5/8/8/8/8/7Q w - - 0 1");
    const auto analysis = loaded ? engine_analyse(first, nullptr, nullptr, 0) : std::vector<AnalysisLine>{};
    bool complete_lines = analysis.size() == 3 && analysis[0].evaluation == EngineMateScore - 3;
    bool comparable_lines = complete_lines;
    for (std::size_t i = 0; i < analysis.size(); ++i) {
        const auto& line = analysis[i];
        if (line.moves.empty()) { complete_lines = false; break; }
        auto replay = first;
        for (const auto& move : line.moves) complete_lines &= engine_make_move(&replay, move);
        complete_lines &= line.depth == analysis[0].depth && line.bound == SEARCH_EXACT;
        for (std::size_t j = 0; j < i; ++j) {
            const auto prior = analysis[j].moves.front();
            complete_lines &= prior.from != line.moves[0].from || prior.to != line.moves[0].to;
        }
        auto restricted = exact;
        restricted.depth = line.depth;
        restricted.root_moves = line.moves.data();
        restricted.root_move_count = 1;
        SearchResult independent{};
        search_best_move(&first, &restricted, &independent);
        comparable_lines &= independent.score == line.evaluation;
    }
    report("Study returns distinct legal PVs with comparable full-window scores",
           complete_lines && comparable_lines);

    auto verified = exact;
    verified.use_selectivity = true;
    verified.verified_null = true;
    verified.depth = 8;
    verified.max_nodes = 180000;
    loaded = position_set_from_fen(&first, "r2qrk2/pb2b3/1p2Q1p1/6Bn/2Pp4/8/PP3PPP/3RR1K1 w - - 1 21");
    ChessEngine verifier;
    if (loaded) verifier.search(&first, &verified, &result);
    auto verified_line = first;
    bool legal_verified_line = result.pv_length > 0;
    for (int i = 0; i < result.pv_length; ++i)
        legal_verified_line &= engine_make_move(&verified_line, result.pv[i]);
    report("Verified null search reaches real confirmations and respects the node limit",
           loaded && result.stats.null_verifications > 0 && result.nodes <= verified.max_nodes &&
           result.has_move && legal_verified_line);

    ChessEngine engines[2];
    const bool configured = engines[0].set_hash_size(1) && engines[1].set_hash_size(1);
    position_set_start(&first);
    auto correction = exact;
    correction.depth = 7;
    correction.max_nodes = 80000;
    correction.use_selectivity = true;
    correction.pawn_correction = true;
    auto first_job = std::async(std::launch::async, [&] {
        SearchResult answer{};
        engines[0].search(&first, &correction, &answer);
        return answer;
    });
    SearchResult other{};
    engines[1].search(&first, &correction, &other);
    const auto concurrent = first_job.get();
    report("Pawn correction stays bounded and reproducible across concurrent engines",
           configured && concurrent.score == other.score && concurrent.nodes == other.nodes &&
           concurrent.best_move.from == other.best_move.from &&
           concurrent.best_move.to == other.best_move.to &&
           concurrent.stats.correction_samples > 0 &&
           concurrent.stats.correction_samples == other.stats.correction_samples &&
           concurrent.stats.max_correction_cp <= 144 &&
           concurrent.stats.max_correction_cp == other.stats.max_correction_cp);
    EvaluationTrace original{}, mirrored{};
    loaded = position_set_from_fen(&first, "4k3/8/8/8/3P4/8/8/4K3 w - - 0 1") &&
             position_set_from_fen(&second, "4k3/8/8/3p4/8/8/8/4K3 b - - 0 1");
    report("Evaluation is symmetric under color and rank reflection",
           loaded && engine_trace_evaluation(first, original) &&
           engine_trace_evaluation(second, mirrored) && original.score_white == -mirrored.score_white);
    printf("\n");
    return failures;
}

static int run_opening_suite(void) {
    static const struct {
        const char* fen;
        const char* moves[4];
    } cases[] = {
        {NULL, {"e2e4", "d2d4", "c2c4", "g1f3"}},
        {"rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1",
         {"c7c5", "e7e5", "e7e6", "c7c6"}}
    };
    SearchLimits limits = {2, 0, 0, true};
    int failures = 0;

    printf("== Opening Book Suite ==\n");
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        Position pos;
        bool seen[4] = {false};
        int distinct = 0;

        if (cases[i].fen == NULL) {
            position_set_start(&pos);
        } else if (!position_set_from_fen(&pos, cases[i].fen)) {
            return failures + 1;
        }

        for (int attempt = 0; attempt < 64; ++attempt) {
            limits.seed = 37 + attempt;
            Position next = pos;
            SearchResult result;
            char uci[6];
            search_best_move(&pos, &limits, &result);
            if (result.depth_reached != 0 || !engine_make_move(&next, result.best_move)) {
                distinct = 0;
                break;
            }
            move_to_uci(result.best_move, uci);
            for (int m = 0; m < 4; ++m) {
                if (!seen[m] && strcmp(uci, cases[i].moves[m]) == 0) {
                    seen[m] = true;
                    distinct++;
                }
            }
        }

        printf("[%s] %s | sampled %d of 4 main lines\n",
               distinct == 4 ? " OK " : "FAIL",
               cases[i].fen == NULL ? "White's first move" : "Black's replies to 1.e4",
               distinct);
        failures += distinct != 4;
    }

    printf("\n");
    return failures;
}

/* Prints CLI usage for bench tool. */
static int run_move_review_suite() {
    constexpr auto hangingQueen = "4k3/8/8/8/4q3/8/4Q3/4K3 w - - 0 40";
    struct ReviewCase {
        const char* fen;
        const char* move;
        const char* beforeOpponent;
        MoveGrade grade;
    };
    const ReviewCase cases[] = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "e2e4", nullptr, MoveGrade::Book},
        {hangingQueen, "e1d1", nullptr, MoveGrade::Blunder},
        {hangingQueen, "e1d1", "4k3/8/8/8/3q4/8/4Q3/4K3 b - - 0 39", MoveGrade::Miss},
        {hangingQueen, "e2e4", nullptr, MoveGrade::Great},
        {"3q1r1k/6pp/4Q2N/8/8/8/8/K7 w - - 0 42", "e6g8", nullptr, MoveGrade::Brilliant},
        {"7k/8/5KQ1/8/8/8/8/8 w - - 0 50", "g6g7", nullptr, MoveGrade::Best},
    };
    int failures = 0;
    for (const auto& test : cases) {
        Position before{};
        Position beforeOpponent{};
        Move move{};
        if (!position_set_from_fen(&before, test.fen) || !move_from_uci(test.move, &move) ||
            (test.beforeOpponent && !position_set_from_fen(&beforeOpponent, test.beforeOpponent))) {
            ++failures;
            continue;
        }
        const auto result = engine_review_move(before, move,
            test.beforeOpponent ? &beforeOpponent : nullptr, nullptr, 0, nullptr, 0);
        if (result.grade != test.grade || result.expectedPointsLost < 0 || result.expectedPointsLost > 1) {
            printf("FAIL review %s got grade %d, expected %d\n", test.move,
                   static_cast<int>(result.grade), static_cast<int>(test.grade));
            ++failures;
        }
    }
    return failures;
}

static bool parse_number(std::string_view text, uint64_t& value)
{
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

static int run_position_bench(int argc, char** argv)
{
    SearchLimits limits{5, 0, 0, false};
    limits.use_book = limits.use_kpk = false;
    std::string fen, suite, network_path;
    bool json = false, divide = false, verify = false, unmake = false, evaluation = false;
    int perft = 0, repeats = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--json") { json = true; continue; }
        if (option == "--verify") { verify = true; continue; }
        if (option == "--unmake") { unmake = true; continue; }
        if (option == "--eval") { evaluation = true; continue; }
        if (option == "--reference") { limits.reference_search = true; continue; }
        if (option == "--book") { limits.use_book = true; continue; }
        if (option == "--bounded-checks") { limits.bounded_check_extensions = true; continue; }
        if (option == "--verified-null") { limits.verified_null = true; continue; }
        if (option == "--pawn-correction") { limits.pawn_correction = true; continue; }
        if (option == "--kpk") { limits.use_kpk = true; continue; }
        if (i + 1 == argc) return 2;
        const std::string_view operand = argv[++i];
        if (option == "--fen") { fen = operand; continue; }
        if (option == "--nnue-reference") { network_path = operand; continue; }
        if (option == "--suite") { suite = operand; continue; }
        uint64_t value = 0;
        if (!parse_number(operand, value) || !value) return 2;
        if (option == "--nodes") limits.max_nodes = value;
        else if (option == "--depth" && value <= EngineMaxDepth) limits.depth = int(value);
        else if (option == "--movetime" && value <= INT_MAX) limits.max_time_ms = int(value);
        else if (option == "--repeat" && value <= 100) repeats = int(value);
        else if ((option == "--perft" || option == "--divide") && value <= 12) {
            perft = int(value);
            divide = option == "--divide";
        } else return 2;
    }
    if (!fen.empty() && !suite.empty()) return 2;
    NnueReference network;
    if (!network_path.empty() && (!evaluation || !network.load(network_path))) {
        std::cerr << "Could not load a valid reference model for --eval.\n";
        return 2;
    }
    std::vector<std::string> fens;
    if (!suite.empty()) {
        std::ifstream input(suite);
        for (std::string line; std::getline(input, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty() && line.front() != '#') fens.push_back(line);
        }
        if (!input.eof() || fens.empty()) {
            std::cerr << "Could not read position suite: " << suite << '\n';
            return 2;
        }
    } else {
        fens.push_back(fen.empty()
            ? "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1" : fen);
    }

    if (!perft && !evaluation && !engine_set_hash_size(64)) {
        std::cerr << "Could not allocate benchmark hash table.\n";
        return 2;
    }
    for (const auto& test : fens) {
        Position position{};
        const bool loaded = perft ? position_set_perft_fixture(&position, test.c_str())
                                  : position_set_from_fen(&position, test.c_str());
        if (!loaded) {
            std::cerr << "Invalid FEN: " << test << '\n';
            return 2;
        }
        if (evaluation) {
            EvaluationTrace trace{};
            if (!engine_trace_evaluation(position, trace)) return 1;
            std::cout << "{\"fen\":" << std::quoted(test) << ",\"score_white\":" << trace.score_white
                      << ",\"phase\":" << trace.phase << ",\"middlegame\":[";
            for (int i = 0; i < EngineEvaluationTerms; ++i)
                std::cout << (i ? "," : "") << trace.middlegame[i];
            std::cout << "],\"endgame\":[";
            for (int i = 0; i < EngineEvaluationTerms; ++i)
                std::cout << (i ? "," : "") << trace.endgame[i];
            std::cout << "]";
            if (!network_path.empty()) {
                if (verify && !network.verify_transitions(position)) {
                    std::cerr << "Neural accumulator or SIMD parity failed for " << test << '\n';
                    return 1;
                }
                std::cout << ",\"nnue_reference\":" << std::setprecision(9) << network.evaluate(position)
                          << ",\"nnue_quantized\":" << network.evaluate_quantized(position);
            }
            std::cout << "}\n";
            continue;
        }
        for (int run = 1; run <= repeats; ++run) {
            if (perft) {
                if (divide) {
                    MoveList legal;
                    generate_legal_moves(&position, &legal);
                    uint64_t total = 0;
                    for (int i = 0; i < legal.count; ++i) {
                        auto next = position;
                        position_state::Undo undo;
                        const auto move = legal.moves[i];
                        if (!position_state::make(next, move, undo) ||
                            (verify && (next.zobrist_key != position_compute_zobrist(&next) ||
                                        next.pawn_key != position_compute_pawn_key(&next) ||
                                        !position_is_playable(&next)))) {
                            std::cerr << "Illegal or inconsistent child of " << test << '\n';
                            return 1;
                        }
                        if (verify) {
                            auto rebuilt = next;
                            position_refresh_occupancy(&rebuilt);
                            if (!same_position(rebuilt, next)) {
                                std::cerr << "Incremental board evaluation drifted for " << test << '\n';
                                return 1;
                            }
                        }
                        const auto count = unmake ? perft_unmake(next, perft - 1) : perft_recursive(&next, perft - 1);
                        position_state::unmake(next, move, undo);
                        if (verify && !same_position(next, position)) {
                            std::cerr << "Unmake did not restore " << test << '\n';
                            return 1;
                        }
                        total += count;
                        char uci[6];
                        move_to_uci(move, uci);
                        if (json)
                            std::cout << "{\"move\":\"" << uci << "\",\"nodes\":" << count << "}\n";
                        else
                            std::cout << uci << ' ' << count << '\n';
                    }
                    if (json) std::cout << "{\"total\":" << total << "}\n";
                    else std::cout << "total " << total << '\n';
                } else {
                    const auto start = std::chrono::steady_clock::now();
                    const auto nodes = unmake ? perft_unmake(position, perft) : perft_recursive(&position, perft);
                    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - start).count();
                    if (json) std::cout << "{\"depth\":" << perft << ",\"nodes\":" << nodes
                                        << ",\"time_us\":" << micros << "}\n";
                    else std::cout << nodes << '\n';
                }
                continue;
            }

            engine_reset_transposition_table();
            SearchResult result{};
            const auto start = std::chrono::steady_clock::now();
            search_best_move(&position, &limits, &result);
            const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - start).count();

            char best[6] = "0000";
            if (result.has_move) move_to_uci(result.best_move, best);
            const auto& stats = result.stats;
            const auto nps = micros > 0 ? uint64_t(1000000.0 * result.nodes / micros) : 0;
            if (json) {
                std::cout << "{\"fen\":" << std::quoted(test) << ",\"run\":" << run
                          << ",\"requested_depth\":" << limits.depth << ",\"node_limit\":" << limits.max_nodes
                          << ",\"movetime_ms\":" << limits.max_time_ms << ",\"book\":" << (limits.use_book ? "true" : "false")
                          << ",\"kpk\":" << (limits.use_kpk ? "true" : "false") << ",\"threads\":1"
                          << ",\"node_convention\":\"recursive positions entered, excluding the root\""
                          << ",\"bestmove\":\"" << best << "\",\"score\":" << result.score
                          << ",\"depth\":" << result.depth_reached << ",\"seldepth\":" << stats.seldepth
                          << ",\"time_us\":" << micros << ",\"nodes\":" << result.nodes << ",\"nps\":" << nps
                          << ",\"normal_nodes\":" << stats.normal_nodes << ",\"qnodes\":" << stats.qnodes
                          << ",\"tt_probes\":" << stats.tt_probes << ",\"tt_hits\":" << stats.tt_hits
                          << ",\"tt_cutoffs\":" << stats.tt_cutoffs << ",\"beta_cutoffs\":" << stats.beta_cutoffs
                          << ",\"first_move_cutoffs\":" << stats.first_move_cutoffs
                          << ",\"cutoff_move_index_sum\":" << stats.cutoff_move_index_sum
                          << ",\"aspiration_retries\":" << stats.aspiration_retries
                          << ",\"lmr_reductions\":" << stats.lmr_reductions
                          << ",\"lmr_researches\":" << stats.lmr_researches << ",\"null_attempts\":" << stats.null_attempts
                          << ",\"check_extensions\":" << stats.check_extensions
                          << ",\"max_check_extensions\":" << stats.max_check_extensions
                          << ",\"correction_samples\":" << stats.correction_samples
                          << ",\"max_correction_cp\":" << stats.max_correction_cp
                          << ",\"null_cutoffs\":" << stats.null_cutoffs
                          << ",\"null_verifications\":" << stats.null_verifications
                          << ",\"null_refutations\":" << stats.null_refutations
                          << ",\"tablebase_hits\":" << stats.tablebase_hits << ",\"status\":" << int(result.status)
                          << ",\"score_kind\":" << int(result.score_kind) << ",\"bound\":" << int(result.bound)
                          << ",\"complete\":" << (result.complete ? "true" : "false") << ",\"pv\":[";
                for (int i = 0; i < result.pv_length; ++i) {
                    char uci[6];
                    move_to_uci(result.pv[i], uci);
                    std::cout << (i ? "," : "") << std::quoted(uci);
                }
                std::cout << "]}\n";
            } else {
                std::cout << best << " score " << result.score << " depth " << result.depth_reached
                          << " seldepth " << stats.seldepth << " nodes " << result.nodes << " nps " << nps << '\n';
            }
        }
    }
    return 0;
}

static void print_usage(const char* exe_name) {
    printf("Usage: %s [--quick] [--perft] [--tactics]\n", exe_name);
    printf("  --quick   Run reduced perft depths (faster)\n");
    printf("  --perft   Run only perft suite\n");
    printf("  --tactics Run tactical and opening book suites\n");
    printf("  [--fen FEN | --suite FILE] [--depth N] [--nodes N] [--movetime MS]\n");
    printf("  [--perft N | --divide N] [--repeat N] [--json] [--eval] [--verify] [--book] [--kpk]\n");
    printf("  [--reference] [--bounded-checks] [--verified-null] [--pawn-correction]\n");
}

int main(int argc, char** argv) {
    bool quick_mode = false;
    bool run_perft = true;
    bool run_tactics = true;
    int failures = 0;

    engine_init();
    engine_reset_transposition_table();

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--fen" || arg == "--suite" || arg == "--depth" || arg == "--nodes" ||
            arg == "--movetime" || arg == "--divide" || arg == "--json" || arg == "--repeat" ||
            arg == "--book" || arg == "--eval" || arg == "--reference" || arg == "--bounded-checks" || arg == "--verified-null" || arg == "--pawn-correction" || arg == "--kpk" || (arg == "--perft" && i + 1 < argc && argv[i + 1][0] != '-')) {
            const int code = run_position_bench(argc, argv);
            if (code) std::cerr << "Invalid benchmark arguments (see --help).\n";
            return code;
        }
    }

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--quick") == 0) {
            quick_mode = true;
        } else if (strcmp(argv[i], "--perft") == 0) {
            run_tactics = false;
        } else if (strcmp(argv[i], "--tactics") == 0) {
            run_perft = false;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            print_usage(argv[0]);
            return 2;
        }
    }

    if (!run_perft && !run_tactics) {
        print_usage(argv[0]);
        return 2;
    }

    if (run_perft) {
        failures += run_perft_suite(quick_mode);
    }
    if (run_tactics) {
        failures += run_tactical_suite();
        failures += run_rules_suite();
        failures += run_opening_suite();
        failures += run_move_review_suite();
    }

    if (failures == 0) {
        printf("All engine benchmarks passed.\n");
        return 0;
    }

    printf("Engine benchmark failures: %d\n", failures);
    return 1;
}
