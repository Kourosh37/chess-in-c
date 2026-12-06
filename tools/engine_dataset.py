"""Extract outcome-labelled positions from a permissioned PGN file with game-level splits."""

import argparse
import hashlib
import json
from pathlib import Path

import chess.pgn


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pgn", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", required=True, help="Origin of the PGN")
    parser.add_argument("--license", required=True, help="License or permission for this source")
    parser.add_argument("--seed", type=int, default=37)
    parser.add_argument("--stride", type=int, default=8)
    args = parser.parse_args()
    if args.stride < 1:
        parser.error("--stride must be positive")

    source_hash = hashlib.sha256()
    with args.pgn.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            source_hash.update(chunk)
    metadata = {"schema": 1, "source": args.source, "license": args.license,
                "sha256": source_hash.hexdigest(), "seed": args.seed, "stride": args.stride}
    outcomes = {"1-0": 1.0, "0-1": 0.0, "1/2-1/2": 0.5}
    seen = set()
    with args.pgn.open(encoding="utf-8-sig") as source, args.output.open("x", encoding="utf-8") as output:
        output.write(json.dumps({"metadata": metadata}) + "\n")
        while (game := chess.pgn.read_game(source)) is not None:
            result = game.headers.get("Result", "*")
            if game.errors or result not in outcomes or game.headers.get("Variant", "Standard") != "Standard":
                continue
            board = game.board()
            moves = list(game.mainline_moves())
            identity = board.fen() + " " + " ".join(move.uci() for move in moves)
            game_id = hashlib.sha256(f"{args.seed} {identity}".encode()).hexdigest()
            bucket = int(game_id[:8], 16) % 100
            split = "train" if bucket < 80 else "validation" if bucket < 90 else "test"
            for index, move in enumerate(moves, start=1):
                board.push(move)
                if index < 16 or index >= len(moves) - 4 or index % args.stride:
                    continue
                if board.is_check() or board.is_game_over():
                    continue
                fen = board.fen()
                key = " ".join(fen.split()[:4])
                if key in seen:
                    continue
                seen.add(key)
                output.write(json.dumps({"game": game_id, "split": split, "fen": fen,
                                         "outcome_white": outcomes[result]}) + "\n")
    print(f"Extracted {len(seen)} distinct positions.")


if __name__ == "__main__":
    main()
