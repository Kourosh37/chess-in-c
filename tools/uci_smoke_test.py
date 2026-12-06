"""Verify basic UCI lifecycle and legal restricted searches without external modules."""

import queue
import subprocess
import sys
import threading


def run(executable):
    with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          text=True, bufsize=1) as engine:
        lines = queue.Queue()

        def read():
            for line in engine.stdout:
                lines.put(line.strip())
            lines.put(None)

        threading.Thread(target=read, daemon=True).start()

        def send(command):
            engine.stdin.write(command + "\n")
            engine.stdin.flush()

        def wait_for(prefix):
            result = []
            while True:
                line = lines.get(timeout=8)
                assert line is not None, result
                result.append(line)
                if line.startswith(prefix):
                    return result

        try:
            send("uci")
            assert "id name Chess37" in wait_for("uciok")
            send("setoption name Hash value 8")
            send("ucinewgame")
            send("position startpos moves e2e4 e7e5")
            send("go depth 2 searchmoves g1f3")
            result = wait_for("bestmove ")
            assert result[-1] == "bestmove g1f3", result
            assert any(line.startswith("info depth 2 ") for line in result), result
            send("setoption name MultiPV value 3")
            send("go depth 3 searchmoves g1f3 b1c3 f1c4 d2d4")
            result = wait_for("bestmove ")
            roots = {}
            for line in result:
                if not line.startswith("info depth 3 "):
                    continue
                words = line.split()
                rank = int(words[words.index("multipv") + 1])
                roots[rank] = words[words.index("pv") + 1]
            assert list(roots) == [1, 2, 3], result
            assert len(set(roots.values())) == 3, result
            assert set(roots.values()) < {"g1f3", "b1c3", "f1c4", "d2d4"}, result
            assert result[-1] == f"bestmove {roots[1]}", result
            send("go nodes 1")
            result = wait_for("bestmove ")
            assert not any(line.startswith("info depth") for line in result), result
            assert result[-1] != "bestmove 0000", result
            send("setoption name MultiPV value 1")
            send("position startpos moves e2e5")
            send("go depth 1 searchmoves g1f3")
            assert wait_for("bestmove ")[-1] == "bestmove g1f3"
            send("position startpos")
            send("go infinite")
            send("isready")
            result = wait_for("readyok")
            assert not any(line.startswith("bestmove ") for line in result), result
            send("stop")
            assert wait_for("bestmove ")[-1].split()[1] != "0000"
            send("position fen 7k/6Q1/6K1/8/8/8/8/8 b - - 0 1")
            send("go depth 1")
            assert wait_for("bestmove ")[-1] == "bestmove 0000"
            send("quit")
            assert engine.wait(timeout=8) == 0
        finally:
            if engine.poll() is None:
                engine.kill()


if __name__ == "__main__":
    run(sys.argv[1])
