"""Train and cross-check a small independent sparse reference network."""

import argparse
import hashlib
import json
import math
import random
import struct
import subprocess
import sys
import tempfile
from array import array
from pathlib import Path

import chess

WIDTH = 32
FEATURES = 16 * 10 * 64


def feature_views(board):
    views = []
    pieces = sorted(board.piece_map().items())
    for view in (board.turn, not board.turn):
        flip = 0 if view == chess.WHITE else 56
        king = board.king(view) ^ flip
        bucket = king // 16 * 4 + (king % 8) // 2
        views.append([((bucket * 10 + (piece.color != view) * 5 + piece.piece_type - 1) * 64)
                      + (square ^ flip)
                      for square, piece in pieces if piece.piece_type != chess.KING])
    return views


def forward(parameters, views):
    biases, dense, output = PARAMETERS_BIAS, PARAMETERS_DENSE, parameters[-1]
    layers = []
    for side, view in enumerate(views):
        summed = list(parameters[biases:biases + WIDTH])
        for feature in view:
            offset = feature * WIDTH
            for i in range(WIDTH):
                summed[i] += parameters[offset + i]
        for i, value in enumerate(summed):
            output += min(1.0, max(0.0, value)) * parameters[dense + side * WIDTH + i]
        layers.append(summed)
    return output, layers


def sigmoid(value):
    return 1 / (1 + math.exp(-max(-35, min(35, value))))


def loss(parameters, split):
    return sum((sigmoid(forward(parameters, views)[0]) - result) ** 2
               for views, result in split) / len(split)


def train(parameters, rows, epochs, rate, rng):
    for _ in range(epochs):
        rng.shuffle(rows)
        for views, result in rows:
            predicted, layers = forward(parameters, views)
            error = (sigmoid(predicted) - result) * rate
            parameters[-1] -= error
            for side, layer in enumerate(layers):
                opposing = PARAMETERS_DENSE + side * WIDTH
                for i, value in enumerate(layer):
                    derivative = error * parameters[opposing + i] if 0 < value < 1 else 0
                    parameters[opposing + i] -= error * min(1.0, max(0.0, value))
                    parameters[PARAMETERS_BIAS + i] -= derivative
                    for feature in views[side]:
                        parameters[feature * WIDTH + i] -= derivative


def save(path, parameters):
    payload = struct.pack(f"<{len(parameters)}f", *parameters)
    checksum = 2166136261
    for byte in payload:
        checksum = ((checksum ^ byte) * 16777619) & 0xFFFFFFFF
    blob = struct.pack("<4sHHIII", b"C37N", 1, 1, WIDTH, len(parameters), checksum) + payload
    with path.open("xb") as stream:
        stream.write(blob)
    return hashlib.sha256(blob).hexdigest()


def validate(bench, model, parameters, rows):
    with tempfile.TemporaryDirectory() as work:
        suite = Path(work) / "positions.fen"
        suite.write_text("".join(row["fen"] + "\n" for row in rows))
        command = [str(bench.resolve()), "--suite", str(suite), "--eval", "--verify", "--nnue-reference", str(model.resolve())]
        traces = [json.loads(line) for line in subprocess.check_output(command, text=True).splitlines()]
    assert len(traces) == len(rows)
    maximum = quantized = 0.0
    for row, trace in zip(rows, traces):
        board = chess.Board(row["fen"])
        python_score = forward(parameters, feature_views(board))[0] * 210
        maximum = max(maximum, abs(python_score - trace["nnue_reference"]))
        quantized = max(quantized, abs(trace["nnue_reference"] - trace["nnue_quantized"]))
    if maximum > 0.02:
        raise SystemExit(f"Reference implementations disagree by {maximum} centipawns")
    return maximum, quantized


PARAMETERS_BIAS = FEATURES * WIDTH
PARAMETERS_DENSE = PARAMETERS_BIAS + WIDTH


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dataset", type=Path)
    parser.add_argument("model", type=Path)
    parser.add_argument("--bench", type=Path)
    parser.add_argument("--seed", type=int, default=37)
    parser.add_argument("--epochs", type=int, default=12)
    args = parser.parse_args()
    with args.dataset.open() as stream:
        metadata = json.loads(next(stream))["metadata"]
        rows = [json.loads(line) for line in stream]
    splits = {"train": [], "validation": [], "test": []}
    for row in rows:
        board = chess.Board(row["fen"])
        label = row["outcome_white"] if board.turn == chess.WHITE else 1 - row["outcome_white"]
        splits[row["split"]].append((feature_views(board), label))
    if not all(splits.values()):
        raise SystemExit("Training, validation and test positions are all required")
    rng = random.Random(args.seed)
    parameters = array("f", (rng.uniform(-0.02, 0.02) for _ in range(PARAMETERS_DENSE + 2 * WIDTH + 1)))
    parameters[PARAMETERS_BIAS:PARAMETERS_DENSE] = array("f", [0.35] * WIDTH)
    before = {name: loss(parameters, split) for name, split in splits.items()}
    train(parameters, splits["train"], args.epochs, 0.025, rng)
    checksum = save(args.model, parameters)
    stats = {"dataset": metadata, "dataset_sha256": hashlib.sha256(args.dataset.read_bytes()).hexdigest(),
             "model_sha256": checksum, "width": WIDTH, "features": FEATURES, "python": sys.version.split()[0],
             "seed": args.seed, "epochs": args.epochs, "brier_before": before,
             "brier_after": {name: loss(parameters, split) for name, split in splits.items()}}
    if args.bench:
        stats["reference_max_error_cp"], stats["quantized_max_error_cp"] = validate(
            args.bench, args.model, parameters, rows[:32])
    print(json.dumps(stats, indent=2))


if __name__ == "__main__":
    main()
