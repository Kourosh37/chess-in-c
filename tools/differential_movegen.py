"""Compare Chess37 legal moves with python-chess on reproducible legal game positions."""

import argparse
import json
import random
import subprocess
import tempfile
from pathlib import Path

import chess


def positions(count, seed):
    randomizer = random.Random(seed)
    board = chess.Board()
    for _ in range(count):
        yield board.copy(stack=False)
        if board.is_game_over() or board.ply() >= 250:
            board.reset()
        else:
            moves = sorted(board.legal_moves, key=chess.Move.uci)
            board.push(randomizer.choice(moves))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bench", type=Path)
    parser.add_argument("--positions", type=int, default=10000)
    parser.add_argument("--seed", type=int, default=37)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        suite = Path(work) / "positions.fen"
        suite.write_text("".join(board.fen(en_passant="fen") + "\n"
                                 for board in positions(args.positions, args.seed)))
        command = [str(args.bench.resolve()), "--suite", str(suite), "--divide", "1", "--json", "--verify"]
        with subprocess.Popen(command, stdout=subprocess.PIPE, text=True) as engine:
            try:
                for index, board in enumerate(positions(args.positions, args.seed)):
                    found = set()
                    for line in engine.stdout:
                        entry = json.loads(line)
                        if "total" in entry:
                            assert entry["total"] == len(found), (index, board.fen(), found)
                            break
                        assert entry["move"] not in found, (index, board.fen(), entry)
                        found.add(entry["move"])
                    else:
                        raise AssertionError(f"Engine stopped on position {index}: {board.fen()}")
                    expected = {move.uci() for move in board.legal_moves}
                    assert found == expected, (args.seed, index, board.fen(), found - expected, expected - found)
                assert engine.stdout.read() == ""
                assert engine.wait() == 0
            finally:
                if engine.poll() is None:
                    engine.kill()
    print(f"Matched {args.positions} positions, seed {args.seed}. All children passed native state checks.")


if __name__ == "__main__":
    main()
