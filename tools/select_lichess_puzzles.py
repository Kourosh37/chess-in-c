#!/usr/bin/env python3
"""Read the Lichess CC0 CSV on stdin and write the offline Chess37 puzzle pack."""
import csv
import sys
from collections import Counter

import chess

THEMES = (
    "mateIn1", "mateIn2", "fork", "pin", "discoveredAttack", "deflection",
    "sacrifice", "defensiveMove", "promotion", "rookEndgame", "quietMove", "intermezzo",
)
BANDS = (800, 1200, 1600, 2000, 2601)
PER_GROUP = 25


def select(rows):
    counts = Counter()
    positions, games, ids = set(), set(), set()
    for row in rows:
        rating = int(row["Rating"])
        if int(row["Popularity"]) < 82 or int(row["NbPlays"]) < 75:
            continue
        band = next((i for i in range(len(BANDS) - 1) if BANDS[i] <= rating < BANDS[i + 1]), None)
        if band is None:
            continue
        tags = set(row["Themes"].split())
        if "crushing" not in tags and "advantage" not in tags and "mate" not in tags:
            continue
        if tags & {"mateIn1", "mateIn2"}:
            tags &= {"mateIn1", "mateIn2"}
        eligible = [theme for theme in THEMES if theme in tags and counts[(theme, band)] < PER_GROUP]
        if not eligible:
            continue
        game = row["GameUrl"].split("#")[0].removeprefix("https://lichess.org/").removeprefix("game/").split("/")[0]
        puzzle_id = row["PuzzleId"]
        if game in games or puzzle_id in ids:
            continue
        board = chess.Board(row["FEN"])
        setup, *line = row["Moves"].split()
        board.push_uci(setup)
        fen = board.fen()
        key = " ".join(fen.split()[:4])
        if key in positions or not line or len(line) % 2 == 0:
            continue
        san = []
        for uci in line:
            move = board.parse_uci(uci)
            san.append(board.san(move))
            board.push(move)
        theme = min(eligible, key=lambda value: counts[(value, band)])
        if theme in {"mateIn1", "mateIn2"} and not board.is_checkmate():
            continue
        games.add(game)
        ids.add(puzzle_id)
        positions.add(key)
        counts[(theme, band)] += 1
        yield [puzzle_id, theme, rating, fen, " ".join(line), " ".join(san), int(board.is_checkmate())]
        if len(positions) == len(THEMES) * (len(BANDS) - 1) * PER_GROUP:
            return


def main():
    puzzles = list(select(csv.DictReader(sys.stdin)))
    assert len(puzzles) == len(THEMES) * (len(BANDS) - 1) * PER_GROUP, len(puzzles)
    puzzles.sort(key=lambda entry: (entry[2], entry[0]))
    csv.writer(sys.stdout, delimiter="\t", lineterminator="\n").writerows(puzzles)


if __name__ == "__main__":
    main()
