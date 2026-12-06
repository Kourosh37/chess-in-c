#include "engine.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <climits>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
constexpr int defaultOverheadMs = 10;

std::vector<std::string> tokens(const std::string& line)
{
    std::istringstream input(line);
    std::vector<std::string> result;
    for (std::string word; input >> word;) result.push_back(std::move(word));
    return result;
}

bool number(std::string_view text, uint64_t& value)
{
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

std::string coordinate(Move move)
{
    if (move.from == move.to) return "0000";
    char text[6];
    move_to_uci(move, text);
    return text;
}

struct Go {
    SearchLimits limits{EngineMaxDepth, 0, 0, false};
    std::vector<Move> restricted;
    bool infinite = false;
};

class Uci {
public:
    Uci()
    {
        engine_init();
        engine_.set_hash_size(64);
        position_set_start(&position_);
        history_.push_back(position_.zobrist_key);
    }

    ~Uci() { stop(); }

    void run()
    {
        for (std::string line; std::getline(std::cin, line);) {
            if (line.size() > 1024 * 1024) { diagnostic("Command is too long"); continue; }
            const auto words = tokens(line);
            if (words.empty()) continue;
            const auto& verb = words.front();
            if (verb == "quit") break;
            if (verb == "uci") {
                send("id name Chess37\nid author Kourosh37\n"
                     "option name Hash type spin default 64 min 1 max 256\n"
                     "option name Clear Hash type button\n"
                     "option name Threads type spin default 1 min 1 max 1\n"
                     "option name MultiPV type spin default 1 min 1 max 16\n"
                     "option name OwnBook type check default false\n"
                     "option name Experimental History type check default false\n"
                     "option name Bounded Check Extensions type check default false\n"
                     "option name Verified Null Move type check default false\n"
                     "option name Pawn Correction type check default false\n"
                     "option name Move Overhead type spin default 10 min 0 max 5000\n"
#ifdef CHESS_ENGINE_ENABLE_SYZYGY
                     "option name SyzygyPath type string default <empty>\n"
#endif
                     "uciok");
            } else if (verb == "isready") {
                send("readyok");
            } else if (verb == "ucinewgame") {
                stop();
                engine_.clear_hash();
            } else if (verb == "stop") {
                stop();
            } else if (verb == "position") {
                if (!load(words)) diagnostic("Invalid position or move");
            } else if (verb == "setoption") {
                if (!option(words)) diagnostic("Invalid or unsupported option");
            } else if (verb == "go") {
                Go command;
                if (limits(words, command)) start(std::move(command));
                else diagnostic("Invalid or unsupported go parameters");
            }
        }
        stop();
    }

private:
    void send(const std::string& text)
    {
        const std::lock_guard<std::mutex> lock(output_);
        std::cout << text << std::endl;
    }

    static void diagnostic(const char* message) { std::cerr << "Chess37: " << message << '\n'; }

    bool load(const std::vector<std::string>& words)
    {
        if (words.size() < 2) return false;
        Position candidate{};
        size_t next = 2;
        if (words[1] == "startpos") {
            position_set_start(&candidate);
        } else if (words[1] == "fen" && words.size() >= 8) {
            std::string fen = words[2];
            for (; ++next < 8;) fen += ' ' + words[next];
            if (!position_set_from_fen(&candidate, fen.c_str())) return false;
        } else {
            return false;
        }

        std::vector<uint64_t> history{candidate.zobrist_key};
        if (next != words.size()) {
            if (words[next++] != "moves") return false;
            for (; next < words.size(); ++next) {
                Move move{};
                if (!move_from_uci(words[next].c_str(), &move) || !engine_make_move(&candidate, move)) return false;
                if (candidate.halfmove_clock == 0) history.clear();
                history.push_back(candidate.zobrist_key);
            }
        }
        stop();
        position_ = candidate;
        history_ = std::move(history);
        return true;
    }

    bool option(const std::vector<std::string>& words)
    {
        if (words.size() < 3 || words[1] != "name") return false;
        const auto separator = std::find(words.begin() + 2, words.end(), "value");
        std::string name;
        for (auto part = words.begin() + 2; part != separator; ++part) {
            if (!name.empty()) name += ' ';
            name += *part;
        }
        for (auto& ch : name) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (name == "clear hash" && separator == words.end()) {
            stop();
            engine_.clear_hash();
            return true;
        }
#ifdef CHESS_ENGINE_ENABLE_SYZYGY
        if (name == "syzygypath" && separator != words.end()) {
            std::string path;
            for (auto part = separator + 1; part != words.end(); ++part) {
                if (!path.empty()) path += ' ';
                path += *part;
            }
            stop();
            return engine_set_syzygy_path(path == "<empty>" ? "" : path.c_str());
        }
#endif
        if (separator == words.end() || std::distance(separator, words.end()) != 2) return false;
        const auto& value = *(separator + 1);
        if (name == "ownbook" && (value == "true" || value == "false")) {
            ownBook_ = value == "true";
            return true;
        }
        if (name == "experimental history" && (value == "true" || value == "false")) {
            experimentalHistory_ = value == "true";
            return true;
        }
        if (name == "bounded check extensions" && (value == "true" || value == "false")) {
            boundedCheckExtensions_ = value == "true";
            return true;
        }
        if (name == "verified null move" && (value == "true" || value == "false")) {
            verifiedNull_ = value == "true";
            return true;
        }
        if (name == "pawn correction" && (value == "true" || value == "false")) {
            pawnCorrection_ = value == "true";
            return true;
        }
        uint64_t size = 0;
        if (!number(value, size)) return false;
        if (name == "threads") return size == 1;
        if (name == "multipv" && size >= 1 && size <= 16) {
            multiPV_ = static_cast<int>(size);
            return true;
        }
        if (name == "move overhead" && size <= 5000) {
            overheadMs_ = static_cast<int>(size);
            return true;
        }
        if (name == "hash" && size >= 1 && size <= 256) {
            stop();
            return engine_.set_hash_size(static_cast<unsigned>(size));
        }
        return false;
    }

    bool limits(const std::vector<std::string>& words, Go& command) const
    {
        uint64_t remaining[2]{}, increment[2]{}, movesToGo = 0;
        bool hasClock[2]{};
        command.limits.use_book = ownBook_;
        command.limits.experimental_history = experimentalHistory_;
        command.limits.bounded_check_extensions = boundedCheckExtensions_;
        command.limits.verified_null = verifiedNull_;
        command.limits.multi_pv = multiPV_;
        command.limits.pawn_correction = pawnCorrection_;
        command.limits.allow_root_claim = false;
        for (size_t i = 1; i < words.size(); ++i) {
            const auto& parameter = words[i];
            if (parameter == "infinite") { command.infinite = true; continue; }
            if (parameter == "searchmoves") {
                const auto before = command.restricted.size();
                while (i + 1 < words.size()) {
                    Move move{};
                    if (!move_from_uci(words[i + 1].c_str(), &move)) break;
                    auto next = position_;
                    if (!engine_make_move(&next, move)) return false;
                    command.restricted.push_back(move);
                    ++i;
                }
                if (before == command.restricted.size()) return false;
                continue;
            }
            uint64_t value = 0;
            if (++i == words.size() || !number(words[i], value)) return false;
            if (parameter == "nodes" && value) command.limits.max_nodes = value;
            else if (parameter == "depth" && value > 0 && value <= EngineMaxDepth)
                command.limits.depth = static_cast<int>(value);
            else if (parameter == "movetime" && value <= INT_MAX)
                command.limits.max_time_ms = std::max(1, static_cast<int>(value) - overheadMs_);
            else if ((parameter == "wtime" || parameter == "btime") && value <= INT_MAX) {
                const auto side = parameter == "wtime" ? SIDE_WHITE : SIDE_BLACK;
                hasClock[side] = true;
                remaining[side] = value;
            } else if ((parameter == "winc" || parameter == "binc") && value <= INT_MAX) {
                increment[parameter == "winc" ? SIDE_WHITE : SIDE_BLACK] = value;
            } else if (parameter == "movestogo" && value) {
                movesToGo = value;
            } else {
                return false;
            }
        }
        const auto side = position_.side_to_move;
        if (command.infinite) {
            command.limits.max_time_ms = 0;
        } else if (!command.limits.max_time_ms && hasClock[side]) {
            const auto available = remaining[side] > unsigned(overheadMs_) ? remaining[side] - overheadMs_ : 1;
            const auto share = available / (movesToGo ? movesToGo : 30);
            const auto soft = std::clamp<uint64_t>(share + increment[side] * 3 / 4, 1, available);
            command.limits.soft_time_ms = static_cast<int>(soft);
            command.limits.max_time_ms = static_cast<int>(std::min(available, soft * 3));
        }
        return true;
    }

    void start(Go command)
    {
        stop();
        canceled_.store(false);
        worker_ = std::thread([this, command = std::move(command), position = position_, history = history_]() mutable {
            if (!command.restricted.empty()) {
                command.limits.root_moves = command.restricted.data();
                command.limits.root_move_count = static_cast<int>(command.restricted.size());
            }
            const auto started = std::chrono::steady_clock::now();
            const auto report = [&](const SearchResult& result) {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - started).count();
                std::ostringstream line;
                line << "info depth " << result.depth_reached << " seldepth " << result.stats.seldepth;
                if (result.multipv) line << " multipv " << result.multipv;
                line << " score ";
                if (result.score_kind == SEARCH_SCORE_MATE) {
                    const int plies = EngineMateScore - std::abs(result.score);
                    line << "mate " << ((plies + 1) / 2) * (result.score < 0 ? -1 : 1);
                } else {
                    line << "cp " << result.score;
                }
                if (result.bound == SEARCH_LOWER) line << " lowerbound";
                if (result.bound == SEARCH_UPPER) line << " upperbound";
                line << " nodes " << result.nodes << " nps " << result.nodes * 1000 / std::max<int64_t>(1, elapsed)
                     << " time " << elapsed << " tbhits " << result.stats.tablebase_hits;
                if (result.pv_length) {
                    line << " pv";
                    for (int i = 0; i < result.pv_length; ++i) line << ' ' << coordinate(result.pv[i]);
                }
                send(line.str());
            };
            const auto count = std::min<size_t>(REVERSIBLE_HISTORY_MAX, history.size());
            SearchResult result{};
            engine_.search(&position, &command.limits, &result, &canceled_,
                history.data() + (history.size() - count), static_cast<int>(count), report);
            if (result.depth_reached == 0 && result.bound != SEARCH_UNSCORED && result.status != SEARCH_CANCELED)
                report(result);
            if (command.infinite) {
                std::unique_lock<std::mutex> lock(stopMutex_);
                stopped_.wait(lock, [&] { return canceled_.load(); });
            }
            send("bestmove " + (result.has_move ? coordinate(result.best_move) : "0000"));
        });
    }

    void stop()
    {
        if (!worker_.joinable()) return;
        {
            const std::lock_guard<std::mutex> lock(stopMutex_);
            canceled_.store(true);
        }
        stopped_.notify_all();
        worker_.join();
    }

    ChessEngine engine_;
    Position position_{};
    std::vector<uint64_t> history_;
    bool ownBook_ = false;
    bool experimentalHistory_ = false;
    bool boundedCheckExtensions_ = false;
    bool verifiedNull_ = false;
    int multiPV_ = 1;
    bool pawnCorrection_ = false;
    int overheadMs_ = defaultOverheadMs;
    std::mutex output_, stopMutex_;
    std::condition_variable stopped_;
    std::atomic_bool canceled_{false};
    std::thread worker_;
};
}

int main()
{
    std::cin.tie(nullptr);
    Uci().run();
}
