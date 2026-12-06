"""Fit classical feature weights against outcomes and report held-out calibration."""

import argparse
import json
import math
import subprocess
import tempfile
from pathlib import Path

TERMS = ("material_pst", "bishop_pair", "pawns", "passed_pawns", "mobility",
         "king_safety", "vulnerability", "development", "conversion")


def probability(features, weights):
    centipawns = sum(value * weight for value, weight in zip(features, weights))
    return 1 / (1 + math.exp(-max(-35, min(35, centipawns))))


def loss(samples, weights):
    return sum((probability(features, weights) - score) ** 2 for features, score in samples) / len(samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bench", type=Path)
    parser.add_argument("dataset", type=Path)
    parser.add_argument("--epochs", type=int, default=120)
    args = parser.parse_args()
    with args.dataset.open() as source:
        metadata = json.loads(next(source))["metadata"]
        rows = [json.loads(line) for line in source]

    samples = {"train": [], "validation": [], "test": []}
    with tempfile.TemporaryDirectory() as work:
        suite = Path(work) / "positions.fen"
        suite.write_text("".join(row["fen"] + "\n" for row in rows))
        command = [str(args.bench.resolve()), "--suite", str(suite), "--eval"]
        output = subprocess.check_output(command, text=True)
    traces = [json.loads(line) for line in output.splitlines()]
    if len(traces) != len(rows):
        raise SystemExit("Engine returned an incomplete evaluation trace")
    for row, trace in zip(rows, traces):
        if row["fen"] != trace["fen"]:
            raise SystemExit("Engine returned positions in an unexpected order")
        phase = trace["phase"] / 24
        features = [(mg * phase + eg * (1 - phase)) / 210
                    for mg, eg in zip(trace["middlegame"], trace["endgame"])]
        features.append((10 if row["fen"].split()[1] == "w" else -10) / 210)
        samples[row["split"]].append((features, row["outcome_white"]))
    if not all(samples.values()):
        raise SystemExit("Training, validation and test positions are all required")

    baseline = [1.0] * (len(TERMS) + 1)
    weights = baseline[:]
    best = weights[:]
    best_validation = loss(samples["validation"], best)
    for _ in range(args.epochs):
        gradient = [0.0] * len(weights)
        for features, score in samples["train"]:
            predicted = probability(features, weights)
            slope = 2 * (predicted - score) * predicted * (1 - predicted)
            for i, value in enumerate(features):
                gradient[i] += slope * value
        for i in range(len(weights)):
            weights[i] -= 0.35 * (gradient[i] / len(samples["train"]) + 0.001 * (weights[i] - 1))
            weights[i] = min(3.0, max(0.0, weights[i]))
        validation = loss(samples["validation"], weights)
        if validation < best_validation:
            best, best_validation = weights[:], validation
    print(json.dumps({"dataset": metadata, "weights": dict(zip((*TERMS, "tempo"), best)),
                      "positions": {name: len(split) for name, split in samples.items()},
                      "brier_baseline": {name: loss(split, baseline) for name, split in samples.items()},
                      "brier_candidate": {name: loss(split, best) for name, split in samples.items()}}, indent=2))


if __name__ == "__main__":
    main()
