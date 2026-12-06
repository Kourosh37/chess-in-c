# Chess37 — Engine Strength Engineering Roadmap
**An implementation-ready plan toward competitive, Stockfish-class chess-engine engineering**

**Repository:** [Kourosh37/chess-in-c](https://github.com/Kourosh37/chess-in-c)\
**Audited revision:** [040788c1bfc35377da6fddca5301834668355524](https://github.com/Kourosh37/chess-in-c/tree/040788c1bfc35377da6fddca5301834668355524)\
**Audit date:** 2026-12-06\
**Scope:** Independent Chess37 engine, search, evaluation, move generation, time control, endgames, analysis, portability, regression testing and strength measurement. Existing GUI and networking should continue working. No upstream repository changes have been made.

> Goal: make Chess37 as strong as reasonably possible while preserving its independent identity. Stockfish is the benchmark, not a promise of an attainable Elo or an instruction to copy Stockfish's implementation. Modern Stockfish has years of tuning, neural-network training and distributed game testing. Closing the gap requires a sustained engineering and experimentation program, not merely collecting algorithms.


**Implementation tracking.** The [engine progress report](docs/engine-progress.md) lists implemented changes, measured results, experimental options, and acceptance checks that remain open.

## Contents

1. [Baseline and evidence](#1-baseline-and-evidence)
2. [Master task register](#2-master-task-register)
3. [Phase A — correctness and observability](#3-phase-a--correctness-and-observability)
4. [Phase B — engine speed](#4-phase-b--engine-speed)
5. [Phase C — search strength](#5-phase-c--search-strength)
6. [Phase D — evaluation and endgames](#6-phase-d--evaluation-and-endgames)
7. [Phase E — neural evaluation](#7-phase-e--neural-evaluation)
8. [Phase F — production and scaling](#8-phase-f--production-and-scaling)
9. [Phase G — continuous strength measurement](#9-phase-g--continuous-strength-measurement)
10. [Execution rules and release gates](#10-execution-rules-and-release-gates)
11. [References](#11-references)

## 1. Baseline and evidence

### 1.1 What already works

Do not rewrite the engine wholesale. Chess37 already has bitboards, precomputed king/knight/pawn attacks, legal move filtering, Zobrist hashing, negamax, alpha-beta, iterative deepening, PVS, aspiration windows, transposition tables (TT), check extensions, quiescence, null move, reverse/forward futility, LMR, LMP, killer/history ordering, approximate SEE, tapered PeSTO-inspired evaluation, an opening book, and a KPK endgame table. Preserve these until controlled tests justify changes.

Engine source is C++17 despite the repository name. The core does not require Qt. The public structures are in [include/types.h](https://github.com/Kourosh37/chess-in-c/blob/040788c/include/types.h) and [include/engine.h](https://github.com/Kourosh37/chess-in-c/blob/040788c/include/engine.h). Core files: [bitboard.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/engine/bitboard.cpp), [movegen.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/engine/movegen.cpp), [search.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/engine/search.cpp), [kpk.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/engine/kpk.cpp), [kpk.hpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/engine/kpk.hpp). Integration: [game_state.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/core/game_state.cpp), [game_controller.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/src/qt/game_controller.cpp), [engine_bench.cpp](https://github.com/Kourosh37/chess-in-c/blob/040788c/tools/engine_bench.cpp).

### 1.2 Measured baseline

Measurements from the original audit, GCC release build with `-O3 -march=native -pthread`, Intel Xeon Platinum 8573C (virtualized environment). The stock CMake executable could not be built because CMake was unavailable on the audit host, so the same source files were compiled directly. The engine, not the full Qt application, was tested.

| Perft case | Depth | Expected and actual nodes | Wall time |
|---|---:|---:|---:|
| Initial position | 5 | 4,865,609 | 749 ms |
| Kiwipete | 4 | 4,085,603 | 792 ms |
| Endgame EP | 5 | 674,624 | 67 ms |
| Complex Castling | 4 | 1,371,859 | 202 ms |

All built-in quick/full perft, eight tactical cases, seven rule cases and two opening variety cases passed. Additionally, 4,772 positions sampled from 50 random legal games using python-chess (seed 37) produced zero move-set differences. These results establish a useful correctness baseline, not exhaustive proof.

Independent Bratko–Kopec suite: 24 positions, 900 ms/position, single thread, fresh TT for each position, normal book setting, Chess37 depth cap 18 (not the Casual UI preset of 5). Chess37 matched 8/24 benchmark answers; Stockfish 11 matched 19/24. A different answer is not automatically a blunder. The suite is small and cannot establish Elo. Chess37 matches: BK.01, .05, .08, .12, .15, .16, .18, .21.

**Same-position speed comparison** (single search thread each, SF11 compiled `ARCH=x86-64-modern`, 64 MiB hash, Chess37 default approximately 48 MiB, fresh table, timing varies with host load):

| Kiwipete budget | Chess37 completed depth | Chess37 nodes | SF11 last reported depth | SF11 nodes |
|---|---:|---:|---:|---:|
| 900 ms | 5 | 126,208 | 18 | 1,293,989 |
| 3,400 ms | 7 | 439,552 | 22 | 4,940,397 |
| 12,000 ms | 8 | 1,670,400 | 25 | 15,521,101 |

Both selected e2a6 in all three runs. At 12 seconds the reported rates were approximately 139k and 1.29M nodes/s respectively. Node definitions, depth reductions, reporting conventions and hash sizes differ; this is directional, not a claim that one engine does identical work nine times faster.

Additional Chess37 runs:

| Position | Budget | Best | Completed depth | Nodes |
|---|---:|---|---:|---:|
| Italian-like middlegame | 3400 ms | c1g5 | 6 | 463,872 |
| Queen's pawn middlegame | 3400 ms | f3e5 | 7 | 429,056 |
| Same queen's pawn position | 12000 ms | d4c5 | 9 | 1,514,240 |
| Rook/pawn endgame | 3400 ms | b4f4 | 8 | 1,937,920 |

SF11 chose c1g5, d4c5 and b4f4 on the respective positions. The comparison is with Stockfish **11**, a deliberately historical classical baseline; no claim is made about the gap in Elo to the newest Stockfish.

Reproduction FENs (in table order):
```text
r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1
r1bq1rk1/ppp2ppp/2np1n2/2b1p3/2B1P3/2NP1N2/PPP2PPP/R1BQ1RK1 w - - 0 8
r2q1rk1/pp2bppp/2n1pn2/2pp4/3P4/2PBPN2/PPQN1PPP/R1B2RK1 w - - 0 10
8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1
```

UI presets in `src/core/game_state.cpp:27–32`: Beginner 2 ply/350 ms; Casual 5/900 ms; Challenging 11/3400 ms; Expert 18/12000 ms. All use randomness 0; first three vary the book, Expert chooses a deterministic book move. These are caps, not guarantees. Analysis and practice review are separately capped at 6 ply/750 ms and 5 ply/400 ms.

### 1.3 Interpretation

- **Correctness:** strong foundation for normal legal positions. New boundary defects were reproduced on invalid FENs (A03).
- **Primary performance hypothesis:** repeated move generation and make, hash recomputation, runtime slider rays, expensive evaluation and weak TT reuse. Exact shares are not yet profiled.
- **Search efficiency:** selective algorithms exist but are restricted to a narrow set of nodes; ordering/TT use and tuning remain major opportunities.
- **Evaluation:** hand-written heuristics are useful but untrained, missing important features and expensive relative to search.
- **Strength:** no calibrated Elo yet; neither speed nor tactical success can be converted directly to Elo.

## 2. Master task register

Legend: **P0** correctness/testing blocker; **P1** high-value next step; **P2** later strength/project; **P3** advanced. **Confirmed** = observed directly in audited source or reproduced. **Risk** = code-level possibility, not an established failure in legal play. **Gap** = missing capability, not necessarily a bug. Every item is deliberately pending.

| Done | ID | Priority | Finding / deliverable | Dependency |
|---|---|---|---|---|
| [ ] | A01 | P0 | Reproducible bench, counters, profiling | — |
| [ ] | A02 | P0 | Full UCI interface, independent engine target | A01 |
| [ ] | A03 | P0 | Strict playable FEN, king capture prevention | A01 |
| [ ] | A04 | P0 | Explicit terminal/claim/cancel status; score contracts | A03 |
| [ ] | A05 | P0 | Deterministic and thread-safe initialization | A01 |
| [ ] | A06 | P0 | Root/TT bound correctness, test oracle | A01,A04 |
| [ ] | A07 | P0 | Repetition, rule-50/75, null path and KPK invariants | A04,A06 |
| [ ] | A08 | P1 | Independent tests, fuzzing, sanitizers | A01,A03 |
| [ ] | A09 | P1 | Hard deadline, complete iteration, search limits | A02,A04 |
| [ ] | B01 | P1 | Fast attack lookups and attack queries | A08 |
| [ ] | B02 | P1 | Board representation / square mailbox | B01 |
| [ ] | B03 | P1 | Incremental Zobrist and occupancy | B02,A07 |
| [ ] | B04 | P1 | Measure copy-make vs make/unmake | B03 |
| [ ] | B05 | P1 | Pin/check-aware generation, tactical-only modes | B01–B04 |
| [ ] | B06 | P1 | TT-aware staged move picker | B05,A06 |
| [ ] | B07 | P1 | Faster, verified SEE | B01,B05 |
| [ ] | B08 | P1 | Clustered TT; history-safe reuse | A06,A07,B06 |
| [ ] | B09 | P1 | Evaluation caches, incremental material/PST | B03 |
| [ ] | B10 | P2 | Release builds, LTO/PGO and portable dispatch | B01–B09 |
| [ ] | C01 | P1 | Exact reference search and root PV handling | A06,B08 |
| [ ] | C02 | P1 | Qsearch redesign, safe pruning | B05,B07,C01 |
| [ ] | C03 | P1 | Better history/continuation/capture ordering | B06,C01 |
| [ ] | C04 | P1 | Tune PVS, aspiration, LMR | C01,C03 |
| [ ] | C05 | P2 | Verified null, RFP, futility, LMP, razoring | C02,C04 |
| [ ] | C06 | P2 | Singular extensions, extension budget, mate distance | C04,C05 |
| [ ] | C07 | P2 | Correction history / internal iterative reductions | C03,C04 |
| [ ] | C08 | P1 | Robust adaptive time management | A09,C01 |
| [ ] | D01 | P1 | Evaluation feature audit and symmetry | A08,B09 |
| [ ] | D02 | P2 | Stronger pawn, mobility, threats, king and space eval | D01 |
| [ ] | D03 | P2 | Texel tuning and held-out validation | D01,D02,G01 |
| [ ] | D04 | P1 | KPK score/distance/claim consistency | A07,C01 |
| [ ] | D05 | P2 | Optional Syzygy WDL/DTZ, conversion endgames | D04 |
| [ ] | D06 | P2 | Opening book controls and evidence-driven repertoire | A02 |
| [ ] | E01 | P2 | Dataset pipeline and license/data provenance | G01,D03 |
| [ ] | E02 | P2 | Small independent NNUE prototype | E01,B04 |
| [ ] | E03 | P2 | Incremental accumulators, quantization, SIMD | E02 |
| [ ] | E04 | P3 | Training, retraining, scaling, neural search retuning | E03,G02 |
| [ ] | F01 | P2 | Engine instances and concurrency-safe TT | A05,B08 |
| [ ] | F02 | P3 | Lazy SMP, thread scaling, memory budgets | F01,C08 |
| [ ] | F03 | P2 | Accurate MultiPV analysis, move grading | A04,C01,D03 |
| [ ] | F04 | P2 | Difficulty presets and device-aware deployment | C08,F03 |
| [ ] | G01 | P0 | Paired-game tournament harness | A02 |
| [ ] | G02 | P1 | SPRT/statistics, test ladder and regression automation | G01 |
| [ ] | G03 | P2 | Portable release matrix and long-run reliability | G02,F01 |

**Order of implementation:** A01–A09 and G01 first; measure baseline; B tasks with isolated commits; C tasks with paired games; D improvements and tuning; E only once the classical engine and dataset pipeline are reliable; then F and continued G. G02 must run throughout strength work, not only at the end. Some work can proceed independently but do not stack unverified patches.

## 3. Phase A — correctness and observability

### A01 — Freeze a reproducible baseline and profile [P0, confirmed gap]

**Where:** `tools/engine_bench.cpp`, `include/types.h`, `src/engine/search.cpp`, CMake.

Current counters do not count every type of terminal node consistently. Depth is completed root iteration, and book/KPK return depth/nodes zero. Time-based benchmarks are noisy. The existing perft is for correctness, not search throughput.

**Implement:**

1. Preserve a tagged baseline executable and record commit, compiler/flags, CPU, architecture, hash, threads, book, seed, FEN and limits.
2. Add CLI bench modes: `--fen`, `--depth`, `--nodes`, `--movetime`, `--perft N`, `--divide N`, `--json`. Separate engine output from human progress. Print bestmove, score, bound, PV, completed depth, seldepth, wall time, nodes, normal nodes, qnodes, NPS, TT probes/hits/cutoffs, beta cutoffs by move index, aspiration retries, LMR re-searches, null attempts/cutoffs and tablebase hits. Count nodes once on entry using a documented convention. Counters disabled or lightweight in release.
3. Make a fixed suite of >=30 diverse valid FENs (quiet, tactical, endgame, in check, high mobility, EP, castling, repetition context) and an external holdout. Disable own book and tablebase shortcuts when measuring core search, with a separate tablebase benchmark.
4. Reproduce fixed-depth and fixed-node runs; compare speed over at least 5 repeats, medians and variation, same compiler/CPU affinity/temperature/hash/threads. Re-run on mobile ARM.
5. Profile release binary with symbols, e.g. Linux `perf record -g -- ./build-engine/chess_engine_bench --quick` and `perf report`; use Instruments/Visual Studio profiler on other targets. Use the actual fixed-search benchmark once added rather than only quick perft. Record inclusive and exclusive costs. Profile first; prioritize observed hotspots.

```bash
# Existing commands
cmake -S . -B build-engine -DCHESS_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine -j
ctest --test-dir build-engine --output-on-failure
./build-engine/chess_engine_bench --perft
./build-engine/chess_engine_bench --quick
# Alternative without CMake (Linux, from repo root)
g++ -std=c++17 -O3 -DNDEBUG -pthread -Iinclude tools/engine_bench.cpp \
  src/engine/{bitboard,movegen,kpk,search}.cpp -o chess_engine_bench
```

**Acceptance:** all original tests still pass; reproducible fixed-node results; JSON includes explicit counter conventions; baseline and patch binaries retained; report top hotspots, no invented speedup estimates.

### A02 — Implement UCI as a standalone engine [P0, gap]

**Where:** new `tools/uci_main.cpp`, optional `src/engine/uci.cpp`; `CMakeLists.txt:399+`; `include/engine.h` and `types.h`. Existing UCI coordinate helpers are not a full protocol.

1. Extract a reusable `chess_engine_core` static library target (engine files + include, Threads) linked by bench, UI and new `chess37_uci`. Avoid Qt and OpenSSL dependencies for engine-only targets.
2. Implement a command-reader thread/main loop and one owned search worker. A command carries a snapshot of position, history, options and limits. Search must never block input handling. Serialize stdout lines, send diagnostics to stderr.
3. Support `uci` (id, options, uciok), `isready` (readyok even during normal search), `ucinewgame` (stop/join then clear relevant caches), `setoption`, `position startpos [moves ...]`, `position fen <six fields> [moves ...]`, `go` (`depth`, `nodes`, `movetime`, `wtime/btime`, `winc/binc`, `movestogo`, `infinite`, `searchmoves`), `stop`, `quit`. Add `ponder/ponderhit` later only if actually implemented. Reject/report malformed requests without corrupting state.
4. Apply canonical moves through checked `engine_make_move` or an equivalent validated parser, build repetition history including root. FEN has no pre-FEN history: document that limit.
5. Add supported options only: `Hash` (MiB, allocate after stopping workers), `Clear Hash`, `Threads` (initially max 1), `OwnBook` (default false for testing), `MultiPV` (only once real), `Move Overhead`, `SyzygyPath` later. Define seed option for repeatability if needed.
6. At completed depth emit `info depth D seldepth S score cp C nodes N nps R time T pv ...`; support mate-in-moves with signed mate scores and lowerbound/upperbound, output only legal PV. Score from side-to-move. Exactly one `bestmove` for each accepted go; `bestmove 0000` when no move. Internal tablebase/game status must not be encoded as fake mate. Stop/join before changing positions or resizing tables. Never simulate claim behavior by illegal moves.

```text
uci
isready
position startpos moves e2e4 e7e5
go depth 5
# wait for bestmove
position startpos
go infinite
stop
quit
```

**Acceptance:** fastchess compliance check; python-chess UCI handshake/play/stop tests; legal bestmoves from 1,000 positions; repeated stop/quit/position changes; terminal 0000; deterministic depth/node search with fixed seed/hash; no extra output. Add CI target with no Qt.

### A03 — Reject invalid playable positions and prevent king captures [P0, reproduced]

**Where:** `bitboard.cpp:347–523` (`position_set_from_fen`), `movegen.cpp:322–525`, and study/manual position setup.

The parser validates number of kings, pawn ranks and en-passant geometry but accepts impossible king adjacency, castling rights without pieces, and positions where the non-moving side is in check. Reproduced against current engine:

| FEN | Observed current behavior | Desired playable behavior |
|---|---|---|
| `8/8/8/8/8/8/4k3/4K3 w - - 0 1` | Accepted; generated e1e2 (king capture) | Reject adjacent kings |
| `4k3/8/8/8/8/8/8/4K3 w KQkq - 0 1` | Accepted inconsistent castling rights | Reject or explicitly normalize rights |
| `4k3/8/8/8/8/8/4R3/4K3 w - - 0 1` | Accepted; generated e2e8 (king capture) | Reject non-moving king in check |

**Implement:**

- Separate permissive board editor representation from validated playable `Position`. Do not require proof that every legal-looking FEN is historically reachable; enforce necessary invariants.
- Parse into temporary position; validate exactly one king each, disjoint pieces, no back-rank pawn, no adjacent kings, sensible piece/pawn counts, valid side, castling pieces on required home squares, valid EP geometry and prior double push consistency, non-moving side not in check. Avoid rejecting the side to move being in check. Fullmove >=1. Specify strict vs lenient FEN handling.
- Reject king captures explicitly in move generation and application. Legal chess ends at checkmate, not king removal.
- `engine_apply_move` is currently designed for trusted generated moves; rename/document internal unchecked primitive and retain a public checked entry point for external requests. Add debug assertions for source/destination, own occupancy, flag/promotion consistency, EP captured pawn, kings present and non-overlapping. Do not add expensive full legality checks to every hot-path call.
- Invalidate UI analysis until editor position passes validation.

**Acceptance:** three regression FENs above; valid positions in check, pinned EP and all standard perft unaffected; failed parse leaves old output unchanged; fuzz malformed strings and arbitrary moves under sanitizers.

### A04 — Explicit result semantics for terminal, canceled and claimable games [P0, confirmed gap]

**Where:** `SearchResult` in types.h; `search_best_move_cancelable` (search.cpp:1629+); `GameController::playAiMove`.

Current response only has best_move/score/depth/nodes. Forced draws can return the first legal move; canceled call can return a default move; review and book return depth zero. Root claim behavior is indirectly inferred in GUI from score <= 0 and `app_claim_draw`.

1. Introduce tagged `SearchStatus { Move, Checkmate, Stalemate, AutomaticDraw, ClaimDraw, Canceled, InvalidPosition }` plus `hasMove`, `scoreKind` (normal, mate, TB bound), `source` (search/book/tablebase), `bound` and optional claim-by-announced-move. Keep existing callers via compatibility wrapper during migration.
2. Check root terminal status first (mate before automatic draw), then optional claim and book/TB. Define claimable draws as a zero-valued option, not forced equality; distinguish root/current claims and claim via intended legal move. Ensure a win can be preferred to a claim. Test UI and UCI separately: game controller handles claim protocol; UCI manager adjudicates per match rules.
3. Never return a fake valid move for a terminal result. For an interrupted search with playable position, use last complete result or safe legal fallback, mark incomplete; distinguish user cancellation from time expiration.
4. Make randomness use exact comparable scores for shortlisted candidates if enabled, not fail-low scores. Current optional randomness selects a move but reports the original best score; fix score/PV together. Presets currently set randomness=0, so not a default-play bug.
5. Use typed score constants: normal eval clamped to a bounded band, TB wins/losses separate, mate score normalized by ply. Verify mate-in-moves sign conversion and distance to mate.
6. Make `GameController`, study controller, LAN integration and benchmark switch on explicit status; never call apply for an invalid/default move.

**Acceptance:** checkmate, stalemate, automatic draws, claimable losing/winning positions, book, TB, cancellation before first depth, timeout, randomness result coherence; GUI tests ensure no phantom move.

### A05 — Deterministic initialization and ownership [P0, confirmed]

`bitboard.cpp:282–296` uses a global bool and time-dependent Zobrist seed. `search.cpp:89–93` also has global TT/generation and book cache; `rand()` drives optional variation.

- Use fixed, documented 64-bit PRNG seed for Zobrist tables to support reproducibility. Use `std::call_once` or immutable generated constants. Do not confuse engine hash with cryptographic identity. Store separate RNG per engine/search with explicit seed, not global rand.
- Give each engine instance owned TT and search state; share immutable attack/book tables only. First make single-threaded calls and TT reset mutually exclusive; do not allow init or reset to race active search.
- Document history uses the same Zobrist table revision. Rebuild history after loading/replaying games, never treat Zobrist as a cross-format persistence guarantee.

**Acceptance:** fixed seed equals across runs; concurrent init under TSan; two independent engines do not alter each other's fixed-node results; reset waits for worker shutdown.

### A06 — Establish bound and score invariants before search optimization [P0, risks]

`negamax` at search.cpp:1300+, root at 1723+, `score_roots` at 1928+. Root scores from narrow-window PVS are not necessarily exact, a root TT entry is probed but not explicitly stored by the root loop, TT write policy is simple, and book/TB/static fallback scores are mixed with searched scores.

1. Build a slow exhaustive full-width negamax + selectable qsearch oracle for low depths using legal movegen. Disable all selectivity/TT/aspiration/book in oracle mode. Establish mate/stalemate/claim semantics first.
2. Preserve original alpha/beta correctly after mate and claim bounds. Tag entries exact/lower/upper based on the effective search window; a null-window fail high or fail low is a bound, never an exact evaluation. Only use TT cutoffs if depth, bound, position and rule context permit. Mate-score TT normalization must round-trip at different plies.
3. Store root best move/score/depth/bound on successful iteration; never overwrite completed result with aborted aspiration pass. Track candidate status per root (exact, lower/upper, unknown). Do not reuse stale aborted-depth scores to select randomized or MultiPV moves.
4. Search score and move provenance together. Preserve a PV via per-ply PV array instead of relying on TT entries alone; validate PV replay and never follow TT indefinitely.
5. Add toggles for TT cutoffs, each prune, reductions, PVS and aspiration in dev build. Differential tests with algorithms disabled should agree at shallow depth, accounting for qsearch changes. Selective features are allowed to differ but must pass tactical/strength gates.

**Acceptance:** forced mate shortest/longest defense tests, synthetic trees for bounds, full-window vs PVS at depth 1–4 on small positions, TT on/off under collision stress; no canceled search writes invalid scores.

### A07 — Preserve draw/repetition semantics under search and hashing [P0, risk]

Current `search_key` (398), `repetitions` (603), `null_ancestor` and draw handling in negamax/qsearch are history-aware. This is valuable. Do not speed up by simply deleting history from keys or treating twofold as an automatic draw.

- Define exact position key (piece placement, side, rights, **legally available** EP), separate rule context (halfmove, repetition history, null path). The present EP hashing intentionally excludes pseudo-legal pinned captures.
- Repetition compare same-side positions within irreversible boundary. Keep game history plus search path, handle current root once; rights loss is irreversible even if halfmove clock does not reset. Never count synthetic null positions as real history.
- Rule unit tests: 2/3/5 repetitions, automatic 75-move and claimable 50-move, claim by intended next move, checkmate precedence, EP/pin/right differences, irreversible reset, root histories with and without pre-FEN moves. Test cycles that reach identical board but different repetition availability.
- Under null, clear EP and flip side/key; track null boundary, avoid repetition and inappropriate rule-derived TT cutoffs/stores. Do not blindly inherit synthetic history as legal game history. Evaluate rule-clock handling before changing it.
- Test KPK shortcuts near 99/100/149/150; TB must honor rule-clock, optional claims and mate precedence. See D04.
- Dead-position detection is a conservative material test, not a general proof no legal mating sequence exists. Do not incorrectly mark KNN vs K as automatic draw merely because forced mate is impossible. Validate timeout adjudication separately from forced-win detection; audit `engine_can_mate` for side-specific mating possibility.

**Acceptance:** previous rule tests plus new context-dependent search oracle, repeated-position wins/draws preserved with TT enabled or disabled; zero illegal claim or timeout adjudication in targeted cases.

### A08 — Independent regression, differential and sanitizer suite [P1, gap]

- Keep all existing perft; add standard perft positions 5 and 6, divide comparisons at mismatches, depth 6 start in nightly, curated promotion/underpromotion/EP discovered-check/double-check/castling-right cases.
- Reference: python-chess for legal moves, board state, FEN, outcome where semantics agree. Run deterministic random legal playout sequences (>=10,000 positions per CI night; >=100,000 for release), compare move **sets**, apply all or sampled moves, compare state and keys after make/unmake. Don't compare raw keys across implementations.
- Add property tests: disjoint bitboards, valid kings, undo exact state, incremental key equals full rebuild, mirror/color symmetry for evaluation, no corrupt state after reject, bounds on list length. Include capture-promotions and same-key EP edge cases.
- Fuzz FEN, move parser, UCI, NNUE file parser and book/tablebase inputs; use ASan + UBSan debug flags; TSan in separate build for concurrency. Avoid measuring release speed under sanitizers.
- Add tactical mate sets, quiet moves, defensive only moves, endgame zugzwang, long forcing lines, horizon effect, repetition traps, wrong-bishop rook pawn, fortress and queen-sacrifice positions. Keep tuning suite separate from final holdout.

**Acceptance:** CI fast tests + nightly deep tests; all original tests pass; no sanitizer reports; save exact seeds and FENs for every failing property.

### A09 — Generalize limits and enforce cancellation/deadlines [P0/P1]

Current depth is clamped to 18, stack cap 128, max_time_ms<=0 means unlimited, time check every 256 counted nodes, and expensive setup/terminal/eval paths may bypass node accounting. UI can ask for a search within time remaining.

- Extend `SearchLimits` with optional depth/node limits, soft/hard milliseconds, game clock/increment/movestogo, infinite, root subset. Explicitly distinguish unset from zero. Use monotonic deadlines with 64-bit duration math; don't overload integer zero ambiguously.
- Remove arbitrary depth 18 engine cap only after stack/extension safeguards, TT depth storage, mate ranges and UCI tests. Keep UI preset limits separately. Reserve ply headroom for qsearch/check extensions, guard every recursive access, budget checks near deadline.
- Check atomic stop on entry, at root/move loop and around expensive work. Count nodes consistently; poll clocks adaptively (e.g., every 256 nodes but shrink interval near deadline). Use an external watchdog signal if useful.
- Record incomplete depth and overshoot; return last fully completed best move and PV. If only one legal move and game mode, handle quickly; analysis may still need score.
- Test no-time/short-time/stop, thermal load and concurrent analysis. Benchmark p50/p95/p99 overshoot, not only average.

**Acceptance:** 1, 10, 50, 900 and 12000 ms stress; node cap deterministic; no hard-deadline regressions, no stack overflow in forcing lines, responsive stop and UCI, legal fallback.

## 4. Phase B — engine speed

Keep the public position/search API stable until integration tests pass. For **performance-only** changes, demand identical fixed-depth scores and moves (except explicitly documented tie ordering) before judging throughput. For changed search trees, require match tests.

### B01 — Replace runtime sliding-piece ray walks [P1, confirmed]

**Where:** `bitboard.cpp:612–680`, `engine_is_square_attacked` (692+); callers in movegen, SEE and evaluation.

Each bishop/rook attack scans four directions square by square. These functions are reused many times per evaluation. Establish the current profiler share before implementation.

**Implementation:**

1. Create `attacks.hpp/.cpp`; retain old routines as test oracle. Define a relevant occupancy mask for each square and slider (exclude outer board edges in each direction). Enumerate all subsets of the mask; generate true attacks with slow rays.
2. Implement a portable lookup first: magic multiplication with a per-square unsigned 64-bit multiplier, shift and flat table offset. Generate/test magic constants offline; accept a collision only when the attack bitboard is identical. Use defined unsigned overflow.
3. Add an optional BMI2 `_pext_u64(occupancy, mask)` implementation on compatible x86; build separately or runtime-dispatch after CPU feature detection. Use portable magic on ARM/mobile/older x86. Benchmark rather than assuming PEXT is faster on every CPU.
4. Use reverse attack lookup at the attacked square instead of walking every attacker: pawn attackers from the opposite-color pawn attack table, knights/kings from target lookups, slider intersections with enemy bishop/queen or rook/queen bitboards.
5. Centralize `attackers_to(square, occupancy, color)`. Pass occupancy explicitly for hypothetical moves, castling and SEE. Aim to compute own/opponent aggregate attack maps only when needed.

```cpp
// Conceptual example; table initialization and verified masks are required.
Bitboard rook_attacks(int sq, Bitboard occ) {
    const auto& m = rookMagic[sq];
    return rookTable[m.offset + (((occ & m.mask) * m.magic) >> m.shift)];
}
```

**Acceptance:** exhaustive equality on every relevant blocker subset for all 64 squares and both slider types; random full occupancy tests; perft unchanged; report attack microbench, fixed-node search and mobile memory cost.

### B02 — Avoid scanning piece types for every move [P1, confirmed]

**Where:** `Position` (types.h), `position_piece_at` (bitboard.cpp:760), `apply_move_internal`, `score_capture`, SEE.

Keep bitboards, add a 64-byte square mailbox (piece/color encoding, EMPTY sentinel) for O(1) source/destination queries. Optionally cache king square per side, material counts and non-pawn material. Initialize from FEN and start position; compact move can encode from, to, promotion/flags and use position mailbox to look up moving/captured type. Do not maintain redundant state without debug invariant checks.

- Define `put_piece`, `remove_piece`, `move_piece` primitives that update mailbox and bitboards together.
- Preserve existing API behavior and validate promotion/capture/castling.
- If copy-make remains initially, measure the extra Position bytes; mailbox may trade faster queries for more bandwidth. Use make/unmake in B04 only when benchmarks justify it.
- Consider compact `Move` representation separate from sorting score; store score as int32 in move picker, avoid saturating int16 priorities. Currently `sort_moves` clamps scores; e.g. TT plus capture/promote may tie at 32767.

**Acceptance:** reconstruct mailbox from bitboards in debug tests; differential tests across all move types; profile fixed-depth speed and cache footprint.

### B03 — Incremental occupancy and Zobrist keys [P1, confirmed]

**Where:** `movegen.cpp:322–479`, `bitboard.cpp:306–318,527–593`.

The current move path rebuilds occupancy by OR-ing all piece sets and recomputes full Zobrist key for every real search child. Legal filtering skips the key but still recomputes occupancy.

Implement incremental update:

1. XOR old legal EP file key and old castling-rights key out **before** modifying the position. Preserve old legal-EP state or compute it once.
2. XOR moving piece at from, captured piece at to (or EP capture square), and placed piece at to (promotion type). Update bitboard/mailbox/occupancy for each add/remove. For castling update the rook from and to.
3. Recompute rights with square masks (rights lost by king/rook move or rook capture). XOR new castling key, side key; set new EP candidate, refresh legality-aware EP key using new side/occupancy. Set halfmove/fullmove correctly. No need to recompute all piece keys.
4. Null move has its own operation: ep rights cleared, side toggled, rule context managed per A07. Keep full rebuild function as reference.
5. Use a distinct pawn-only hash and optionally material hash for B09. Incremental state must be updated for pawn promotion and EP.

```cpp
// Conceptual sequence for ordinary move; handle all special cases explicitly.
key ^= castleKey[oldRights];
if (oldLegalEpFile >= 0) key ^= epKey[oldLegalEpFile];
key ^= pieceKey[moving][from];
if (captured != EMPTY) key ^= pieceKey[captured][captureSquare];
key ^= pieceKey[placed][to];
// castling rook deltas, occupancy updates, rights update here
key ^= castleKey[newRights] ^ sideKey;
if (newLegalEpFile >= 0) key ^= epKey[newLegalEpFile];
```

**Acceptance:** after every make/unmake in random games and exhaustive special cases, incremental key == `position_compute_zobrist`, occupancy == full rebuild; same-key on unavailable EP/pinned EP and different-key on legal EP; perft unchanged.

### B04 — Benchmark copy/make versus make/unmake [P1, confirmed design, not a correctness bug]

`Position next = *pos` occurs in search, legal filtering, SEE and perft. After B02/B03, compare performance of the existing copy approach against in-place make/unmake; do not assume one is universally faster.

- Introduce `StateInfo`/ `UndoState` per ply, holding previous key(s), rights, EP, clocks, captured piece/square, incremental evaluation state, previous state pointer or index. Store only reversible metadata; undo piece changes with inverse operations. No heap allocation on the hot path.
- In search: make validated/pseudo-legal move, search child, unmake on **every** exit including cutoff, time stop, exception-free cancellation. A scope guard can help debug reliability.
- In legal generation: either use fast pin check (B05) or make/unmake to confirm legality. Keep old immutable wrapper for GUI and comparison.
- Maintain independent states per thread, never mutate a shared Position. Use two versions with feature flag to measure.

**Acceptance:** snapshot byte-independent semantic equality after unmake for all moves; exact restored key and clocks; fixed-depth result parity; compare performance, stack and data-cache traffic. Prefer the faster reliable implementation.

### B05 — Direct legal generation and dedicated move classes [P1, confirmed inefficiency]

**Where:** `movegen.cpp:266–505`; search currently calls generate_legal_moves at most nodes.

Current generation creates all pseudo-legal moves, copies and makes each, then checks the king; search makes chosen moves again. Qsearch also generates quiet moves it will discard.

- First expose modes: ALL, CAPTURES (including EP/capture promotions), QUIET_PROMOTIONS, QUIETS, EVASIONS, optionally QUIET_CHECKS. Keep known-good filter for fallback.
- Compute checkers and pinned pieces from king rays. No check: non-king moves obey pin line; single check: moves capture checker or interpose on between-mask; double check: king moves only. Use precomputed between/line masks.
- King destination safety must account for king origin removed, captured piece removed and resulting slider rays. Castle checks original, transit and final squares with proper occupancy. EP special case needs a post-EP occupancy check because two pawns disappear from a rank/file.
- Avoid generating every quiet move if TT/captures cut off. `has_legal_move` should short circuit. For normal non-check tactical-only qsearch, retain correct stalemate check even when no tactical moves exist.
- Keep all four promotions; do not accidentally drop quiet underpromotions or checking EP moves.

**Acceptance:** match old generator and python-chess on >=100k legal positions; all standard perft/divide unchanged, promotion and double-check edge cases; profile movegen and end-to-end NPS. Reject any speed gain with move-set mismatch.

### B06 — Staged move picker [P1, confirmed]

**Where:** `score_move`, `sort_moves` (722–782), `sort_root_moves_by_previous_scores` (793), negamax.

Full insertion-sort and full SEE scoring occur before the first move, even if an early TT move cuts off. TT probe itself currently occurs after legal generation.

Implement per-node picker:

1. Validated TT move first, if available and applicable. Check pseudo-legality and legality, even if hash matches.
2. Winning/equal captures and promotions (capture history + SEE/MVV-LVA; don't discard a sacrifice solely for SEE).
3. Killer/counter moves if quiet, legal, not duplicate.
4. Quiets selected by partial ordering/history, not necessarily full sorting.
5. Losing captures last; eventually search unless a separately tested prune applies.
6. In check use evasion-specific list; qsearch only tactical categories and legal evasions. Ensure no move omitted or duplicated. Cache generated stages in a bounded stack-local picker.
7. Move TT probe earlier after necessary terminal/draw checks; when a TT cutoff is safe, skip extra work. Optimize terminal handling carefully: mate and stalemate must not be falsely returned as eval or rule draw.

**Acceptance:** picker emits exactly the legal move set where no pruning is enabled; TT/first-move beta-cutoff fraction increases or cost falls; no promotion loss, no duplicate; strength tests.

### B07 — Efficient SEE and capture classification [P1, confirmed]

**Where:** `recapture_gain`, `losing_exchange` (687–721). Current recursive approach copies a position on recapture, checks legality, picks the first legal least-valuable attacker and returns only a losing/not-losing decision. It is used in ordering, not pruning.

- Implement `see_ge(pos, move, threshold)` using attacker bitboards and dynamic occupancy. Remove moving/captured pieces; expose x-rays as occupancy changes; alternate least valuable **legal** recaptures; backward minimax or gain array, early threshold exits where correct.
- Account for pinned attackers, legal king recaptures, capture-promotions and EP when classifying. Quieter promotions need correct placed value. If uncertain use conservative classification; do not silently treat special captures as safe for pruning.
- Keep existing and a small exhaustive legal recapture oracle as differential tests (least-valuable heuristic is not necessarily globally exact when same-value attackers change x-rays/pins). Specify which approximations are allowed.
- Use SEE first for ordering; only later enable pruning with safe exclusions in C02/C05.

**Acceptance:** curated exchange/x-ray/pin/EP/promotion test, no king capture, verify threshold behavior; instrument SEE calls and cost; self-play strength improves or remains non-inferior.

### B08 — Transposition table redesign and graph-history interaction [P1, confirmed bottleneck/risk]

**Where:** `TTEntry`, `g_tt` (14–93), `search_key` (398–404), probe/store (1346–1517), root probe (1723).

Current direct-mapped 2^21 entries, sizeof(entry)=24 on audited build (~48 MiB). Different history paths to the same board commonly produce different keys; complete history sum reduces transposition sharing. Replacement favors new generation or depth; no configurable size, clustered buckets, cached eval or explicit PV metadata.

**Implement in stages:**

- Create `TranspositionTable` class with configurable MiB, power-of-two bucket count, 2–4 entries per cache-friendly bucket, full 64-bit verification initially, generation/age, depth, bound, best move, normalized score and optional static eval. Do not compress mate values into int16 without revising ranges and proving no overflow.
- Probe all slots; prefer same key, empty, then low-quality shallow/old entries. Keep deeper useful exact scores and good move when replacement has no move. Reset generations safely on wrap; add hashfull and hit statistics.
- Separate immutable board key used for bucket indexing/move ordering from path context used for score validity. **Safe first approach:** store full board key + conservative rule context; allow legal TT move reuse across different histories but only reuse score bounds with compatible context. A richer context may still reduce reuse. Never remove history guards simply to increase hit rate. Study GHI [R5].
- Experiment with more aggressive score reuse only as a later separately verified strength/correctness patch. Use halfmove/repetition guards, path-dependent draw flag, conservative no-cutoff near rule thresholds, no invalid null subtree bounds. Exact general GHI resolution is nontrivial; document any approximation and test same-board/different-history pairs.
- Probe before unnecessary move scoring. Keep terminal/rule adjudication correct. Store root successful result (A06). Optionally cache static evaluation independently of draw-dependent values.
- Concurrency: single-owner now; see F01 before sharing.

**Acceptance:** compare fixed-node depth/hit and cutoff metrics; adversarial collisions (tiny TT), near-mate normalization, different history and rule clocks vs no-TT oracle; no false exact result from incomplete search; game tests for replacement settings. Compare multiple hash sizes including 8/16/64/256 MiB.

### B09 — Incremental classical evaluation and pawn cache [P1, confirmed]

**Where:** `evaluate_for_side` (1192), pawn_structure_score/mobility_score/king_safety_score/piece_safety_score (830–1101).

- Split evaluation into cheap incrementally maintained material + MG/EG PST + game phase, then cached pawn features and dynamic attacks/mobility/king features.
- Update sums using piece-add/remove deltas at make/unmake. Clamp phase at evaluation, not during incremental arithmetic so promoted pieces are handled.
- Pawn hash keyed by pawn bitboards (both colors); cache purely pawn-dependent data: isolated/doubled/passed masks, pawn attacks, structure mg/eg. King-dependent passer and shelter terms must use king squares separately or include appropriate king key. Do not key mobility/rook attacks only by pawns.
- Build shared attack maps (by color/type, double attacks) once per eval as needed. Use cached or incremental material to recognize trivial endgames. Consider lazy eval only as a separately tested search heuristic, not as a replacement for accurate leaf score.
- Split full debug eval and optimized eval; compare numerically at random nodes. Instrument eval calls/time, pawn hits and NPS.

**Acceptance:** bitwise or defined rounding equality for unchanged eval features; make/unmake restores accumulators; independent speed benchmark, memory capped; no stale king-dependent cache values.

### B10 — Compiler and portable release optimization [P2, gap]

- CMake Release flags per compiler; test -O3 vs -O2, LTO, PGO using representative search positions; avoid UB-based bit tricks and profile bias.
- Build baseline x86-64, optional POPCNT/BMI2/AVX2 targets, ARM64/NEON, portable fallback. Use runtime dispatch or distinct packages; `-march=native` only for local benchmarks, never a universal mobile/desktop release.
- Consider aligned TT/NNUE memory, stack layout, cache-friendly arrays; measure allocations and page faults. Avoid prefetch unless proven useful.
- Record build flags and CPU features in bench metadata. Keep debug sanitizers separate.

**Acceptance:** all variants pass same perft and fixed-depth tests; compare performance and binary size across architectures; release binaries start on minimum supported CPU.

## 5. Phase C — search strength

After B, strengthen the search tree rather than only NPS. All pruning changes are hypotheses: one patch per idea, compare paired games with same evaluation and time. Add counters for why a move was not searched.

### C01 — Root search and reliable principal variation [P1]

**Where:** negamax, root iterative deepening, root_scores, `score_roots`, `engine_analyse`.

- Create a per-ply `SearchStack` with current move, excluded move, static eval, inCheck, PV flag, best move, move count, history context and PV length. Explicit PV/non-PV, cut/all node concepts instead of implicitly relying only on beta==alpha+1.
- Root moves have independent previous exact score, current bound, searched nodes, PV and completed iteration. Order previous PV first then history/previous trustworthy scores. Store root result after complete iteration.
- PVS: first move full window; later moves null window, re-search at full depth if reduced search improves alpha, then full window if it can improve PV. Fail-high/low is not exact. Maintain separate PV list (copy child PV when score improves alpha). Preserve last full iteration on stop.
- Keep no-pruning reference search (A06). Normalize mate-distance handling in all paths, including qsearch and TT.
- Add root subset for UCI searchmoves and MultiPV without mixing unsearched scores.

**Acceptance:** full-width and PVS equivalence at limited depth (no selectivity), PV legal, mate sign/distance correct, stop preserves last result, root best move survives aspiration retries, tie handling deterministic.

### C02 — Redesign quiescence search [P1, confirmed costly full list]

**Where:** `quiescence` 1525–1618.

1. If in check, never stand pat; search all legal evasions. Detect mate and stalemate before returning bounds where necessary. Handle repetition/automatic draw/claim/TB exactly.
2. If not in check: evaluate stand pat, fail-high when valid, raise alpha. Generate captures and all promotions in tactical picker, quiet checks only with explicit small budget if shown useful. Do not generate and sort every quiet just to discard it.
3. Add SEE threshold prune for clearly losing non-checking captures only after B07. Exclude in-check moves, promotions, important recaptures/checks and mate/TB score ranges initially.
4. Add delta pruning when standPat + plausible material gain + tuned margin cannot raise alpha; disable for endgame conversions, mate ranges, in-check, promotions and strategically dangerous cases. Search sacrifice/check positions before tightening.
5. Consider qsearch TT with separate depth/tag; preserve score bounds and draw context. Use qnode counters, high ply guard and bounded check extensions; never evaluate in check as if stand pat is legal except documented emergency fallback at safe guard.

**Acceptance:** all mating/defensive tests, poisoned capture and quiet-promotion cases; no false mate or stalemate, compare qnodes/node ratio and depth vs baseline; tactical holdout and paired games.

### C03 — Stronger ordering histories [P1, confirmed limited history]

Current two killers per ply and quiet history indexed by side/from/to with depth² bonus and bounded +/-8000. No capture history, continuation history or position-relative correction.

- Replace saturating linear update with gravity update: with cap H, `h += bonus - h * abs(bonus) / H`, clamp bonus/counters and perform safe integer math. Apply positive bonus for cutoff, negative for previously tried quiet failures, not for moves never searched.
- Add capture history by moving piece/to/captured type (and optional previous move context). Use it with MVV-LVA and SEE. Add countermove and continuation histories (previous piece/to -> candidate piece/to) at 1 and 2 plies; only expand dimensions after performance/memory testing.
- Keep histories per thread; decay/clear at logical boundaries, preserve per-game learning only if tested. Limit memory on mobile. Record first-move cutoff rate.
- Tune move ordering in quiet nodes, evasion and tactical phases separately. Avoid double counting same history bonus in pruning.

**Acceptance:** no duplicate/missing legal moves; history remains bounded; fixed-node depth/first-move cutoff improvements and significant game gain.

### C04 — Adaptive LMR, PVS, aspiration and root stability [P1]

Current LMR only at depth>=5, i>=4, selective rich-middlegame null-window nodes; reduction step 1–3. PVS and aspiration are present but need better reuse and tuning.

- Build a reduction table based on depth and move index (e.g., initial conservative logarithmic model; values are experimental). Reduce later quiet moves more than good captures. Adjust according to PV status, improving static eval, history, TT move/cut-node, gives check, threats, killers and depth.
- Never reduce first move, forced evasions, critical promotion or mate/TB cases initially. Ensure child depth remains meaningful. A reduced fail-high must be verified at less reduction/full depth, and a PV improvement re-searched with full window.
- Factor LMR thresholds/reductions into tunables, evaluate one change at a time. Record reduced search count, fail-high verification frequency and result changes.
- Aspiration: begin around previous complete score; expand failing side (not necessarily symmetric), cap retries and widen to full. Disable for first iterations and mate/TB scores; account for volatility. Don't return partial fail-high as exact.
- Use improving flag from static eval two plies back when available; don't compare scores with wrong perspective.

**Acceptance:** oracle equivalence with selectivity disabled; all tactical/king safety tests; record depth, re-search overhead and paired-game Elo confidence intervals across short and longer time controls.

### C05 — Refine null move and selective pruning [P2, existing algorithms are conservative]

Current `rich_middlegame` requires >=6 non-pawn/non-king pieces and both sides have pieces; null move at depth>=4, not in check, non-PV, halfmove<80, static eval>=beta+70; RFP at depth<=2; futility/LMP at depth<=2.

- Null move: require non-pawn material on side to move; never in check or consecutive nulls, avoid zugzwang/endgames and near rule draw. Dynamic R depends on depth and eval margin; use verification search at deeper fail-highs or risky material. Do not store synthetic draw/mate as actual game proof. Handle EP, side key, rule context, histories and undo.
- Reverse futility: non-PV not-in-check shallow node, eval-margin>=beta; margins by depth/improving/mobility. Return a defensible bound, not fake mate.
- Forward futility and LMP: only when at least one legal move searched, quiet non-checks, not critical pawn advances, no forced move, avoid PV/evasions/mate scores. Use depth, history and improving; do not prune all legal moves in a node.
- Test razoring at shallow non-PV nodes (low eval vs alpha calls qsearch verification), history-based pruning, SEE pruning and ProbCut only one by one after stable C02/C04. ProbCut requires high-confidence tactical candidate and reduced-depth confirmation; never treat as forced mate.
- Tune threshold constants through matches, not by copying leading engine values. Search heuristics interact with evaluation scales and NNUE may require retuning.

**Acceptance:** zugzwang, tactical defenses, quiet mating threats, endgame claims and mate bounds unchanged where required; measure prune rates and fail-high errors; short/long match confirmation.

### C06 — Extension control and singular extensions [P2]

Existing check extension increments depth at every in-check node until depth/ply caps; may produce deep forcing trees and overshoot. No singular verification.

- Track extension budget and seldepth; start with restrained check extension based on actual forcing evasions and verified benefit. Do not cut legal evasions. Make maximum ply safe for qsearch and PV arrays.
- Add singular extension only if TT move has sufficiently deep trustworthy bound and depth; run reduced-depth exclusion search without that move to see whether alternatives fail below a singular threshold. Excluded search must not reuse incompatible normal TT cutoffs or overwrite normal TT entry; handle no alternatives and abort.
- Extend truly singular moves 1 ply initially, tune multi-extensions/negative extensions later. Protect mate/TB score and path-dependent context. Time-check expensive verification.
- Preserve mate-distance pruning and score normalization.

**Acceptance:** mate-in-N cases, forced long checks and stop stress, excluded-move correctness, no runaway extensions, game gain.

### C07 — Advanced static correction and internal reductions [P2]

- Correction history: learn from completed reliable quiet search evaluations relative to static eval, indexed by pawn/material/position feature keys; bound update, exclude mate/TB/draw-dependent and tactical noisy values, respect exact/bound direction. Start with one feature table and small correction; tune by matches. See [R7].
- Internal iterative reduction: at deep nodes without useful TT move, experiment with small depth reduction or shallow search for ordering. Do not stack both indiscriminately. Measure whether move ordering gains exceed lost search horizon.
- Consider improved node type prediction, threat search, multi-cut or selective extensions only after simpler improvements pass; these could regress.
- Keep all new parameters visible to the test harness via dev-only config and log actual values for reproducibility.

**Acceptance:** correction bounded and reproducible; no corruption across positions/threads; positive paired-game results independent of training suite.

### C08 — Clock-aware adaptive time management [P1]

**Where:** `SearchLimits`, root loop, `GameController::requestAiMove` and `playAiMove`.

- UCI clock remaining, increment, movestogo and overhead feed time manager; keep separate fixed movetime and depth/node mode. UI presets may retain per-turn budgets. Base soft allocation on safe fraction of remaining time plus increment; reserve hard safety margin. Use a hard ceiling below clock remaining; no arbitrary thinking delay past safety budget.
- Stop at completed depth when soft budget spent and best move/score stable; allocate more within hard limit for PV changes, score drops, competing moves, tactical uncertainty. Forced single move can return quickly. Track root nodes spent per candidate.
- Keep hard stop independent of soft heuristics. If clock unknown don't guess; use explicit budget. Account for process/GUI latency.
- Initial tune on short clocks, then long clocks, desktop and lower-power mobile. Test time errors under concurrent review and CPU contention.

**Acceptance:** no losses on time due to engine overrun in stress games; p95/p99 overhead under configured margin; better strength/time efficiency from paired games.

## 6. Phase D — evaluation and endgames

The existing tapered evaluator is a good baseline but each extra feature must earn its cost in games. Improvements in static accuracy alone may lose Elo if they reduce search speed. Keep fixed-node and fixed-time experiments.

### D01 — Decompose and validate the hand-written evaluation [P1, confirmed]

**Where:** search.cpp:96–241 (material/PST), 815–1247 (evaluation).

Current values are 100/320/330/500/900 cp; bishop pair bonus 35/45; phase weights N/B=1,R=2,Q=4, interpolated over 24. Mobility, shelter, development, material safety and pawn structure are recomputed. Several terms use manually assigned weights and abrupt phase thresholds; tuning and symmetry coverage are lacking.

- Extract `evaluation.hpp/.cpp` and `EvalTerms` containing signed MG/EG feature contributions. Add `eval --trace` showing material/PST/pawns/mobility/threats/king/phase/tempo. Maintain consistent White-relative evaluation then flip once for side to move; tempo counted once.
- Verify PST orientation (a8..h1 for table, board a1..h8); test vertical color flip and file mirror where feature semantics are symmetric. Use known fixed FENs and expected decomposed features.
- Review double counting: development overlaps PST, attacked piece penalty may overlap search/SEE, castling reward overlaps king shelter/PST. `side_is_castled` (815) identifies only king square c1/g1 or c8/g8, not actual castling history; use position-based king shelter/rook coordination, or remove the bonus if redundant. Do not add path-history-dependent eval unless explicitly keyed.
- Taper every phase-sensitive penalty smoothly where appropriate. In middlegame penalize exposed king; in endgame reward activity and opposition. Bound all feature scores well below TB/mate.
- Centralize MG/EG weights in a versioned config/code-generated header; preserve defaults until tuning. Add unit tests for each feature sign, extremes, phase and promotion materials.

**Acceptance:** trace sum equals total eval, mirror/color properties with known exceptions documented, no overflow, negligible regression from refactor, static eval reproducible across architectures.

### D02 — Improve positional features systematically [P2, missing/limited]

Implement and test individually, not as one bundle. Feature extraction should reuse attack/pawn caches, and have MG/EG weights.

| Weakness in current evaluator | Candidate implementation | Essential regression positions |
|---|---|---|
| Simplified pawn structure | Backward pawns, connected and candidate passers, pawn islands, blocked chains, connectedness; precomputed adjacent-file and passed masks | Doubled isolated, protected passer, opposed pawns, backward pawn |
| Simple linear passed-pawn reward | Rank-dependent bonus, path clearance/control, blockade, king distances, rook behind, unstoppable promotion race; respect tempo | Rook pawn, blocked passer, two connected passers, race |
| Mobility counts destinations not safe mobility | Count destinations excluding own pieces and optionally enemy pawn-controlled squares; separate area/weights by type | Trapped bishop, knight outpost, queen attacked |
| No explicit outpost/bad bishop | Supported minor piece on stable square, enemy pawns cannot challenge it; bishop scope/pawn color congestion | Good/bad bishop, vulnerable vs durable outpost |
| Basic rook file quality | Open/semi-open file by type, seventh rank, rook connectivity, rook behind passer; penalize trapped rooks only if verified | Rook penetration, blocked rook, connected rooks |
| Weak threat term | Attack and double-attack maps, hanging/overloaded pieces, threats by smaller attacker, discovered threats; weight by piece/type | Defended queen attacked by pawn, equal trades, pinned defender |
| Linear king attackers and fixed castling bonuses | King zone attack units with attacker type and count, nonlinear danger table, safe checks, open files toward king, pawn shelter and storm, defender coverage | Same attacker count but different queen/rook/knight, opposite castling, pawn storm |
| Limited space/initiative | Controlled safe central squares, pawn-supported space, initiative and threats. Avoid redundant tempo bonuses | Closed center, space advantage, opposite flank attack |
| Simplistic piece values | Tune MG/EG piece values, bishop pair, material imbalance (two minors vs rook+pawn etc.) | Material imbalances, extra bishop, promotion |
| Limited endgame logic | King activity, pawn races, conversion, exact or scaled draws, wrong bishop rook pawn, opposite bishops, rook pawn endings | Fortress, KBNK, KBPK wrong bishop, KRPKR |

Use compact feature counters and unit test the feature, not only total cp. Do not encode preconceived rules as hard pruning. Compare the new feature in ablation games, retune related existing coefficients, reject feature if no benefit.

**Acceptance:** feature trace and symmetry tests, holdout prediction improves without major throughput regression, paired games at short/long clocks show benefit or non-inferiority.

### D03 — Texel-style tuning of classical evaluation [P2, gap]

**Goal:** replace guessed weights with data-driven values while maintaining an interpretable evaluator.

1. Build a data generator from randomized-opening self-play + legal public games with rights to use; save FEN, side, outcome, position phase and source game ID. Use quiet/non-terminal positions or qsearch stabilized scores; remove mate/TB and ambiguous invalid samples. Stratify across phases, avoid many nearly identical positions from same game.
2. Split train/validation/test by game or opening family before sampling, not random individual positions from same game. Preserve separate tactical test set. Initial experiment might use tens of thousands of positions, then scale to millions when pipeline is sound; record dataset checksum and generator version.
3. Export feature vector for MG/EG interpolation with fixed phase; fit a logistic outcome mapping to actual white score result y in {0, 0.5, 1}. For score s White-relative, optimize scale k and weights on training only; use held-out loss and calibration. Start with MSE (classic Texel) or cross entropy with documented target/regularization.
4. Optimize differentiable linear terms with gradient or coordinate descent; enforce reasonable bounded weights and tied symmetric features. Do not force every coefficient to have expected sign unless domain constraints justify it. Round back to integer engine weights; measure quantization effect.
5. For nonlinear terms (king danger, thresholds, search parameters), tune separately with controlled search and game results. Static dataset loss does not establish playing strength.
6. Export generated header/config, run trace parity, regression, paired short/long matches. Retain previous eval as fallback.

```python
# Conceptual objective, with x = phase-weighted feature matrix.
# y is outcome from WHITE perspective, not side-to-move.
s = x @ weights
p = sigmoid(k * s)
loss = mean((p - y)**2) + regularization(weights)
```

Do not treat the current `expected_points(score)` logistic scale 210 as calibrated win probability. Fit WDL separately in F03. Details: [R6], [R10].

**Acceptance:** deterministic feature export; baseline vs fitted held-out error/calibration; no train-test leakage; trained net/weights improve paired games, otherwise revert.

### D04 — Fix endgame score consistency around KPK [P1, risk]

**Where:** `kpk.hpp`, `kpk.cpp`, `tools/kpk_generate.cpp`, search.cpp:1168,1629+.

KPK table has 24 symmetric pawn locations x 8192 cells = 196,608 encoded slots, including unsupported/illegal combinations. It stores distance to winning promotion or mate, not universal DTM. KPK shortcut returns around +/-10000, whereas normal promoted-queen positions may evaluate around +900. This discontinuity can bias search into or away from conversion states; it is not proof of a specific loss. Rule-clock guard distance+halfmove>=100 is conservative because intermediate pawn moves reset the clock.

- Define explicit TB win/draw/loss score bands below mate; choose consistent root TB move ranking and conversion ordering. Keep score kind separate from normal centipawns; never display TB value as +100 pawns or a forced mate.
- Verify table generation with independent oracle/Syzygy for legal KPK states, both colors, mirrors, promotion choices and defender choices. Record generator input/output checksum. Confirm zero/distance meanings.
- Test rule-50/75 and optional claims in search and root. Do not simply replace guard with halfmove arithmetic; distance to conversion is not the same as distance to next zeroing move. Use actual game rules or a rule-aware fallback in ambiguous cases.
- For root tablebase: winning side chooses a move preserving win, defender chooses draw if available otherwise optimal delaying line. Test mate precedence and legal promotion/underpromotion. Avoid loops and compare root vs negamax depth-limited scores.
- Add tricky transitions into KPK, from KPK to KQK/KRK, pawn sacrifice, near promotion, and positions with same board different clock.

**Acceptance:** exhaustive legal KPK WDL comparison where reference supports it, all old KPK tests, no inconsistent TB kind/mate display, no avoidable draw by repetition or rule clock in winning test cases.

### D05 — Optional Syzygy tablebases and endgame conversion [P2, gap]

- Add optional desktop WDL/DTZ probing for <= configured piece count; start with 3–5 piece tables, expand to 6/7 only where storage and performance permit. Keep embedded KPK fallback. Do not bundle huge data with mobile app.
- Use well-tested probing library with compatible license and verified table files, configurable path and limits. Validate tablebase eligibility (castling rights, EP, availability); handle missing/corrupt files and errors gracefully. Do not block UI during disk IO.
- WDL/DTZ are not DTM; account for rule-50, cursed wins/blessed losses, zeroing moves and actual clock. Choose root moves preserving outcome and practical progress, not blind minimum DTZ. Keep TB bounds in distinct score band; report tbhits and actual outcome.
- For no-table use, tune conversion terms for KQK/KRK, KBBK/KBNK (bishop-color mating corner for KBNK), pawn promotion, wrong-bishop and opposite-bishop scaling; do not label theoretical draws as automatic dead positions.
- Cache probes, avoid unnecessary probes in deep search where overhead dominates. Verify offline fallback on Android/iOS.

**Acceptance:** independently checked root result against reference tables; no WDL reversal at threshold, no illegal move, conversion suite, measure probe latency on SSD/mobile, missing path gracefully disables.

### D06 — Make opening book optional and measurable [P2]

Current embedded weighted repertoire uses a limited set of hand-authored lines and early-return without search. Expert uses highest-weight choice; lower levels vary via rand. Even randomness=0 does not disable book.

- Add OwnBook=false by default in tests/UCI, separate application setting, book seed and variation probability. Do not force book for analysis or fixed-node bench.
- Validate entries at build/replay, merge correct keys, avoid stale illegal moves, use seed for reproducibility. Index book by hash (sorted vector/binary search or map), avoid linear scan of all entries if scaling.
- Build an optional repertoire from licensed PGN/EPD data with minimum samples and reference evaluation; track sample count and weight. Avoid traps/bad lines, test color balance and alternative moves. Support Polyglot only if its separate hash semantics are implemented correctly.
- Optionally search top book moves with a small budget or reject poor candidates using a trusted evaluation. Book score should be explicitly tagged as approximate; not confused with deep search.

**Acceptance:** seeded deterministic variation, all legal entries, book-off never returns depth 0 for an ordinary non-TB position, paired games use identical external openings.

## 7. Phase E — neural evaluation (NNUE)

This is a long-term path, not a quick toggle. NNUE predicts position quality using an efficiently updated sparse feature network; training quality, target choice, feature design, SIMD inference and search tuning matter. Chess37 can grow its own architecture without importing Stockfish source or weights. The current repo is MIT; the Stockfish implementation and official trainer are GPL-3.0. Review licensing before incorporating external code/models/data, and keep provenance. Independent implementation from published techniques is preferable for preserving Chess37's identity. Wrapping Stockfish as an optional external engine is a separate product decision and does not improve Chess37 itself.

### E01 — Training data and reproducible pipeline [P2]

- Add `tools/datagen` using stable UCI/search with randomized openings and controlled node budgets. Generate self-play game records with FEN, result, search score (White-relative), score kind, depth, node budget, engine hash, seed, game ID and feature version. Skip invalid/terminal/mate/TB labels for first network; include balanced positions and avoid duplication. If use a teacher, record exact model/binary, license and evaluation settings; do not pretend teacher labels are self-play.
- Start with manageable pilot dataset, validate feature extractor and training/inference parity on it; scale after quality gate. Use chunked versioned binary format, streaming data loader, checksums, duplicate filter and game-based splits. Design format before large generation.
- Choose target: normalized search score and/or game outcome; blend with explicitly tuned weights, avoid score scale mismatch. Side-to-move perspective or White-relative consistently converted. Use held-out calibration.
- Balance phase, material, tactical/quiet and outcomes. Sample positions sparsely per game. Reserve external test suites and untouched game splits.
- Store training recipe: Python/PyTorch version, seed, model spec, batch size, optimizer, schedule, dataset checksum, teacher/engine revision, validation metrics and export checksum. Official NNUE-pytorch is an educational reference [R4], not drop-in compatible with an independent feature layout. Large production recipes may require substantial GPU, storage and CPU resources.

**Acceptance:** deterministic miniature dataset and splitter; no duplicate game IDs across splits; independent label validation; reproducible small training run and model export.

### E02 — Build a small independent NNUE prototype [P2]

**Proposed starting architecture, experimental:** sparse king-relative piece-square features, one view per color, e.g. king bucket (start with 16 or 32), friendly/enemy non-king piece type (10), 64 squares -> feature IDs; mirror according to side and optional king file symmetry. Feature count depends on chosen buckets. Document mapping precisely. Keep first hidden layer 128 or 256 units per view, clipped activation; concatenate current-side and other-side accumulators, small dense layer then scalar output. Start with one network and one output scale; do not copy exact Stockfish architecture or assume its network files will work.

```text
Position -> active sparse features for White and Black
         -> per-perspective feature sums + bias
         -> clipped activation / concatenate (side-to-move first)
         -> small dense layer(s)
         -> normalized scalar evaluation
```

1. Implement a slow reference feature enumerator in C++ and Python. Define king bucket, color normalization, piece type, square ordering, side-to-move ordering, feature indexing and bias clearly.
2. Implement floating-point reference with tiny synthetic weights; compare Python/C++ outputs on curated FENs. Add eval trace, malformed file and dimension checks.
3. Train model with supervised regression/outcome objective from E01; start with small architecture and pilot dataset. Keep classical eval selectable with `EvalMode` and a controlled fallback if net file unavailable.
4. Create custom model header: magic, version, feature architecture id, dimensions, scale, parameter count, checksum. Validate before allocate/use. No arbitrary pickle deserialization in production C++ inference.
5. Benchmark full refresh inference speed before incremental optimization. Do not deploy it for strength until quantized/incremental version is correct.

**Acceptance:** feature IDs exactly match Python/C++; color normalization and mirrored positions tested; small training/validation metrics reproduced; malformed net fails safely; classical mode unchanged.

### E03 — Incremental accumulators, quantization and SIMD [P2]

- Integrate accumulator into B04 StateInfo: maintain two perspective accumulators or lazy per-ply dirty state. On ordinary move subtract removed feature vector(s), add inserted feature vectors. Handle capture, EP, castling and promotion exactly. King move changing bucket/transform refreshes affected view, not all views blindly; if bucket unchanged and feature mapping unchanged, apply ordinary deltas.
- Lazy evaluation: mark dirty moves and compute accumulator when needed, refresh from known valid ancestor or rebuild if efficient. Separate each worker's stack/cache.
- Quantize weights/activation with explicit scale and integer bounds. Start scalar int implementation, use int32 accumulators/dot products where required, prove saturating vs exact behavior. Compare exported quantized model to float reference; apply quantization-aware fine-tuning if necessary.
- Add SIMD backends AVX2 (optional), SSE2/SSSE3 or portable x86 fallback, NEON for ARM; dispatch safely at runtime. Unit tests must compare numerical results exactly or within documented rounding. Check alignment/cardinality tails and avoid CPU instructions unsupported on user's device.
- Model loading immutable and shared across workers; hash identifies loaded model, clear TT/eval caches when eval changes. Measure net memory, latency, cache behavior and battery impact on actual hardware.

**Acceptance:** random make/unmake and all special moves: incremental accumulator exactly equals full rebuild; quantized inference agrees with reference; architecture variants identical (or documented bounded rounding); net cannot crash parser; measured runtime suitable for target devices.

### E04 — Scale NNUE training and re-tune search [P3]

- Run champion/challenger pipeline: generate new self-play data using latest stable engine, train multiple independent candidates, validate then run paired games against champion. Track experiment lineage (nets/data/search flags).
- Tune target blend, king buckets, layer width and feature set based on held-out metrics + game Elo/time. Try richer threats/king-dependent features only once cost budget allows. Start with a small fast net; consider separate small/large nets only after proving selection policy benefits.
- Neural scores change distribution and scale: re-tune RFP, futility, LMR, aspiration, correction history, time allocation and TB-band mapping. Avoid copying classical thresholds unchanged.
- Evaluate pure NNUE versus mixed classical/NNUE and optional material/endgame scaling via ablation. Keep trained net versions/releases and backward-compatible fallback. Calibration of score and WDL must use actual new engine games.
- Training and self-play can require substantial resources; define CPU/GPU budget, storage policy and data retention. Prefer repeated statistically justified gains over a huge unmeasured model.

**Acceptance:** candidate beats champion in independent paired short/long time-control games with confidence, mobile performance acceptable, no regressions in correctness/endgames; reproducible net export and documented license.

## 8. Phase F — production, scaling and application features

### F01 — Instance ownership and safe concurrency [P2]

**Where:** global g_tt/g_tt_generation, g_engine_initialized, book state, Qt game controller, study analysis and practice review.

Current main search uses a global TT; review and analysis use local smaller tables. This avoids some sharing but global entry updates/reset are not safe for arbitrary concurrent main searches. Current UI may serialize its own search; don't describe this as a proven current UI race.

- Add owned `Engine` object: options, TT, seed, immutable shared tables, one per-game history; `SearchSession` holds snapshot, clock, stop token and per-thread histories/frames.
- Stop/join all workers before TT resize/reset, net replacement, instance destruction. Version each request so late result cannot apply to new game/position. Test controller lifecycle and cancellation with existing GUI tests.
- For shared TT use a C++ memory-model-safe protocol: mutex-striped clusters as correctness baseline, then atomic packed entries or versioned atomic fields with coherent publication/validation. Never rely on racy non-atomic struct access; a seqlock with non-atomic payload still races in C++. Distinguish full verified key and bound fields; tolerate lost replacement only, not torn usable score.
- Keep thread-local move pickers, stack, repetition history and NNUE accumulators. Immutable network/book tables shared with safe lifetimes.

**Acceptance:** TSan clean for independent concurrent searches, repeated resize/reset/load after stopping; stress game restart/review/analysis; no stale UI result.

### F02 — Add Lazy SMP, then scale thoughtfully [P3]

- Begin with single-thread strength stabilized. Add configurable Threads, default 1; one main worker and helpers independently iterative deepen with diverse root ordering/depth/aspiration, share TT via F01, independent histories and clocks.
- Coordinate one hard stop token and deadline; primary worker publishes best completed trustworthy result. If selecting from helpers, define comparison by complete depth/PV, score type and root agreement; never compare incomplete bound as exact. Stop all on session end and join.
- Use CPU affinity optionally for benchmarks only. Keep node budget global via aggregate counters or documented approximation; avoid expensive atomics every node. Maintain deterministic single-thread test mode.
- Benchmark 1,2,4,8 threads at same total wall time/hash and power. Do not assume linear scaling; memory bandwidth, TT contention and thermal throttling may dominate. Default mobile worker cap conservative; allow user settings.

**Acceptance:** no races/deadlocks, correct stop, legal PV, thread option accepted; paired game improvement at equal time, measure scaling efficiency/RSS/device heat, no UI jank.

### F03 — MultiPV and trustworthy move review [P2]

`score_roots` currently searches all legal roots with full windows at each depth; with ~400/750 ms caps it may finish shallow or fall back static. `engine_analyse` uses exact TT entries to recover PV and does not receive game history. `engine_review_move` uses fixed logistic score mapping and approximate sacrifice detection. These are separate from opponent strength, but important for accurate product behavior.

- Use common root search and limits from C01. Real MultiPV: iterate top K candidates using exclusion or multi-root scheme; each reported line has complete comparable score, depth, bound, PV and root identity. Avoid full-window evaluation of all roots at every iteration unless required; re-search close candidates accurately. Preserve last completed set on timeout.
- Pass reversible history to study analysis when actual game history known; arbitrary FEN has no prior positions. Support cancellation and request version.
- Review: search best alternative and played move with comparable completed depth/node budget; allow more resources for ambiguous or tactical positions; store confidence/unknown rather than overconfident grade at low depth. Report exact score kind (mate/TB/normal) and perspective; do not treat bound as exact.
- Fit win/draw/loss model using Chess37 game results, phase/material, time control and possibly opponent level. Calibrate probability on held-out games; expected score=P(win)+0.5P(draw), not just arbitrary logistic. Use evaluation gap consistently for classification; cap conversion of mate/TB categories.
- Brilliant/Great: validate sacrifice with improved SEE and long enough verification; do not label every offered piece brilliant. Keep grading separately tested with curated examples and human review.
- UI: analysis depth, time, source and uncertainty visible; disable grading if insufficient analysis, allow longer analysis at user request. Keep GUI asynchronous.

**Acceptance:** 1 and K PVs legal, no duplicates, comparable bound tags, tested mate and draw; grade consistency between runs at fixed nodes; no stale analysis, confidence visible, no GUI freezes.

### F04 — Strongest mode, realistic difficulty and device budgets [P2]

- Separate engine intrinsic strength/settings from app presets. Expert chooses maximum supported safe budget/threads/NNUE, not hardcoded depth 18. Allow explicit analysis depth/time/nodes. For continuous strength testing, always disable own book and deliberate weakening.
- Lower levels: calibrated time/nodes and, if desired, choose among exact-scored near-best moves with seeded controlled error. Test monotonic strength across levels; do not assume depth alone yields predictable human rating. Avoid intentional illegal or nonsensical moves.
- Respect clocks, battery, thermal limits, memory pressure and user cancellation on Android/iOS; desktop can use larger hash and threads. Keep portable CPU fallback and no-network/offline mode.
- Settings persistence version/migration, UI display truthful; when strongest mode changes default behavior, document.

**Acceptance:** all platform UI tests, stable latency, monotonic match results between presets (uncertainty reported), no crashes on low-memory/unsupported CPU.

## 9. Phase G — continuous strength measurement

### G01 — Establish tournament harness [P0]

Complete immediately after A02. Use Fastchess [R2/R3], not ad hoc tactical scores as Elo.

1. Preserve compiled baseline from audited revision (add UCI harness without modifying search behavior except required correctness changes; record that distinction). Compile candidate with identical architecture/compiler flags. Run reference engines with known versions; if comparing published ratings, match the particular rating pool's hardware, time control and settings. SF11 is an early reference, latest stable Stockfish is a long-term benchmark. Use several closer-strength opponents for informative games rather than only a much stronger one. No claim of FIDE/online rating from engine pool.
2. Use a sourced varied opening suite with paired reversals: same start position, swapped colors. Neutral/difficult openings mix; no both engines' own books, no mismatched TB or cores/hash; fixed seed. Keep external holdout for final evaluation.
3. Configure time controls, no premature adjudication at first (play to actual game result or documented fair adjudication), crash/time forfeits included, PGN, stdout/stderr and metadata. Set concurrency to avoid oversubscription and thermal throttling. Use a fixed number of worker/core resources. Run initial smoke 10–20 pairs to catch failures.
4. Build an Elo ladder around engine strength. For development compare challenger against immediate stable champion; for absolute-ish engine pool test several calibrated opponents under same conditions.
5. Archive outputs by patch ID; never compare measurements from different control/hardware as if same.

Example command **after** UCI, options and opening suite are implemented. Check locally installed Fastchess version/help; paths and options below are proposed placeholders, not supplied executables or measured results.

```bash
fastchess --compliance ./build-engine/chess37_uci

# Save two distinct binaries; ensure ./openings.epd contains legal starting positions.
fastchess \
  -engine name=Candidate cmd=./candidate/chess37_uci option.Hash=64 option.Threads=1 option.OwnBook=false \
  -engine name=Baseline  cmd=./baseline/chess37_uci option.Hash=64 option.Threads=1 option.OwnBook=false \
  -each proto=uci tc=10+0.1 \
  -openings file=./openings.epd format=epd order=random \
  -repeat -games 2 -rounds 100 -concurrency 2 -srand 37 \
  -report penta=true -pgnout results.pgn
```

Baseline options must actually exist; if not, use equivalent settings or extend the harness symmetrically. Start with one thread/engine. The example schedules 100 opening pairs (200 games); this is a pilot, not a universally sufficient sample.

### G02 — Statistical testing and acceptance [P1]

- Smoke: perft/unit/oracle/fuzz first; 10–20 pairs catch integration bugs. Pilot: hundreds of games for large effects. For small effects, thousands or more may be needed.
- Use score fraction p=(wins+0.5*draws)/games; descriptive Elo difference `400*log10(p/(1-p))` is undefined at endpoints and has uncertainty. Draw-heavy games and opening pair dependence matter. Use paired pentanomial statistics and confidence intervals (or paired bootstrap), not naive independent-game intervals.
- SPRT: predeclare hypotheses (e.g. Elo0=0, Elo1=5), alpha/beta (e.g. 0.05), time control, opening file/seed and stop rule. Use the match tool's supported model (verify versions/configuration), not manually repeated significance peeking. A passed SPRT supports the chosen statistical hypotheses, not proof that the patch improves every position.
- Example extra option for supported Fastchess builds: `-sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 model=logistic`; verify version docs and select suitable paired statistic/model. Reaching maximum games without decision = inconclusive, not pass.
- Run short time control for quick iteration, longer time control for scaling confirmation. Test CPU/architecture variants and different opponent mix. Validate fixed-node improvements, too; faster NPS alone does not establish Elo.
- For pure refactors require parity plus throughput/no significant regression. For new search/eval: no critical correctness regressions, statistically supported gain or predeclared non-inferiority, and acceptable speed/memory. For bug fixes affecting rules, correctness is mandatory even if measured strength changes; analyze and retune separately.
- Record total games, W/D/L, paired outcomes, Elo/CI, SPRT result, illegal moves/crashes/time losses, pgn checksum, commit/compiler, seeds, hardware, book and net hash. Re-run surprising results independently.

### G03 — Continuous integration and long-run reliability [P2]

- PR checks: compiler warnings, engine-only release/debug/perft quick, deterministic tactical tests, UCI compliance and validation. Keep existing Qt/LAN/storage tests unchanged.
- Nightly: full perft/divide, large differential playout, sanitizers, long cancellation/rule tests, bench metadata and trend. Several hundred self-play games can be scheduled on owned hardware where compute permits.
- Release: Linux, Windows, macOS, Android, iOS architectures as supported; no unsupported SIMD, bounded heap/stack, portable fallback, signed/versioned model file and load failure behavior. Stress repeated games including review/analysis, memory leaks, timeouts and thermal constraints.
- Track benchmark evolution by stable commit, never rewrite historical results. Require reproducible reported gains and rollback capability.

**Suggested JSON/CSV record fields:** task_id, base_sha, candidate_sha, compiler, flags, CPU, OS, threads, HashMiB, eval_hash, opening_checksum, seed, tc, games, wins, draws, losses, paired_counts, elo_delta, ci_low, ci_high, sprt_status, crashes, time_losses, bench_median_nps, completed_depth, perft_status, test_suite_score, comments.

## 10. Execution rules and release gates

### 10.1 First ten implementation tickets (concrete scope)

- [ ] **Ticket 01:** Tag audited baseline; add fixed-node/depth/headless search driver and JSON counters. Reproduce the baseline table.
- [ ] **Ticket 02:** Add UCI target, stop/ready handshake, history replay, book-off option. Validate with Fastchess and Python.
- [ ] **Ticket 03:** Fix playable FEN/king-capture defects and add the three reproduced regression cases.
- [ ] **Ticket 04:** Explicit search status, draw claims, canceled fallback, root PV and score bound tests.
- [ ] **Ticket 05:** Deterministic initialization, separate ownership and regression/sanitizer jobs; establish same-board/different-history tests.
- [ ] **Ticket 06:** Run paired baseline matches; save PGN and statistics; select reference opponents.
- [ ] **Ticket 07:** Profile fixed-search suite; introduce magic lookup + portable fallback; verify all blocker subsets and perft.
- [ ] **Ticket 08:** Mailbox, then incremental occupancy/Zobrist in separate commits; run round-trip property tests.
- [ ] **Ticket 09:** Separate tactical move generator, pin/evasion-aware legality, staged picker; verify perft and search strength one patch at a time.
- [ ] **Ticket 10:** Clustered TT with conservative history-safe score validation; tune hit rate and paired-game results. Continue the master register.

### 10.2 One-ticket workflow

Use this for every task; do not merge several unrelated strength ideas into one change.

1. Re-read the relevant current code and confirm the finding still applies to HEAD.
2. Record baseline SHA, reproduce issue, add a failing regression test where applicable.
3. Implement minimal change behind an experimental toggle if appropriate; do not break GUI API.
4. Run correctness and sanitizer gates; if fail, repair before measuring.
5. Run fixed-depth/fixed-node + fixed-time benchmark; compare matched hardware, counters, speed/depth. Use medians and uncertainty.
6. Run paired games when behavior changes; for speed-only changes test parity and game non-inferiority. Check long control.
7. Accept, reject or mark inconclusive according to predeclared gate. Record results/risks, save reproducible artifacts. Revert failed experiments. Mark task completed only after acceptance.
8. Update references to exact new source lines/commit and proceed to next dependency.

### 10.3 Definition of done by milestone

| Milestone | Exit gate |
|---|---|
| M0: reliable benchmarkable engine | A + G01 complete; legal generation cross-check; no reproducible boundary defects; UCI compliant; deterministic fixed-node runs |
| M1: efficient classical core | B accepted individually; no perft/hash regression; observed throughput and/or fixed-node gain; mobile ABI safe |
| M2: strong classical search | C + G02, paired-game improvement vs M0/M1, reliable PV/stop/rule semantics |
| M3: tuned classical evaluation | D verified; held-out calibration, endgame correctness and statistical gain vs M2 |
| M4: neural challenger | E prototype parity and quantized incremental inference; trained nets beat classical champion at chosen controls |
| M5: scalable competitive engine | F accepted; measured multi-thread gain, no races/time losses, analysis accurate enough with confidence, multi-platform |
| Ongoing | Compare against reference ladder including modern Stockfish; independently repeat gains, publish honest conditions and uncertainties |

**No numeric promise:** an NPS multiplier, a nominal depth, or a feature checklist is not an Elo improvement. Set targets only after M0 measurements. A realistic trajectory is champion-vs-challenger measurable incremental gains, rather than an arbitrary date or claimed Stockfish-equivalent Elo.

### 10.4 Suggested source layout (evolve, do not reorganize prematurely)

```text
include/engine.h             stable public integration API
include/types.h              shared public move/position/limits/result
src/engine/
    attacks.*                immutable tables, portable/optimized backends
    bitboard.cpp             position setup, validation, full reference hash
    movegen.cpp              legal/pseudo/tactical generation
    position.*               mailbox, make/unmake, StateInfo (when extracted)
    zobrist.*                deterministic tables, incremental deltas
    tt.*                     configurable clustered table
    movepicker.*             staged ordering and SEE
    search.cpp               negamax, qsearch, root and search sessions
    evaluation.*             classical eval, traces, feature extraction
    nnue/                    model format, reference and SIMD inference
    kpk.cpp / kpk.hpp        embedded exact KPK mechanism
    tablebase.*              optional external TB probing
    timeman.*                adaptive budgets, deadlines
tools/
    engine_bench.cpp         existing + extended deterministic benchmark
    uci_main.cpp             headless UCI binary
    engine_tests.*          rule/oracle/round-trip tests
    datagen.*               versioned training data pipeline
    scripts/                match runner, statistical logs, tuning/export
```

Keep the directory list as a proposed endpoint, not a mandate to create files before needed. Avoid speculative abstractions.

### 10.5 Patch-report template

```markdown
# Task ID / title
- Base and candidate commits:
- Finding and reproduction:
- Files/functions changed:
- Invariants preserved:
- Tests added and exact commands:
- Perft/differential/sanitizer results:
- Benchmark (hardware, time/node/depth/hash/threads, median/variation):
- Paired match (openings, TC, W/D/L, pairs, Elo/CI/SPRT):
- Risks / remaining limitations:
- Decision: accepted / rejected / inconclusive
- Next task:
```

## 11. References

The project-specific findings are based on the audited repository above and actual local runs. The following are external engineering references; their code is not copied into this roadmap. Links are to source documentation, tools or concept notes, and may evolve. Pin revisions when reproducing.

- **R1:** [Stockfish source and license](https://github.com/official-stockfish/Stockfish); historical [SF11 tag](https://github.com/official-stockfish/Stockfish/tree/sf_11). Use as a reference benchmark.
- **R2:** [Stockfish Fishtest documentation](https://official-stockfish.github.io/docs/fishtest-wiki/Home.html), [running Fastchess](https://official-stockfish.github.io/docs/fishtest-wiki/Running-Fastchess.html), [creating a test](https://official-stockfish.github.io/docs/fishtest-wiki/Creating-my-first-test.html). Testing methodology and controlled patch experiments.
- **R3:** [Fastchess source and README](https://github.com/Disservin/fastchess), [command manual](https://github.com/Disservin/fastchess/blob/master/man.md). Check the installed version before running examples.
- **R4:** [official-stockfish/nnue-pytorch](https://github.com/official-stockfish/nnue-pytorch), [training notes](https://github.com/official-stockfish/nnue-pytorch/blob/master/docs/training.md), [Stockfish NNUE docs](https://official-stockfish.github.io/docs/nnue-pytorch-wiki/README.html). Reference for training pipeline and infrastructure requirements; model format/compatibility and licensing need review.
- **R5:** [Chess Programming Wiki: Graph History Interaction](https://chessprogramming.org/Graph_History_Interaction). Why identical positions can have different search values depending on path.
- **R6:** [Chess Programming Wiki: Texel's Tuning Method](https://chessprogramming.org/Texel%27s_Tuning_Method).
- **R7:** [Chess Programming Wiki: Static Evaluation Correction History](https://chessprogramming.org/Static_Evaluation_Correction_History).
- **R8:** [python-chess](https://github.com/niklasf/python-chess), [Bratko–Kopec examples](https://github.com/niklasf/python-chess/tree/master/examples/bratko_kopec). Independent move legality and small tactical/positional suite.
- **R9:** [Stockfish UCI protocol reference (wiki mirror)](https://github-wiki-see.page/m/official-stockfish/Stockfish/wiki/UCI-Protocol-and-Stockfish-Commands). Implement standard UCI, not Stockfish-only extensions unless needed.
- **R10:** [Stockfish WDL model](https://github.com/official-stockfish/WDL_model). Calibration methodology, not a directly transferable Chess37 model.
- **R11:** [Chess Programming Wiki](https://www.chessprogramming.org/). Further background topics: Magic Bitboards, PEXT, Transposition Table, move ordering, SEE, Quiescence Search, Late Move Reductions, Null Move Pruning, Singular Extensions, and Syzygy.

---

**Final recommendation:** Start with reproducibility, UCI, correctness and tournament automation. Then remove measured bottlenecks, improve move ordering and search incrementally, tune evaluation, and only then scale NNUE and multicore. Keeping Chess37 independently engineered, tested and honestly measured is a stronger long-term strategy than blindly porting another engine's constants.
