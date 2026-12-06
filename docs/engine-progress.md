# Chess37 engine implementation and checks

This page records the engine implementation, experiments, and outstanding acceptance checks. The identifiers in the table correspond to the original engine roadmap, which is available in the repository history.

| Roadmap scope | State |
|---|---|
| A01, A02 | Local tag `engine-baseline-040788c`, headless `chess37_uci`, a 34-position fixed benchmark, node and time limits, structured counters, perft and divide. |
| A03–A07 | Playable FEN validation, transactional parsing, legal fallback, explicit draw status, completed PVs, and full-window checking. Fixed Zobrist seeds make independent runs repeatable. Rule regressions cover claimable and automatic draws, castling, pinned en passant, and side-specific timeout material. |
| A08, A09 | Linux sanitizer and differential checks, deadline sampling, and a nightly workflow. Extended fuzzing and physical ARM timing remain. |
| B01–B05 | Verified magic attack tables, optional runtime BMI2, direct pin/evasion filtering, board mailbox, and incremental hash and occupancy. Copy/make remains the search default after a measured perft tie with make/unmake. |
| B06–B10 | Lazy ordering with the legal TT move first, shared exchange lookups, clustered TT with separate board/history checks, incremental tapered totals, pawn cache, and optional IPO. Capture exchange still uses first legal least-value recaptures and remains an ordering heuristic. Profile-guided optimization and mobile backend benchmarks remain. |
| C01–C03 | Completed PVs, aspiration-pass isolation, tactical generation in late quiescence, and a quiet-check prefilter. Experimental History produced an inconclusive paired result and defaults to off. |
| C04 | Aspiration expands only the failed side, adapts to the last score swing and uses a full window after a bounded number of retries or when entering a mate/TB band. The benchmark counts LMR attempts and re-searches. Further LMR tuning remains. |
| C05–C06 | Optional verified null move and an optional four-extension path budget are available for experiments. Singular extensions and further selective pruning trials remain. |
| C07 | Pawn-structure correction learns a bounded adjustment for pruning from completed quiet searches and is off by default after paired games showed a regression. Internal iterative reductions and further tuning remain. |
| C08 | UCI supports separate soft and hard clock allocations. Hardware and time-control calibration remain. |
| D01–D06 | Evaluation tracing, an offline fit/validation pipeline, explicit KPK conversion scores, optional local Syzygy root probing, and a controllable UCI opening book. Classical feature additions, larger independent tuning data, interior Syzygy probes, and repertoire tuning remain. |
| E01–E03 | PGN conversion with provenance and game-level splits, a small independent neural model, Python/C++ inference parity, and a scalar integer accumulator with verified runtime AVX2 output. The reference stays in the benchmark executable. Production accumulator integration, ARM SIMD and real-device measurements remain. |
| E04 | Large-scale neural training and search retuning remain. The pilot overfit its small training split, so the resulting weights are experimental. |
| F01–F04 | Main engines own isolated transposition memory. Study lines share a completed depth and carry game history. The search verifies contenders for the top three lines with full windows after using narrow windows to eliminate other candidates. Expert uses the internal depth limit with separate desktop and mobile time budgets. UCI supports `MultiPV` from 1 to 16. Multi-thread search, calibrated review probabilities, and cross-device difficulty measurements remain. |
| G01–G03 | A Fastchess paired harness records raw PGNs, seeds, control, hashes and bootstrap intervals. Optional SPRT parameters, a nightly regression workflow, and a sourced tactical comparison are available. Longer independent strength trials remain. |

## Local evidence

- The baseline is `040788c1bfc35377da6fddca5301834668355524`. Built with GCC 15.2 on an Intel Core i7-1165G7. The retained perft counts are 4,865,609 for the starting position at depth 5, 4,085,603 for Kiwipete at depth 4, 674,624 for the en-passant endgame at depth 5, and 1,371,859 for the castling fixture at depth 4. Start-position depth 6 gives 119,060,324 nodes.
- In the slider comparison on one logical CPU, depth 3 with a 20,000-node cap across 34 positions and five repeats took a median 321.4 ms per suite before the change and 115.3 ms after it. Best moves, PVs, scores, depths, and node counts matched.
- The incrementally maintained board, hashes, evaluation sums, and legal sets were cross-checked against full reconstruction and python-chess. The largest local pass covered 100,000 positions from seeded legal playouts. The optional undo path restored each checked board. Start-position depth 5 was 123.6 ms for copy/make and 123.3 ms for the undo prototype over five runs.
- The UCI binary passed all 40 Fastchess compliance checks. In a separate 1,000-position run with a small node limit, all best moves and all 698 published PVs replayed legally. Positions where no iteration completed returned a legal fallback move.
- A 10-pair smoke test at 1+0.03 versus the earlier UCI transport build `ef545a7` ended 17–3–0 for the optimized candidate built after `8ec6187`. The two builds had different clock management. A separate 100-pair comparison at 4,000 nodes per move measured 62–76–62 for the new history experiment. Its paired bootstrap interval spans about −33 to +33 Elo.
- In a local Bratko–Kopec run at 900 ms per position, one thread and a 64 MiB hash, the UCI transport baseline matched 11/24 reference moves, Chess37 matched 12/24, and Stockfish 11 matched 21/24. A later run of the final binary matched 11/24. [Reference positions](https://github.com/niklasf/python-chess/tree/master/examples/bratko_kopec) · [Stockfish 11 tag](https://github.com/official-stockfish/Stockfish/tree/sf_11)
- The PGN pilot labelled 312 distinct positions across three game-level splits. Classical tuning retained its original weights on that validation sample. The independent 32-unit neural reference reached a maximum C++/Python difference of about 0.0003 cp. The integer prototype differed by up to 4.49 cp on those 32 samples and its updated accumulators matched full rebuilds exactly. Validation and test Brier scores worsened after the small training run.
- Linux Qt 6.8.3 passed all seven CTest targets, including study analysis, timed play and encrypted LAN. The separate ASan/UBSan and TSan engine builds passed; the ASan/UBSan differential run matched 10,000 seeded legal positions.
- In separate 40-pair trials at 12,000 nodes, bounded checks scored 21–33–26 (95% interval roughly −89 to +44 Elo) and asymmetric aspiration scored 31–25–24 (−35 to +93 Elo). On the 34-position depth-5 benchmark, the new windows reduced retries from 24 to 19 with nearly the same total nodes and completed depth (770,673 vs 772,459 nodes). Bounded extensions remain opt-in.
- Verified null move reached 196 deep confirmations with no refutations across 34 benchmark positions within a 400,000-node cap. Its separate 12,000-node paired trial finished 32–16–32 with all 40 pairs balanced, which does not establish a gain from deep verification.
- Pawn correction recorded 1,371 samples across 34 benchmark positions, with a maximum adjustment of 142 cp under its 144 cp cap. Separate 20,000-node games ended 20–20–40 (95% interval roughly −152 to −35 Elo), so the production search keeps it off.
- Independent UCI MultiPV validation checked equal completed depth, distinct roots, descending scores and legal moves at 120 generated positions. Node exhaustion before a completed set returns a legal fallback. Restricting the roots via `searchmoves` is supported.
- Optional Syzygy probing was verified with the three-piece KQvK WDL and DTZ files. The engine used the clock-aware table result and returned a legal UCI move. [Fathom](https://github.com/jdart1/Fathom) · [Syzygy files](https://tablebase.lichess.ovh/tables/standard/)

## Reproduction

```bash
cmake -S . -B build-engine -DCHESS_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine --parallel
ctest --test-dir build-engine --output-on-failure

build-engine/chess_engine_bench --suite tools/engine_positions.fen \
  --depth 3 --nodes 20000 --repeat 5 --json

build-engine/chess_engine_bench --perft 6
build-engine/chess_engine_bench --perft 5 --unmake --repeat 5 --json

python -m pip install chess==1.11.2
python tools/differential_movegen.py build-engine/chess_engine_bench --positions 100000 --seed 37

python tools/engine_match.py path/to/baseline build-engine/chess37_uci results \
  --fastchess path/to/fastchess --pairs 100 --nodes 4000 --tc 300+5
```

The benchmark counts each recursive search node once when it enters normal or quiescence search, excluding the root. The JSON score, bound, and status values use the enums in [types.h](../include/types.h). Fixed-depth and fixed-node runs default to disabled book and embedded KPK shortcuts. Hardware counter profiling was unavailable on the audit host. A separate `gprof` run identified attack detection as the main initial hotspot.

To enable Syzygy, configure with `-DCHESS_ENGINE_ENABLE_SYZYGY=ON`, then send `setoption name SyzygyPath value /path/to/tables` over UCI. Reset the path with `<empty>`. `CHESS_ENGINE_RELEASE_IPO` and `CHESS_ENGINE_USE_BMI2` are opt-in build options. The portable magic backend is the default. UCI options `Experimental History`, `Bounded Check Extensions`, `Verified Null Move` and `Pawn Correction` are off by default. To compare any of them against the same executable, pass e.g. `--candidate-option "Verified Null Move=true"` to the match harness.

```bash
python tools/engine_dataset.py results/games.pgn training.jsonl \
  --source 'Local Chess37 self-play' --license 'Your permission or source license'
python tools/tune_engine_evaluation.py build-engine/chess_engine_bench training.jsonl
python tools/train_nnue_reference.py training.jsonl pilot.c37n \
  --bench build-engine/chess_engine_bench
build-engine/chess_engine_bench --suite tools/engine_positions.fen \
  --eval --nnue-reference pilot.c37n --verify
```

The neural feature ID is `((bucket * 10 + relative_color * 5 + piece) * 64 + square)`. The perspective's ranks are flipped for Black, the king's 2×2 square region selects one of 16 buckets, and the five non-king piece types are zero-based. The first 32 hidden units are the moving side's clipped accumulator and the next 32 are the opponent's. The binary stores version and feature IDs, width, parameter count, and a payload checksum. The output is side-to-move centipawns.
