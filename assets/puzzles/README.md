# Offline puzzle pack

The 1,200 positions in `lichess.tsv` come from the [Lichess Open Database](https://database.lichess.org/#puzzles) under CC0 1.0. They span twelve motifs and four rating bands. The selector keeps distinct starting positions and source games, checks each move with python-chess, and applies the first move in the source line so each puzzle opens on the solver’s turn. The first field is the Lichess puzzle ID and can be used to find the original at `https://lichess.org/training/<id>`.

Regenerate from a downloaded Lichess puzzle export with Python 3.9+, python-chess, and zstd.

```bash
zstd -dc lichess_db_puzzle.csv.zst | python3 tools/select_lichess_puzzles.py > assets/puzzles/lichess.tsv
```
