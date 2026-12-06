"""Run a reproducible paired Fastchess match and retain raw games and metadata."""

import argparse
import hashlib
import json
import math
import platform
import random
import re
import shutil
import subprocess
from collections import defaultdict
from pathlib import Path


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def elo(score):
    return 400 * math.log10(score / (1 - score)) if 0 < score < 1 else None


def summarize(pgn, seed):
    games = re.split(r"(?m)(?=^\[Event )", pgn)
    pairs = defaultdict(list)
    wins = draws = losses = 0
    terminations = defaultdict(int)
    for game in games:
        tags = dict(re.findall(r'^\[(\w+) "([^"]*)"\]$', game, re.M))
        outcome = tags.get("Result")
        if outcome not in ("1-0", "0-1", "1/2-1/2"):
            continue
        white = tags.get("White") == "Candidate"
        points = 0.5 if outcome == "1/2-1/2" else float((outcome == "1-0") == white)
        wins += points == 1
        draws += points == 0.5
        losses += points == 0
        pairs[tags["Round"].split(".")[0]].append((white, points))
        terminations[tags.get("Termination", "unspecified")] += 1
    complete = [sum(score for _, score in pair) / 2 for pair in pairs.values()
                if len(pair) == 2 and pair[0][0] != pair[1][0]]
    result = {"wins": wins, "draws": draws, "losses": losses, "complete_pairs": len(complete),
              "terminations": dict(terminations)}
    if complete:
        rng = random.Random(seed)
        size = len(complete)
        bootstrap = sorted(sum(rng.choices(complete, k=size)) / size for _ in range(4000))
        result.update(
            paired_counts=[complete.count(points / 4) for points in range(5)],
            paired_elo=elo(sum(complete) / size),
            paired_elo_95=[elo(bootstrap[100]), elo(bootstrap[3899])],
        )
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--fastchess", default="fastchess")
    parser.add_argument("--openings", type=Path, default=Path(__file__).with_name("engine_openings.epd"))
    parser.add_argument("--pairs", type=int, default=10)
    parser.add_argument("--tc", default="2+0.05")
    parser.add_argument("--nodes", type=int, help="Give both engines the same per-move node cap")
    parser.add_argument("--hash", type=int, default=32)
    parser.add_argument("--concurrency", type=int, default=1)
    parser.add_argument("--seed", type=int, default=37)
    parser.add_argument("--baseline-option", action="append", default=[], metavar="NAME=VALUE")
    parser.add_argument("--candidate-option", action="append", default=[], metavar="NAME=VALUE")
    parser.add_argument("--sprt", action="store_true")
    args = parser.parse_args()
    for setting in args.baseline_option + args.candidate_option:
        name, separator, value = setting.partition("=")
        if not (name.strip() and separator and value):
            parser.error("Engine options must use NAME=VALUE")
    fastchess = shutil.which(args.fastchess)
    if not fastchess:
        parser.error(f"Cannot find Fastchess: {args.fastchess}")
    args.output.mkdir(parents=True, exist_ok=False)
    pgn = (args.output / "games.pgn").resolve()
    command = [str(Path(fastchess).resolve()),
               "-engine", "name=Baseline", f"cmd={args.baseline.resolve()}",
               *(f"option.{setting}" for setting in args.baseline_option),
               "-engine", "name=Candidate", f"cmd={args.candidate.resolve()}",
               *(f"option.{setting}" for setting in args.candidate_option),
               "-each", "proto=uci", f"tc={args.tc}", f"option.Hash={args.hash}",
               "option.Threads=1", "option.OwnBook=false"]
    if args.nodes:
        command.append(f"nodes={args.nodes}")
    command += ["-openings", f"file={args.openings.resolve()}", "format=epd", "order=random",
               "-repeat", "-rounds", str(args.pairs), "-concurrency", str(args.concurrency),
               "-srand", str(args.seed), "-report", "penta=true", "-pgnout", f"file={pgn}"]
    if args.sprt:
        command += ["-sprt", "elo0=0", "elo1=5", "alpha=0.05", "beta=0.05", "model=logistic"]
    record = {"command": command, "platform": platform.platform(),
              "baseline_sha256": sha256(args.baseline), "candidate_sha256": sha256(args.candidate),
              "openings_sha256": sha256(args.openings)}
    with (args.output / "fastchess.log").open("w") as log:
        process = subprocess.run(command, cwd=args.output, stdout=log, stderr=subprocess.STDOUT, check=False)
    record["exit_code"] = process.returncode
    if pgn.exists():
        record.update(pgn_sha256=sha256(pgn), **summarize(pgn.read_text(encoding="utf-8"), args.seed))
    (args.output / "summary.json").write_text(json.dumps(record, indent=2) + "\n")
    raise SystemExit(process.returncode)


if __name__ == "__main__":
    main()
